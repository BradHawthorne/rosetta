/*
 * sim_runner.c -- generic OMF load / run / assert driver for the value harness.
 *
 * The audit's systemic pattern #8 is "the gate asserts SUCCESS, not VALUES":
 * the compiler test suites check that assembly *contains* an instruction, never
 * that the program *computes the right answer*.  This is the Tier-1 oracle that
 * closes that gap -- it loads an asmiigs/linkiigs-produced OMF into the
 * lib65816 simulator, runs it, and asserts the resulting memory.
 *
 * A test program stores its result to a known address and stops (STP); this
 * runner reads that address back and compares. A wrong-but-well-formed program
 * -- inverted operands, wrong constant, misordered code -- fails here, which is
 * exactly what a substring test cannot catch.
 *
 * Usage:
 *   sim_runner [options] <file.omf> <load_addr_hex> <assert>...
 *     where each <assert> is  ADDR:WIDTH=VALUE   (all hex; WIDTH in {8,16,32})
 *     optionally suffixed ",loaded" for a layout check whose value comes from
 *     the loaded image (exempt from --require-written)
 *   e.g.  sim_runner t.omf 2000 1B000:16=0013
 *
 * Options (may appear anywhere; each is one argv word):
 *   --gsos                  GS/OS launch convention (see below).
 *   --expect-stop=R[,R...]  the stop reasons that count as completing.  The
 *                           default is "stp,quit-gsos": the harness wrapper's
 *                           STP and a GS/OS QuitGS.  A case whose declared
 *                           terminator is BRK passes --expect-stop=brk.
 *   --cycle-limit=N         fault-stop budget (decimal; default 5000000).
 *   --check-sp              fail unless SP at the stop equals SP at entry.
 *   --check-writes          fail on a footprint violation (below).
 *   --allow-write=LO-HI     an extra inclusive hex window the program may
 *                           write (repeatable); see "Footprint".
 *   --require-written       fail an assert whose bytes the run never wrote,
 *                           so zero-initialised memory cannot satisfy an
 *                           expected 0 that was never stored.
 *   --writes=PATH           write every store as NDJSON to PATH:
 *                           {"pc":..,"addr":..,"val":..,"stub":bool}
 *   --patch=ADDR=HEX        poke bytes after load, before the run (repeatable).
 *   --profile=PATH          write an a2profile-v1 per-PC profile to PATH: instructions
 *                           and cycles per instruction start, plus per-PC CPU state
 *                           (emu/m8/x8), data reads/writes, IIgs address classes
 *                           (io/slow/shadow, a stated model) and toolbox calls by
 *                           tool number.  Ledger LOOPX-19; joined to source lines
 *                           by tools/lineprofile.py.
 *   --watch=LO-HI           with --profile: count, per instruction, the data bytes
 *                           read and written inside this inclusive hex window
 *                           (watch_reads/watch_writes; repeatable, windows pooled).
 *                           Which line touches a variable, and how often.  CG-05.
 *   --irq-at-cycle=N        inject one native-mode IRQ before the first
 *                           instruction that starts with cycles >= N.
 *   --irq-at-insn=N         inject one native-mode IRQ before instruction N
 *                           (1 = the first instruction executed).
 *   --irq-every=N           inject a native-mode IRQ before an instruction
 *                           whenever at least N cycles have passed since the
 *                           previous injection (the first at cycles >= N).
 *   --irq-window=LO-HI      only inject while the interrupted PC is inside
 *                           this inclusive hex range (repeatable; default any).
 *   --irq-sweep             run the program once with no IRQ, then once for
 *                           every instruction index 1..insns of that baseline,
 *                           injecting one IRQ before that instruction (honouring
 *                           --irq-window).  State is restored between trials, so
 *                           one process covers every offset.  Each trial prints
 *                           SIMSWEEP n=N injected=I first_pc=$PC rc=R, and the
 *                           process fails if any trial fails its checks.
 *   --irq-vector=ADDR       bank-$00 native IRQ vector to use (hex, default
 *                           FFEE).  Injection is skipped while the I flag is
 *                           set, in emulation mode, and from the injection
 *                           until the handler's RTI.  The injection pushes
 *                           PBR, PCH, PCL and P, sets I, clears D, and jumps
 *                           through the vector, as the CPU does.
 *   --check-below-sp        fail if an instruction reads or writes a bank-$00
 *                           byte at an address <= S (as it was when the
 *                           instruction started), other than the stack
 *                           operations themselves (pushes, pulls, JSR/JSL,
 *                           RTS/RTL/RTI, BRK/COP) and injected IRQ frames.
 *                           Such a byte is scratch an interrupt would
 *                           overwrite.  Reports the first offending PC.
 *   --input=TEXT            console input for TextTools ReadChar ($220C).  `\n` and
 *                           `\r` are CR ($0D, the IIgs line end), `\t` a tab, `\\`
 *                           a backslash.  A read past the end returns CR and fails
 *                           the run: the program asked for input it was not given.
 *                           Ledger RT-09.
 *
 * Outcome vector (stdout, before the assert rows):
 *   SIMSTAT stop=<reason> stop_pc=$BBPPPP insns=N cycles=N toolbox_calls=N
 *           a=$ x=$ y=$ p=$ sp=$ sp0=$ e=N dbr=$ image=$LO-$HI
 *           writes=N violations=N
 *   WRITESET $LO-$HI ...   coalesced bytes written outside the image and
 *                          outside the bank-0 stack/direct-page window
 * stop_pc is the address of the instruction that stopped the CPU (for a cycle
 * limit, the instruction that would have run next).  Every instruction counts,
 * including the one that stopped the CPU (the STP is in insns).  A write made
 * inside a trapped bank-$E1 tool call (FP816 model, Memory Manager stub) is
 * attributed to the JSL and tagged stub.
 *
 * Footprint (--check-writes).  Ledger LOOPX-03.  A store is a violation when
 *   - it lands on a byte that has been EXECUTED, or a written byte is later
 *     executed (self-modification of the image -- the value harness's result
 *     slot used to sit inside the runtime's code), or
 *   - it lands outside every permitted window: the loaded image, the bank-0
 *     stack/direct-page window $00:0000-$00:(load-1) (the stack starts at
 *     $1FFF), the blocks the Memory Manager stub handed out, and each
 *     --allow-write window.  The allowlist is declared by the caller; it is
 *     never derived from the writes observed.
 *
 * Exit: 0 = the program stopped by an expected reason, every requested check
 * held, AND every assert held; 1 = any other stop (BRK, COP, WAI, STP when not
 * expected, cycle limit, unknown opcode, ...), a failed check, or a mismatch;
 * 2 = usage.  Asserts are still evaluated and printed after a bad stop, so the
 * failure stays legible.
 *
 * Ledger LOOPA-04 / LOOPAUDIT A07.  The stop check used to be
 * `if (!ctx->regs.stopped)` -- but lib65816_sim_run sets regs.stopped on EVERY
 * exit, including the cycle limit, BRK, COP and WAI, so that branch was dead
 * and a program that spun forever or crashed into zeroed memory (which
 * decodes as BRK) passed whenever the asserted bytes already held the
 * expected value.  stop_reason is now the only thing consulted, and anything
 * outside the expected set is a failure that names itself.
 *
 * --gsos  (ledger LOOPA-01).  Enter the program the way GS/OS launches an S16
 * application instead of the bare-metal convention below.  The default mode
 * loads at a caller-chosen address with DBR = 0 and runs a wrapper that JSLs
 * main and STPs -- so a runtime that silently needs bank $00 is invisible to
 * it.  Every C/Pascal float result computed 0 under GS/OS while this lane
 * reported the right values.  In --gsos mode the program must be linked with
 * crt0 as its entry, it should be loaded OUTSIDE bank $00, and the registers
 * are set as GQuit's launch_p16app / alloc_user_zp leave them
 * (external/GSOS_6.0.1_source/GS.OS/OS/GQuit/GQuit.src): native mode, P = $00
 * (the RTI's pushed status), A = the program's user ID, X = Y = 0, D = the
 * base of the bank-$00 direct-page/stack block, S = D + zp_size - 1 with the
 * default zp_size of 4096, DBR = $E1 (GQuit's own data bank), and PBR:PC = the
 * program's start address.  The run must end in QuitGS; anything else
 * (STP, BRK, the cycle limit) is a fault, because a GS/OS program that does
 * not quit has crashed.
 */
#include "lib65816_sim.h"
#include "lib65816_omf.h"
#include "lib65816_opcodes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The --gsos direct-page/stack block: bank $00, 4 KB (GQuit's zp_size). */
#define GSOS_ZP_BASE  0x1000u
#define GSOS_ZP_SIZE  0x1000u
#define GSOS_USER_ID  0x1001u   /* what the MMStartUp stub reports, too */

#define MAX_EXPECT 16
#define MAX_WINDOWS 64
#define ADDR_SPACE (1u << 24)          /* 24-bit 65816 address space */
#define A24(a) ((a) & 0xFFFFFFu)

typedef struct { uint32_t lo, hi; } window_t;

typedef struct {
    uint32_t pc, addr;
    uint8_t  val;
    uint8_t  stub;
} write_rec_t;

/* --profile (ledger LOOPX-19): one row per executed instruction start. */
#define PROF_TOOLS 4
typedef struct {
    uint32_t pc;                       /* 0xFFFFFFFF = empty slot */
    unsigned long long insns, cycles;
    unsigned long long emu, m8, x8;    /* executions in each CPU state */
    unsigned long long reads, writes;  /* data bytes; operand fetches excluded */
    unsigned long long io, slow, shadow;
    unsigned long long watch_reads, watch_writes; /* bytes inside --watch windows */
    unsigned long long toolcalls, tools_other;
    uint16_t tool[PROF_TOOLS];
    unsigned long long tool_n[PROF_TOOLS];
} pcstat_t;

typedef struct {
    pcstat_t *rows;
    size_t cap, n;
} profile_t;

/* Run-time tracking state, reached from the memory hook. */
typedef struct {
    sim_context_t *ctx;
    int      active;
    uint8_t *written;                  /* bitmap over ADDR_SPACE */
    uint8_t *executed;                 /* bitmap over ADDR_SPACE */
    uint32_t cur_pc;                   /* start of the instruction running */
    int      cur_stub;                 /* it is a trapped bank-$E1 call */
    uint32_t image_lo, image_hi;       /* inclusive */
    uint32_t low_hi;                   /* stack/DP window $00:0000..low_hi */
    window_t allow[MAX_WINDOWS];
    int      nallow;
    unsigned long long nwrites;
    unsigned long long nviol;
    char     first_viol[256];
    write_rec_t *log;                  /* only with --writes */
    size_t   nlog, caplog;
    int      want_log;
    pcstat_t *prof_row;                /* only with --profile: the running PC's row */
    uint32_t cur_len;                  /* its length, to tell operand fetches apart */
    int      chk_below;                /* --check-below-sp */
    uint16_t insn_s;                   /* S at the start of the running instruction */
    int      insn_stackop;             /* it is a push/pull/call/return/interrupt */
    unsigned long long nbelow;
    uint32_t below_pc, below_addr;
    int      below_write;
    window_t watch[MAX_WINDOWS];       /* --watch: count accesses per PC */
    int      nwatch;
} track_t;

static uint32_t prof_hash(uint32_t pc, size_t cap) {
    return (uint32_t)((pc * 2654435761u) & (cap - 1));
}

static pcstat_t *prof_row(profile_t *p, uint32_t pc) {
    if (p->n * 2 >= p->cap) {
        size_t ncap = p->cap ? p->cap * 2 : 4096;
        pcstat_t *nr = malloc(ncap * sizeof(*nr));
        if (!nr) return NULL;
        for (size_t i = 0; i < ncap; i++) nr[i].pc = 0xFFFFFFFFu;
        for (size_t i = 0; i < p->cap; i++) {
            if (p->rows[i].pc == 0xFFFFFFFFu) continue;
            uint32_t h = prof_hash(p->rows[i].pc, ncap);
            while (nr[h].pc != 0xFFFFFFFFu) h = (h + 1) & (uint32_t)(ncap - 1);
            nr[h] = p->rows[i];
        }
        free(p->rows);
        p->rows = nr;
        p->cap = ncap;
    }
    uint32_t h = prof_hash(pc, p->cap);
    while (p->rows[h].pc != 0xFFFFFFFFu && p->rows[h].pc != pc)
        h = (h + 1) & (uint32_t)(p->cap - 1);
    if (p->rows[h].pc == 0xFFFFFFFFu) {
        memset(&p->rows[h], 0, sizeof(p->rows[h]));
        p->rows[h].pc = pc;
        p->n++;
    }
    return &p->rows[h];
}

/* The IIgs address classes a data access falls in (model "iigs-address-
 * class-v1", stated in the profile).  I/O: $C000-$C0FF in banks $00, $01,
 * $E0 and $E1.  Slow: any other byte of banks $E0/$E1, the Mega II side that
 * runs at 1 MHz.  Shadow: a WRITE to bank $00/$01 in a video range the
 * shadow register copies to $E0/$E1 -- text pages $0400-$0BFF, hi-res
 * $2000-$5FFF, and in bank $01 super hi-res $2000-$9FFF -- assuming every
 * shadow enable is on.  On the machine each costs a slow-side cycle; the
 * simulator charges none of them, which is why they are counted. */
static void prof_classify(pcstat_t *r, uint32_t a, bool is_write) {
    uint32_t bank = a >> 16, off = a & 0xFFFFu;
    bool shadow_bank = bank == 0x00 || bank == 0x01;
    if ((shadow_bank || bank == 0xE0 || bank == 0xE1) && off >= 0xC000 && off <= 0xC0FF) {
        r->io++;
        return;
    }
    if (bank == 0xE0 || bank == 0xE1) {
        r->slow++;
        return;
    }
    if (is_write && shadow_bank &&
        ((off >= 0x0400 && off <= 0x0BFF) || (off >= 0x2000 && off <= 0x5FFF) ||
         (bank == 0x01 && off >= 0x2000 && off <= 0x9FFF)))
        r->shadow++;
}

static inline int bit_get(const uint8_t *bm, uint32_t a) {
    a = A24(a);
    return (bm[a >> 3] >> (a & 7)) & 1;
}
static inline void bit_set(uint8_t *bm, uint32_t a) {
    a = A24(a);
    bm[a >> 3] |= (uint8_t)(1u << (a & 7));
}

static void violation(track_t *t, const char *fmt, uint32_t addr, uint32_t pc) {
    t->nviol++;
    if (t->nviol == 1)
        snprintf(t->first_viol, sizeof(t->first_viol), fmt, addr, pc);
}

static int write_permitted(const track_t *t, uint32_t a) {
    const sim_context_t *ctx = t->ctx;
    if (a >= t->image_lo && a <= t->image_hi) return 1;
    if (a <= t->low_hi) return 1;
    /* Blocks the Memory Manager stub has handed out (sim.c NewHandle): the
     * master-pointer table from $00:C000 and the heap from $00:D000. */
    if (ctx->next_handle_addr && a >= 0xC000 && a < ctx->next_handle_addr) return 1;
    if (ctx->next_heap_addr && a >= 0xD000 && a < ctx->next_heap_addr) return 1;
    for (int i = 0; i < t->nallow; i++)
        if (a >= t->allow[i].lo && a <= t->allow[i].hi) return 1;
    return 0;
}

static uint8_t *sweep_dirty; /* banks written since the snapshot; NULL outside a sweep */

static bool mem_hook(void *user, uint32_t addr, uint8_t *value, bool is_write) {
    track_t *t = (track_t *)user;
    if (!t->active) return false;
    uint32_t a = A24(addr);
    if (t->chk_below && !t->insn_stackop && (a >> 16) == 0 &&
        (a & 0xFFFFu) <= t->insn_s) {
        uint32_t rel = ((a & 0xFFFFu) - (t->cur_pc & 0xFFFFu)) & 0xFFFFu;
        bool fetch = !is_write && (a & 0xFF0000u) == (t->cur_pc & 0xFF0000u) && rel < t->cur_len;
        if (!fetch) {
            if (t->nbelow == 0) {
                t->below_pc = t->cur_pc;
                t->below_addr = a;
                t->below_write = is_write;
            }
            t->nbelow++;
        }
    }
    if (t->prof_row) {
        /* An operand fetch reads the instruction's own bytes (PC wraps in
         * the program bank); everything else is a data access. */
        uint32_t rel = ((a & 0xFFFFu) - (t->cur_pc & 0xFFFFu)) & 0xFFFFu;
        bool fetch = !is_write && (a & 0xFF0000u) == (t->cur_pc & 0xFF0000u) && rel < t->cur_len;
        if (!fetch) {
            if (is_write) t->prof_row->writes++;
            else t->prof_row->reads++;
            prof_classify(t->prof_row, a, is_write);
            for (int i = 0; i < t->nwatch; i++)
                if (a >= t->watch[i].lo && a <= t->watch[i].hi) {
                    if (is_write) t->prof_row->watch_writes++;
                    else t->prof_row->watch_reads++;
                    break;
                }
        }
    }
    if (!is_write) return false;
    if (sweep_dirty) sweep_dirty[(a >> 16) & 0xFFFFu] = 1;
    t->nwrites++;
    if (bit_get(t->executed, a))
        violation(t, "write into executed byte $%06X by pc $%06X", a, t->cur_pc);
    else if (!write_permitted(t, a))
        violation(t, "write outside every permitted window: $%06X by pc $%06X", a, t->cur_pc);
    bit_set(t->written, a);
    if (t->want_log) {
        if (t->nlog == t->caplog) {
            size_t nc = t->caplog ? t->caplog * 2 : 4096;
            write_rec_t *n = realloc(t->log, nc * sizeof(*n));
            if (!n) { t->want_log = 0; return false; }
            t->log = n; t->caplog = nc;
        }
        t->log[t->nlog].pc = t->cur_pc;
        t->log[t->nlog].addr = a;
        t->log[t->nlog].val = *value;
        t->log[t->nlog].stub = (uint8_t)t->cur_stub;
        t->nlog++;
    }
    return false;                      /* let the simulator store it */
}

static int cmp_pcstat(const void *a, const void *b) {
    uint32_t x = ((const pcstat_t *)a)->pc, y = ((const pcstat_t *)b)->pc;
    return x < y ? -1 : x > y;
}

/* a2profile-v1, the shape the fork's `cov counts write` emits and
 * tools/a2rail/profile.py validates (lo/hi span the rows, totals equal the
 * rows), so one join reads either oracle.  The extra per-row fields and the
 * model statements are this producer's; readers of the base schema ignore
 * them. */
static int write_profile(const char *path, profile_t *p, uint32_t image_lo, uint32_t image_hi,
                         const window_t *watch, int nwatch) {
    pcstat_t *rows = malloc((p->n ? p->n : 1) * sizeof(*rows));
    if (!rows) return -1;
    size_t n = 0;
    unsigned long long ti = 0, tc = 0;
    for (size_t i = 0; i < p->cap; i++)
        if (p->rows[i].pc != 0xFFFFFFFFu) rows[n++] = p->rows[i];
    qsort(rows, n, sizeof(*rows), cmp_pcstat);
    for (size_t i = 0; i < n; i++) { ti += rows[i].insns; tc += rows[i].cycles; }
    FILE *f = fopen(path, "w");
    if (!f) { free(rows); return -1; }
    fprintf(f, "{\"schema\":\"a2profile-v1\",\"model\":\"instruction-cycles\","
               "\"producer\":\"rosetta sim_runner\","
               "\"cycle_model\":\"lib65816-sim: each instruction's own cycles at its start PC; "
               "toolbox calls trapped and charged none; page-cross and some width penalties "
               "understated (ledger SIM-06)\","
               "\"access_model\":\"iigs-address-class-v1: io=$C000-$C0FF in banks 00/01/E0/E1; "
               "slow=other bytes of E0/E1; shadow=writes to 00/01 text $0400-$0BFF, hires "
               "$2000-$5FFF, bank 01 SHR $2000-$9FFF, every shadow enabled; reads/writes are "
               "data bytes, operand fetches excluded\","
               "\"image_lo\":%u,\"image_hi\":%u,"
               "\"lo\":%u,\"hi\":%u,\"generation\":1,\"map_hash\":\"0000000000000000\","
               "\"total_instructions\":%llu,\"total_cycles\":%llu,\"pcs\":[",
            image_lo, image_hi, n ? rows[0].pc : 0, n ? rows[n - 1].pc : 0, ti, tc);
    for (size_t i = 0; i < n; i++) {
        const pcstat_t *r = &rows[i];
        fprintf(f, "%s{\"pc\":%u,\"instructions\":%llu,\"cycles\":%llu,\"emu\":%llu,"
                   "\"m8\":%llu,\"x8\":%llu,\"reads\":%llu,\"writes\":%llu,\"io\":%llu,"
                   "\"slow\":%llu,\"shadow\":%llu,\"toolcalls\":%llu,",
                i ? "," : "", r->pc, r->insns, r->cycles, r->emu, r->m8, r->x8,
                r->reads, r->writes, r->io, r->slow, r->shadow, r->toolcalls);
        if (nwatch)
            fprintf(f, "\"watch_reads\":%llu,\"watch_writes\":%llu,",
                    r->watch_reads, r->watch_writes);
        fprintf(f, "\"tools\":{");
        for (int k = 0; k < PROF_TOOLS && r->tool_n[k]; k++)
            fprintf(f, "%s\"$%04X\":%llu", k ? "," : "", r->tool[k], r->tool_n[k]);
        if (r->tools_other)
            fprintf(f, "%s\"other\":%llu", r->tool_n[0] ? "," : "", r->tools_other);
        fprintf(f, "}}");
    }
    fprintf(f, "]");
    if (nwatch) {
        fprintf(f, ",\"watch\":[");
        for (int i = 0; i < nwatch; i++)
            fprintf(f, "%s\"$%06X-$%06X\"", i ? "," : "", watch[i].lo, watch[i].hi);
        fprintf(f, "]");
    }
    fprintf(f, "}\n");
    int bad = ferror(f);
    if (fclose(f) != 0) bad = 1;
    free(rows);
    return bad ? -1 : 0;
}

static int parse_stop_name(const char *s, size_t n, sim_stop_reason_t *out) {
    for (int r = SIM_STOP_NONE; r <= SIM_STOP_EXTERNAL; r++) {
        const char *name = lib65816_sim_stop_reason_name((sim_stop_reason_t)r);
        if (name && strlen(name) == n && strncmp(name, s, n) == 0) {
            *out = (sim_stop_reason_t)r;
            return 1;
        }
    }
    return 0;
}

static int usage(const char *argv0) {
    fprintf(stderr, "usage: %s [--gsos] [--expect-stop=R,...] [--cycle-limit=N] [--check-sp] "
                    "[--check-writes] [--allow-write=LO-HI] [--require-written] "
                    "[--writes=PATH] [--patch=ADDR=HEX] [--profile=PATH] [--watch=LO-HI] "
                    "[--irq-at-cycle=N] [--irq-at-insn=N] [--irq-every=N] [--irq-window=LO-HI] "
                    "[--irq-vector=ADDR] [--irq-sweep] [--check-below-sp] "
                    "<file.omf> <load_addr_hex> <ADDR:WIDTH=VALUE>...\n", argv0);
    return 2;
}


/* --irq-sweep: copy of the machine as it stands before the first instruction. */
typedef struct {
    sim_context_t ctx;
    uint8_t *bank[65536];
    int idx[65536];
    int nidx;
    uint8_t *written;
    uint8_t *executed;
    int maps_zero;
} sweep_snap_t;

static int sweep_save(sweep_snap_t *sn, sim_context_t *ctx, track_t *T) {
    sn->ctx = *ctx;
    sn->written = malloc(ADDR_SPACE / 8);
    sn->executed = malloc(ADDR_SPACE / 8);
    if (!sn->written || !sn->executed) {
        free(sn->written); sn->written = NULL;
        free(sn->executed); sn->executed = NULL;
        return -1;
    }
    memcpy(sn->written, T->written, ADDR_SPACE / 8);
    memcpy(sn->executed, T->executed, ADDR_SPACE / 8);
    sn->maps_zero = 1;
    for (size_t k = 0; k < ADDR_SPACE / 8; k++)
        if (sn->written[k] || sn->executed[k]) { sn->maps_zero = 0; break; }
    sn->nidx = 0;
    for (int i = 0; i < 65536; i++) {
        sn->bank[i] = NULL;
        if (ctx->banks[i]) {
            sn->bank[i] = malloc(65536);
            if (!sn->bank[i]) {
                for (int j = 0; j < sn->nidx; j++) {
                    free(sn->bank[sn->idx[j]]);
                    sn->bank[sn->idx[j]] = NULL;
                }
                sn->nidx = 0;
                free(sn->written); sn->written = NULL;
                free(sn->executed); sn->executed = NULL;
                return -1;
            }
            memcpy(sn->bank[i], ctx->banks[i], 65536);
            sn->idx[sn->nidx++] = i;
        }
    }
    return 0;
}

static void sweep_restore(sweep_snap_t *sn, sim_context_t *ctx, track_t *T) {
    /* Banks allocated during a trial are not in the snapshot. */
    for (int i = 0; i < 65536; i++) {
        if (ctx->banks[i] && !sn->bank[i]) {
            free(ctx->banks[i]);
            ctx->banks[i] = NULL;
            if (sweep_dirty) sweep_dirty[i] = 0;
        }
    }
    for (int j = 0; j < sn->nidx; j++) {
        int i = sn->idx[j];
        if (sweep_dirty && !sweep_dirty[i] && ctx->banks[i]) continue;
        if (!ctx->banks[i]) ctx->banks[i] = malloc(65536);
        memcpy(ctx->banks[i], sn->bank[i], 65536);
        if (sweep_dirty) sweep_dirty[i] = 0;
    }
    /* Copy registers and scalar state. The bank pointer table is already
     * restored above; copying it would rewrite 512 KB on every trial. */
    ctx->regs = sn->ctx.regs;
    ctx->cycles = sn->ctx.cycles;
    ctx->cycle_limit = sn->ctx.cycle_limit;
    ctx->stop_reason = sn->ctx.stop_reason;
    ctx->unknown_opcode = sn->ctx.unknown_opcode;
    ctx->unknown_opcode_pc = sn->ctx.unknown_opcode_pc;
    ctx->trap_bank_e1 = sn->ctx.trap_bank_e1;
    ctx->last_tool_call = sn->ctx.last_tool_call;
    ctx->toolbox_call_count = sn->ctx.toolbox_call_count;
    ctx->sane_unmodelled = sn->ctx.sane_unmodelled;
    memcpy(ctx->captured_output, sn->ctx.captured_output, sizeof ctx->captured_output);
    ctx->captured_output_len = sn->ctx.captured_output_len;
    memcpy(ctx->console_input, sn->ctx.console_input, sizeof ctx->console_input);
    ctx->console_input_len = sn->ctx.console_input_len;
    ctx->console_input_pos = sn->ctx.console_input_pos;
    ctx->console_input_overrun = sn->ctx.console_input_overrun;
    ctx->console_input_set = sn->ctx.console_input_set;
    ctx->next_handle_addr = sn->ctx.next_handle_addr;
    ctx->next_heap_addr = sn->ctx.next_heap_addr;
    ctx->check_sane_dp = sn->ctx.check_sane_dp;
    ctx->sane_dp = sn->ctx.sane_dp;
    ctx->sane_dp_unowned = sn->ctx.sane_dp_unowned;
    ctx->owned_count = sn->ctx.owned_count;
    memcpy(ctx->owned_lo, sn->ctx.owned_lo, sizeof ctx->owned_lo);
    memcpy(ctx->owned_hi, sn->ctx.owned_hi, sizeof ctx->owned_hi);
    ctx->cpu_state = sn->ctx.cpu_state;
    if (sn->maps_zero) {
        memset(T->written, 0, ADDR_SPACE / 8);
        memset(T->executed, 0, ADDR_SPACE / 8);
    } else {
        memcpy(T->written, sn->written, ADDR_SPACE / 8);
        memcpy(T->executed, sn->executed, ADDR_SPACE / 8);
    }
    T->nwrites = 0;
    T->nviol = 0;
    T->nbelow = 0;
    T->active = 1;
    T->nlog = 0;
    ctx->mem_hook = mem_hook;
    ctx->user_data = T;
}

int main(int argc, char **argv) {
    bool gsos = false;
    const char *pos[3] = {0};
    int npos = 0;
    int first_assert = -1;
    sim_stop_reason_t expect[MAX_EXPECT] = { SIM_STOP_STP, SIM_STOP_QUIT_GSOS };
    int nexpect = 2;
    unsigned long long cycle_limit = 5000000ULL;
    int check_sp = 0, check_writes = 0, require_written = 0;
    int check_below = 0;
    long long irq_at_cycle = -1, irq_at_insn = -1, irq_every = 0;
    uint32_t irq_vector = 0xFFEE;
    window_t irqwin[MAX_WINDOWS];
    int nirqwin = 0;
    int irq_opts = 0;
    int irq_sweep = 0;
    long irq_count_addr = -1;
    const char *writes_path = NULL;
    const char *profile_path = NULL;
    const char *input_text = NULL;     /* --input (RT-09) */
    static profile_t P;
    static track_t T;                  /* zeroed; large bitmaps allocated below */
    const char *patches[MAX_WINDOWS];
    int npatch = 0;

    /* Options first (anywhere), then the first two positionals are the OMF
     * and the load address; everything after them is an assert. */
    /* Static so the many early "return 2" paths leave it reachable: LeakSanitizer
     * reported it on every refused run, and under ctest the report's symbolizer
     * could stall linkiigs_foreign_equate_expressions past its timeout. */
    static int *is_assert;
    is_assert = calloc((size_t)argc, sizeof(int));
    if (!is_assert) return 2;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strncmp(a, "--expect-stop=", 14) == 0) {
            nexpect = 0;
            const char *p = a + 14;
            while (*p) {
                const char *e = strchr(p, ',');
                size_t n = e ? (size_t)(e - p) : strlen(p);
                sim_stop_reason_t r;
                if (!parse_stop_name(p, n, &r) || r == SIM_STOP_NONE || nexpect >= MAX_EXPECT) {
                    fprintf(stderr, "sim_runner: bad --expect-stop reason '%.*s'\n", (int)n, p);
                    return 2;
                }
                expect[nexpect++] = r;
                p += n;
                if (*p == ',') p++;
            }
            if (nexpect == 0) {
                fprintf(stderr, "sim_runner: --expect-stop needs at least one reason\n");
                return 2;
            }
        } else if (strcmp(a, "--gsos") == 0) {
            gsos = true;
        } else if (strncmp(a, "--cycle-limit=", 14) == 0) {
            cycle_limit = strtoull(a + 14, NULL, 10);
            if (cycle_limit == 0) {
                fprintf(stderr, "sim_runner: --cycle-limit must be > 0 (a run is never unbounded)\n");
                return 2;
            }
        } else if (strcmp(a, "--check-below-sp") == 0) {
            check_below = 1;
        } else if (strncmp(a, "--irq-at-cycle=", 15) == 0) {
            char *end = NULL;
            irq_at_cycle = strtoll(a + 15, &end, 10);
            if (!a[15] || *end || irq_at_cycle < 0) { fprintf(stderr, "sim_runner: bad --irq-at-cycle '%s'\n", a + 15); return 2; }
            irq_opts = 1;
        } else if (strncmp(a, "--irq-count-addr=", 17) == 0) {
            char *end = NULL;
            irq_count_addr = strtol(a + 17, &end, 16);
            if (!a[17] || *end || irq_count_addr < 0 || irq_count_addr > 0xFFFFFFL) { fprintf(stderr, "sim_runner: bad --irq-count-addr '%s'\n", a + 17); return 2; }
        } else if (strcmp(a, "--irq-sweep") == 0) {
            irq_sweep = 1;
            irq_opts = 1;
        } else if (strncmp(a, "--irq-at-insn=", 14) == 0) {
            char *end = NULL;
            irq_at_insn = strtoll(a + 14, &end, 10);
            if (!a[14] || *end || irq_at_insn < 1) { fprintf(stderr, "sim_runner: bad --irq-at-insn '%s' (want N >= 1)\n", a + 14); return 2; }
            irq_opts = 1;
        } else if (strncmp(a, "--irq-every=", 12) == 0) {
            char *end = NULL;
            irq_every = strtoll(a + 12, &end, 10);
            if (!a[12] || *end || irq_every < 1) { fprintf(stderr, "sim_runner: bad --irq-every '%s' (want N >= 1)\n", a + 12); return 2; }
            irq_opts = 1;
        } else if (strncmp(a, "--irq-vector=", 13) == 0) {
            char *end = NULL;
            unsigned long v = strtoul(a + 13, &end, 16);
            if (!a[13] || *end || v > 0xFFFF) { fprintf(stderr, "sim_runner: bad --irq-vector '%s'\n", a + 13); return 2; }
            irq_vector = (uint32_t)v;
            irq_opts = 1;
        } else if (strncmp(a, "--irq-window=", 13) == 0) {
            char *end = NULL;
            unsigned long lo = strtoul(a + 13, &end, 16);
            unsigned long hi = 0;
            int ok = end != a + 13 && *end == '-';
            if (ok) { const char *q = end + 1; hi = strtoul(q, &end, 16); ok = end != q && *end == 0; }
            if (!ok || lo > hi || hi > 0xFFFFFFUL || nirqwin >= MAX_WINDOWS) { fprintf(stderr, "sim_runner: bad --irq-window '%s' (want LO-HI, hex)\n", a + 13); return 2; }
            irqwin[nirqwin].lo = (uint32_t)lo;
            irqwin[nirqwin].hi = (uint32_t)hi;
            nirqwin++;
            irq_opts = 1;
        } else if (strcmp(a, "--check-sp") == 0) {
            check_sp = 1;
        } else if (strcmp(a, "--check-writes") == 0) {
            check_writes = 1;
        } else if (strcmp(a, "--require-written") == 0) {
            require_written = 1;
        } else if (strncmp(a, "--allow-write=", 14) == 0) {
            unsigned lo, hi;
            if (sscanf(a + 14, "%x-%x", &lo, &hi) != 2 || lo > hi || T.nallow >= MAX_WINDOWS) {
                fprintf(stderr, "sim_runner: bad --allow-write '%s' (want LO-HI, hex)\n", a + 14);
                return 2;
            }
            T.allow[T.nallow].lo = A24(lo);
            T.allow[T.nallow].hi = A24(hi);
            T.nallow++;
        } else if (strncmp(a, "--watch=", 8) == 0) {
            unsigned lo, hi;
            if (sscanf(a + 8, "%x-%x", &lo, &hi) != 2 || lo > hi || T.nwatch >= MAX_WINDOWS) {
                fprintf(stderr, "sim_runner: bad --watch '%s' (want LO-HI, hex)\n", a + 8);
                return 2;
            }
            T.watch[T.nwatch].lo = A24(lo);
            T.watch[T.nwatch].hi = A24(hi);
            T.nwatch++;
        } else if (strncmp(a, "--writes=", 9) == 0) {
            writes_path = a + 9;
        } else if (strncmp(a, "--input=", 8) == 0) {
            input_text = a + 8;
        } else if (strncmp(a, "--profile=", 10) == 0 && a[10]) {
            profile_path = a + 10;
        } else if (strncmp(a, "--patch=", 8) == 0) {
            if (npatch >= MAX_WINDOWS || !strchr(a + 8, '=')) {
                fprintf(stderr, "sim_runner: bad --patch '%s' (want ADDR=HEXBYTES)\n", a + 8);
                return 2;
            }
            patches[npatch++] = a + 8;
        } else if (strncmp(a, "--", 2) == 0) {
            fprintf(stderr, "sim_runner: unknown option '%s'\n", a);
            return 2;
        } else if (npos < 2) {
            pos[npos++] = a;
        } else {
            is_assert[i] = 1;
            if (first_assert < 0) first_assert = i;
        }
    }
    if (npos < 2 || first_assert < 0) return usage(argv[0]);
    const char *omf_path = pos[0];
    uint32_t load_addr = (uint32_t)strtoul(pos[1], NULL, 16);

    int rc = 0;
    sim_context_t *ctx = NULL;
    omf_file_t *omf = omf_file_read(omf_path);
    if (!omf) { fprintf(stderr, "sim_runner: cannot read OMF %s\n", omf_path); rc = 1; goto done; }

    ctx = lib65816_sim_create();
    if (!ctx) { fprintf(stderr, "sim_runner: sim create failed\n"); rc = 1; goto done; }
    lib65816_sim_reset(ctx);
    if (input_text) {
        char buf[sizeof(ctx->console_input)];
        size_t n = 0;
        for (const char *p = input_text; *p; p++) {
            char c = *p;
            if (c == '\\' && p[1]) {
                p++;
                c = (*p == 'n' || *p == 'r') ? '\r' : *p == 't' ? '\t' : *p;
            }
            if (n >= sizeof(buf)) {
                fprintf(stderr, "sim_runner: --input longer than %u bytes\n",
                        (unsigned)sizeof(buf));
                rc = 2; goto done;
            }
            buf[n++] = c;
        }
        lib65816_sim_set_console_input(ctx, buf, n);
    }

    uint32_t entry = 0;
    size_t loaded = lib65816_sim_load_omf(ctx, omf, load_addr, &entry);
    /* ROS-4: every refusal from here on frees the OMF and the simulator.
     * "load_omf placed 0 bytes" (an unresolved external, say) returned
     * straight away and leaked both, 638 KB; under LeakSanitizer the report
     * is written through llvm-symbolizer (8-13 s a run here), and
     * linkiigs_foreign_equate_expressions, whose sim_runner calls have a
     * 60 s limit, timed out in the Clang ASan/UBSan suite. */
    if (loaded == 0) { fprintf(stderr, "sim_runner: load_omf placed 0 bytes\n"); rc = 1; goto done; }

    for (int i = 0; i < npatch; i++) {
        const char *eq = strchr(patches[i], '=');
        uint32_t at = (uint32_t)strtoul(patches[i], NULL, 16);
        const char *h = eq + 1;
        size_t n = strlen(h);
        if (n == 0 || (n & 1)) {
            fprintf(stderr, "sim_runner: --patch bytes must be an even number of hex digits\n");
            rc = 2; goto done;
        }
        for (size_t k = 0; k < n; k += 2) {
            char b[3] = { h[k], h[k + 1], 0 };
            char *end;
            unsigned long v = strtoul(b, &end, 16);
            if (*end) { fprintf(stderr, "sim_runner: bad --patch byte '%s'\n", b); rc = 2; goto done; }
            lib65816_sim_write8(ctx, at + (uint32_t)(k / 2), (uint8_t)v);
        }
    }

    /* Native 16-bit, empty stack, PC at the segment entry. Mirrors the
     * convention test_exec_omf_bridge.c established. */
    ctx->regs.e = false;
    ctx->regs.p = 0x00;
    /* Ledger PC-10a.  This was 0x01FF -- a 512-BYTE stack -- and that is a
     * property of the harness, not of the language or the code generator.
     * A Pascal routine with a ~490-byte frame ran off the bottom of it and
     * returned 0, and the boundary was reproducible enough to look like a
     * compiler limit: bisecting record-return sizes put it at 232 bytes
     * working and 234 not.  It was the stack all along.
     *
     * A test fixture whose own stack is smaller than a realistic program's
     * frame reports the harness's shape as the tool's.  Programs load at
     * 0x2000 here and grow upward, so the stack is placed just below that
     * and grows down: 8 KB, with no collision. */
    ctx->regs.s = 0x1FFF;
    const uint32_t sp0 = ctx->regs.s;
    ctx->regs.pbr = (load_addr >> 16) & 0xFF;
    ctx->regs.pc = (uint16_t)((load_addr + (entry > 0 ? entry : 0)) & 0xFFFF);
    ctx->cycle_limit = cycle_limit;   /* fault-stop: never hang the harness */

    /* Ledger SIM-10.  Intercept bank-$E1 tool dispatch.  This was never
     * enabled here, so every JSL $E10000 a linked program made jumped into
     * an empty bank $E1 and executed whatever it found -- which is why the
     * SANE cases in the value harness could not measure anything, and why
     * both RT-01 and CC-03 record "the simulator stubs every bank-$E1 tool
     * call" as their blocker.  The stubs existed; nothing turned them on.
     * With the flag set, the FP816/ELEMS816 model runs and the TextTools /
     * Memory Manager / GS/OS stubs behave as their comments describe. */
    ctx->trap_bank_e1 = true;

    if (gsos) {
        /* GS/OS launch convention; see the header.  Overrides the bare-metal
         * register setup above. */
        ctx->regs.e = false;
        ctx->regs.p = 0x00;
        ctx->regs.a = GSOS_USER_ID;
        ctx->regs.x = 0;
        ctx->regs.y = 0;
        ctx->regs.dp = (uint16_t)GSOS_ZP_BASE;
        ctx->regs.s = GSOS_ZP_BASE + GSOS_ZP_SIZE - 1;
        ctx->regs.dbr = 0xE1;
        /* What the program owns in bank $00: its direct-page/stack block
         * (and, through the NewHandle stub, whatever it allocates).  SANE's
         * direct page must be one of these.  Ledger LOOPA-01. */
        lib65816_sim_add_owned(ctx, GSOS_ZP_BASE, GSOS_ZP_SIZE);
        lib65816_sim_add_owned(ctx, load_addr, (uint32_t)loaded);
        ctx->check_sane_dp = true;
    }
    uint32_t entry_s = ctx->regs.s;

    /* A GS/OS program that does not quit has crashed: in --gsos mode QuitGS is
     * the only completing stop, whatever --expect-stop said. */
    if (gsos) {
        expect[0] = SIM_STOP_QUIT_GSOS;
        nexpect = 1;
    }

    /* Ledger LOOPX-03: the write log and footprint, installed AFTER the
     * load and the patches so neither counts as a program store. */
    T.ctx = ctx;
    T.written = calloc(ADDR_SPACE / 8, 1);
    T.executed = calloc(ADDR_SPACE / 8, 1);
    if (!T.written || !T.executed) { fprintf(stderr, "sim_runner: out of memory\n"); rc = 1; goto done; }
    T.image_lo = A24(load_addr);
    T.image_hi = A24(load_addr + (uint32_t)loaded - 1);
    T.low_hi = (load_addr & 0xFF0000u) == 0 && (load_addr & 0xFFFF) > 0
             ? (load_addr & 0xFFFF) - 1 : 0x1FFF;
    T.want_log = writes_path != NULL;
    ctx->mem_hook = mem_hook;
    ctx->user_data = &T;
    T.active = 1;

    static sweep_snap_t sweep_snap;    /* large: keep it off the stack */
    memset(&sweep_snap, 0, sizeof sweep_snap);
    int sweep_phase = 0;          /* 0 baseline, then trial index */
    unsigned long long sweep_total = 0;
    int sweep_bad = 0;
    if (irq_sweep) {
        if (irq_at_insn >= 0 || irq_at_cycle >= 0 || irq_every > 0 || profile_path || writes_path) {
            fprintf(stderr, "sim_runner: --irq-sweep cannot be combined with --irq-at-insn, --irq-at-cycle, --irq-every, --profile or --writes\n");
            rc = 2; goto done;
        }
        if (sweep_save(&sweep_snap, ctx, &T) != 0) {
            fprintf(stderr, "sim_runner: out of memory\n");
            rc = 1; goto done;
        }
        sweep_dirty = calloc(65536, 1);
        if (!sweep_dirty) {
            fprintf(stderr, "sim_runner: out of memory\n");
            rc = 1; goto done;
        }
        irq_opts = 0;            /* baseline: no injection */
    }

trial_start:
    ;
    /* The run loop is the library's (lib65816_sim_run) with an instruction
     * counter, the address of the instruction that stopped the CPU, and the
     * executed-byte map. */
    unsigned long long insns = 0;
    uint32_t stop_pc = 0;
    T.chk_below = check_below;
    unsigned long long irqs = 0;
    int irq_active = 0;                /* inside an injected handler */
    int irq_cool = 0;                  /* one instruction must run after the handler's RTI */
    int irq_once_done = 0;
    uint64_t irq_next_every = irq_every > 0 ? (uint64_t)irq_every : 0;
    uint32_t irq_first_pc = 0;
    while (!ctx->regs.stopped) {
        uint32_t cur_pc = ((uint32_t)ctx->regs.pbr << 16) | ctx->regs.pc;
        if (ctx->cycle_limit > 0 && ctx->cycles >= ctx->cycle_limit) {
            ctx->stop_reason = SIM_STOP_CYCLE_LIMIT;
            ctx->regs.stopped = true;
            stop_pc = cur_pc;
            break;
        }
        T.active = 0;                  /* the fetch below is not a store */
        uint8_t op = lib65816_sim_read8(ctx, cur_pc);
        if (irq_cool) irq_cool = 0;
        else if (irq_opts && !irq_active && !ctx->regs.e && !(ctx->regs.p & CPU_FLAG_I)) {
            int want = 0;
            if (irq_at_cycle >= 0 && !irq_once_done && ctx->cycles >= (uint64_t)irq_at_cycle) want = 1;
            if (irq_at_insn >= 0 && !irq_once_done && insns + 1 >= (unsigned long long)irq_at_insn) want = 1;
            if (irq_every > 0 && ctx->cycles >= irq_next_every) want = 1;
            if (want && nirqwin) {
                int in = 0;
                for (int w = 0; w < nirqwin; w++)
                    if (cur_pc >= irqwin[w].lo && cur_pc <= irqwin[w].hi) in = 1;
                if (!in) want = 0;
            }
            if (want) {
                if (irq_at_cycle >= 0 || irq_at_insn >= 0) irq_once_done = 1;
                if (irq_every > 0) {
                    do { irq_next_every += (uint64_t)irq_every; } while (irq_next_every <= ctx->cycles);
                }
                /* Native IRQ entry: PBR, PCH, PCL, P; I set, D cleared. */
                uint16_t sp = (uint16_t)ctx->regs.s;
                lib65816_sim_write8(ctx, sp, ctx->regs.pbr); sp--;
                lib65816_sim_write8(ctx, sp, (uint8_t)(ctx->regs.pc >> 8)); sp--;
                lib65816_sim_write8(ctx, sp, (uint8_t)(ctx->regs.pc & 0xFF)); sp--;
                lib65816_sim_write8(ctx, sp, ctx->regs.p); sp--;
                ctx->regs.s = sp;
                ctx->regs.p = (uint8_t)((ctx->regs.p | CPU_FLAG_I) & ~CPU_FLAG_D);
                ctx->regs.pbr = 0;
                ctx->regs.pc = (uint16_t)(lib65816_sim_read8(ctx, irq_vector) |
                                          (lib65816_sim_read8(ctx, irq_vector + 1) << 8));
                if (irqs == 0) irq_first_pc = cur_pc;
                irqs++;
                irq_active = 1;
                continue;
            }
        }
        T.insn_s = (uint16_t)ctx->regs.s;
        switch (op) {
        case 0x48: case 0x08: case 0xDA: case 0x5A: case 0x8B: case 0x0B:
        case 0x4B: case 0xF4: case 0xD4: case 0x62: case 0x20: case 0x22:
        case 0xFC: case 0x00: case 0x02:
        case 0x68: case 0x28: case 0xFA: case 0x7A: case 0xAB: case 0x2B:
        case 0x60: case 0x6B: case 0x40:
            T.insn_stackop = 1; break;
        default:
            T.insn_stackop = 0; break;
        }
        bool m8 = ctx->regs.e || (ctx->regs.p & CPU_FLAG_M);
        bool x8 = ctx->regs.e || (ctx->regs.p & CPU_FLAG_X);
        int len = lib65816_get_instruction_size(op, m8, x8, false);
        if (len < 1) len = 1;
        T.cur_stub = 0;
        if (op == 0x22 && ctx->trap_bank_e1 &&
            lib65816_sim_read8(ctx, cur_pc + 3) == 0xE1)
            T.cur_stub = 1;
        for (int k = 0; k < len; k++) {
            /* PC wraps within the program bank. */
            uint32_t b = (cur_pc & 0xFF0000u) | ((cur_pc + (uint32_t)k) & 0xFFFFu);
            if (bit_get(T.written, b) && !bit_get(T.executed, b))
                violation(&T, "execution of a byte the program wrote: $%06X at pc $%06X",
                          b, cur_pc);
            bit_set(T.executed, b);
        }
        T.cur_pc = cur_pc;
        T.cur_len = (uint32_t)len;
        pcstat_t *row = NULL;
        if (profile_path) {
            row = prof_row(&P, cur_pc);
            if (!row) { fprintf(stderr, "sim_runner: out of memory (profile)\n"); rc = 1; goto done; }
            row->insns++;
            if (ctx->regs.e) row->emu++;
            if (m8) row->m8++;
            if (x8) row->x8++;
            if (T.cur_stub) {
                uint16_t tool = (uint16_t)ctx->regs.x;
                int k;
                row->toolcalls++;
                for (k = 0; k < PROF_TOOLS && row->tool_n[k] && row->tool[k] != tool; k++) {}
                if (k == PROF_TOOLS) row->tools_other++;
                else { row->tool[k] = tool; row->tool_n[k]++; }
            }
        }
        T.prof_row = row;
        uint64_t cycles_before = ctx->cycles;
        T.active = 1;
        lib65816_sim_step(ctx);
        if (irq_active && op == 0x40) { irq_active = 0; irq_cool = 1; }   /* the handler's RTI */
        if (row) row->cycles += ctx->cycles - cycles_before;
        insns++;
        stop_pc = cur_pc;
    }
    T.active = 0;
    ctx->mem_hook = NULL;

    int sweep_quiet = irq_sweep && sweep_phase > 0;
    if (!sweep_quiet)
    printf("SIMSTAT stop=%s stop_pc=$%06X insns=%llu cycles=%llu toolbox_calls=%u"
           " a=$%04X x=$%04X y=$%04X p=$%02X sp=$%04X sp0=$%04X e=%d dbr=$%02X"
           " image=$%06X-$%06X writes=%llu violations=%llu\n",
           lib65816_sim_stop_reason_name(ctx->stop_reason), stop_pc, insns,
           (unsigned long long)ctx->cycles, ctx->toolbox_call_count,
           ctx->regs.a & 0xFFFF, ctx->regs.x & 0xFFFF, ctx->regs.y & 0xFFFF,
           ctx->regs.p, ctx->regs.s & 0xFFFF, sp0, ctx->regs.e ? 1 : 0, ctx->regs.dbr,
           T.image_lo, T.image_hi, T.nwrites, T.nviol);

    if (irq_opts && !sweep_quiet)
        printf("SIMIRQ injected=%llu first_pc=$%06X\n", irqs, irq_first_pc);
    if (check_below)
        printf("SIMBELOW accesses=%llu first_pc=$%06X first_addr=$%06X first=%s\n",
               T.nbelow, T.below_pc, T.below_addr, T.below_write ? "write" : "read");
    /* The write set outside the image and the stack/DP window, coalesced. */
    if (!sweep_quiet) {
    if (!sweep_quiet)
    printf("WRITESET");
    {
        int any = 0;
        uint32_t a = 0;
        while (a < ADDR_SPACE) {
            if (T.written[a >> 3] == 0) { a = (a | 7) + 1; continue; }
            if (!bit_get(T.written, a) || (a >= T.image_lo && a <= T.image_hi) ||
                a <= T.low_hi) { a++; continue; }
            uint32_t lo = a;
            while (a + 1 < ADDR_SPACE && bit_get(T.written, a + 1) &&
                   !((a + 1) >= T.image_lo && (a + 1) <= T.image_hi))
                a++;
            printf(" $%06X-$%06X", lo, a);
            any = 1;
            a++;
        }
        if (!any) printf(" (none)");
    }
    printf("\n");
    }

    if (writes_path) {
        FILE *wf = fopen(writes_path, "w");
        if (!wf) { fprintf(stderr, "sim_runner: cannot write %s\n", writes_path); rc = 1; goto done; }
        for (size_t i = 0; i < T.nlog; i++)
            fprintf(wf, "{\"pc\":\"$%06X\",\"addr\":\"$%06X\",\"val\":\"$%02X\",\"stub\":%s}\n",
                    T.log[i].pc, T.log[i].addr, T.log[i].val, T.log[i].stub ? "true" : "false");
        fclose(wf);
    }

    if (profile_path && write_profile(profile_path, &P, T.image_lo, T.image_hi,
                                      T.watch, T.nwatch) != 0) {
        fprintf(stderr, "sim_runner: cannot write profile %s\n", profile_path);
        rc = 1; goto done;
    }

    /* crt0 is entered with S at the top of its block and pushes nothing it
     * keeps, so at QuitGS the stack must be exactly where it started.  A
     * startup call that leaves its arguments behind shows up here and
     * nowhere else, because QuitGS does not care.  Ledger LOOPA-01. */
    if (gsos && ctx->stop_reason == SIM_STOP_QUIT_GSOS && ctx->regs.s != entry_s) {
        fprintf(stderr, "sim_runner: FAULT --gsos stack unbalanced at QuitGS: "
                "S=$%04X, entered with S=$%04X\n",
                (unsigned)(ctx->regs.s & 0xFFFF), (unsigned)(entry_s & 0xFFFF));
        rc = 1;
    }
    if (ctx->console_input_overrun) {
        fprintf(stderr, "sim_runner: FAULT ReadChar ran past --input %u time(s)"
                " (%u byte(s) given)\n", (unsigned)ctx->console_input_overrun,
                (unsigned)ctx->console_input_len);
        rc = 1;
    }
    if (gsos && ctx->sane_dp_unowned) {
        fprintf(stderr, "sim_runner: FAULT --gsos SANEStartUp was given direct "
                "page $00%04X, which is not bank-$00 memory the program owns\n",
                ctx->sane_dp);
        rc = 1;
    }
    int stop_ok = 0;
    for (int i = 0; i < nexpect; i++)
        if (ctx->stop_reason == expect[i]) stop_ok = 1;
    if (!stop_ok) {
        char want[256] = "";
        for (int i = 0; i < nexpect; i++) {
            if (i) strncat(want, "|", sizeof(want) - strlen(want) - 1);
            strncat(want, lib65816_sim_stop_reason_name(expect[i]),
                    sizeof(want) - strlen(want) - 1);
        }
        switch (ctx->stop_reason) {
        case SIM_STOP_CYCLE_LIMIT:
            fprintf(stderr, "sim_runner: FAULT stop=cycle-limit: program did not stop "
                            "within %llu cycles (next pc $%06X; expected %s)\n",
                    cycle_limit, stop_pc, want);
            break;
        case SIM_STOP_UNKNOWN_OPCODE:
            fprintf(stderr, "sim_runner: FAULT stop=unknown-opcode $%02X at $%06X (expected %s)\n",
                    ctx->unknown_opcode, ctx->unknown_opcode_pc, want);
            break;
        default:
            fprintf(stderr, "sim_runner: FAULT stop=%s at $%06X (expected %s)\n",
                    lib65816_sim_stop_reason_name(ctx->stop_reason)
                        ? lib65816_sim_stop_reason_name(ctx->stop_reason) : "invalid",
                    stop_pc, want);
            break;
        }
        rc = 1;
    }
    if (check_sp && (ctx->regs.s & 0xFFFF) != sp0) {
        fprintf(stderr, "sim_runner: FAULT stack imbalance: sp=$%04X at the stop, "
                        "$%04X at entry (%+d bytes)\n",
                ctx->regs.s & 0xFFFF, sp0, (int)sp0 - (int)(ctx->regs.s & 0xFFFF));
        rc = 1;
    }
    if (check_below && T.nbelow) {
        fprintf(stderr, "sim_runner: FAULT below-sp: %llu access(es) at or below S; first: %s of $%06X by pc $%06X\n",
                T.nbelow, T.below_write ? "write" : "read", T.below_addr, T.below_pc);
        rc = 1;
    }
    if (check_writes && T.nviol) {
        fprintf(stderr, "sim_runner: FAULT footprint: %llu violation(s); first: %s\n",
                T.nviol, T.first_viol);
        rc = 1;
    }

    for (int i = first_assert; i < argc; i++) {
        if (!is_assert[i]) continue;
        uint32_t addr = 0, width = 0; unsigned long long expect_v = 0;
        int used = 0;
        if (sscanf(argv[i], "%x:%u=%llx%n", &addr, &width, &expect_v, &used) != 3 ||
            (argv[i][used] && strcmp(argv[i] + used, ",loaded") != 0)) {
            fprintf(stderr, "sim_runner: bad assert '%s'\n", argv[i]);
            rc = 1; continue;
        }
        /* `,loaded`: the value is expected to come from the LOADED image (a
         * layout check), so --require-written does not apply to it. */
        int from_load = argv[i][used] != 0;
        uint32_t got;
        switch (width) {
            case 8:  got = lib65816_sim_read8(ctx, addr); break;
            case 16: got = lib65816_sim_read16(ctx, addr); break;
            case 32: got = lib65816_sim_read32(ctx, addr); break;
            default: fprintf(stderr, "sim_runner: bad width %u\n", width); rc = 1; continue;
        }
        int ok = (got == (uint32_t)expect_v);
        /* A sweep trial whose instruction was outside --irq-window injects
         * nothing, so the handler's counter stays 0. */
        if (irq_sweep && irq_count_addr >= 0 && irqs == 0 && addr == (uint32_t)irq_count_addr && got == 0)
            ok = 1;
        int unwritten = 0;
        if (require_written && !from_load)
            for (uint32_t k = 0; k < width / 8; k++)
                if (!bit_get(T.written, addr + k)) unwritten++;
        if (!sweep_quiet)
        printf("  [%s] $%06X:%u  expect $%llX  got $%X  %s%s\n",
               ok && !unwritten ? "PASS" : "FAIL", addr, width,
               (unsigned long long)expect_v, got, ok ? "" : "<-- MISMATCH",
               unwritten ? " <-- NEVER WRITTEN by the run" : "");
        if (!ok || unwritten) rc = 1;
    }

    if (irq_sweep) {
        if (sweep_phase == 0) {
            sweep_total = insns;
            printf("SIMSWEEP baseline insns=%llu rc=%d\n", insns, rc);
            if (rc) sweep_bad = 1;
            sweep_phase = 1;
        } else {
            printf("SIMSWEEP n=%d injected=%llu first_pc=$%06X rc=%d\n",
                   sweep_phase, irqs, irq_first_pc, rc);
            if (rc) sweep_bad = 1;
            sweep_phase++;
        }
        if ((unsigned long long)sweep_phase <= sweep_total) {
            sweep_restore(&sweep_snap, ctx, &T);
            irq_at_insn = sweep_phase;
            irq_opts = 1;
            rc = 0;
            goto trial_start;
        }
        rc = sweep_bad ? 1 : 0;
        printf("SIMSWEEP done trials=%llu bad=%d\n", sweep_total, sweep_bad);
    }
done:
    for (int j = 0; j < sweep_snap.nidx; j++) {
        free(sweep_snap.bank[sweep_snap.idx[j]]);
        sweep_snap.bank[sweep_snap.idx[j]] = NULL;
    }
    sweep_snap.nidx = 0;
    free(sweep_snap.written); sweep_snap.written = NULL;
    free(sweep_snap.executed); sweep_snap.executed = NULL;
    free(sweep_dirty); sweep_dirty = NULL;
    free(is_assert);
    free(T.written);
    free(T.executed);
    free(T.log);
    lib65816_sim_destroy(ctx);
    omf_file_free(omf);
    return rc;
}
