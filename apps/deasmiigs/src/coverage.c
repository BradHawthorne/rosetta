/* Explicit runtime coverage mapping (GSQ-05).
 * A2MAP1: magic[8], count:u32, format:u32 (1 raw, 2 OMF), file_size:u64,
 * source_sha256[32], then count {segment_index:u32, runtime:u32, length:u32,
 * relocated_bytes[length]}. OMF indices are physical 1-based segment positions;
 * raw input uses index 0. All integers are little endian. No implicit bases.
 * A2COV2: magic[8], plan_size:u32, reserved:u32=0, run_id:u64, generation:u64,
 * exact A2MAP1 plan, then per map {proof[ceil(length/8)], starts[length]},
 * then house-FNV64:u64 of every preceding artifact byte (corruption check).
 * starts: 0 absent; 0x80 present, bits 4:3 CPU (0 6502,1 65C02,2 65816),
 * bits 2:0 E/M16/X16. Maps are one explicitly bound overlay generation.
 */
#include "coverage.h"
#include "disasm_internal.h"
#include "lib65816_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#define MAP_LIMIT 0x1000000u
#define MAP_COUNT_LIMIT 65536u
typedef struct { uint32_t index, base, len; size_t off; uint8_t *bytes; } cov_map;

static uint32_t u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static uint64_t u64(const uint8_t *p) { return u32(p) | (uint64_t)u32(p+4)<<32; }
static uint64_t artifact_hash(const uint8_t *p,size_t n) {
    uint64_t h=UINT64_C(1469598103934665603);
    for(size_t i=0;i<n;i++) {h^=p[i];h*=UINT64_C(1099511628211);}
    return h;
}
static void put32(uint8_t *p, uint32_t n) { for (int i=0;i<4;i++) p[i]=(uint8_t)(n>>(i*8)); }
static void put64(uint8_t *p, uint64_t n) { put32(p,(uint32_t)n); put32(p+4,(uint32_t)(n>>32)); }
static int bad(const char *why) { fprintf(stderr,"Error: coverage mapping: %s\n",why); return -1; }
static void maps_free(cov_map *m, size_t n) { if(m) for(size_t i=0;i<n;i++) free(m[i].bytes); free(m); }

bool coverage_apply_state(const disasm_context_t *ctx,size_t offset,cpu_state_t *state) {
    if(!ctx->coverage_modes || offset>=ctx->data_size || !ctx->coverage_modes[offset])return false;
    uint8_t mode=ctx->coverage_modes[offset];
    state->m_flag=!(mode&2);state->x_flag=!(mode&1);
    state->e_flag=(mode&4)!=0;state->e32_flag=false;
    return true;
}

/* SHA-256, over the exact source file, not a synthetic concatenated image.
 * All arithmetic is unsigned modulo 2^32; bit length is encoded big endian. */
static uint32_t rr(uint32_t x, unsigned n) { return (x>>n)|(x<<(32-n)); }
static void sha_block(uint32_t h[8], const uint8_t p[64]) {
    static const uint32_t k[64]={
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t w[64],a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],v=h[7];
    for(int i=0;i<16;i++) w[i]=(uint32_t)p[i*4]<<24|(uint32_t)p[i*4+1]<<16|
                                      (uint32_t)p[i*4+2]<<8|p[i*4+3];
    for(int i=16;i<64;i++) w[i]=w[i-16]+(rr(w[i-15],7)^rr(w[i-15],18)^(w[i-15]>>3))+
                                         w[i-7]+(rr(w[i-2],17)^rr(w[i-2],19)^(w[i-2]>>10));
    for(int i=0;i<64;i++) {
        uint32_t t=v+(rr(e,6)^rr(e,11)^rr(e,25))+((e&f)^(~e&g))+k[i]+w[i];
        uint32_t s=(rr(a,2)^rr(a,13)^rr(a,22))+((a&b)^(a&c)^(b&c));
        v=g;g=f;f=e;e=d+t;d=c;c=b;b=a;a=t+s;
    }
    h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=v;
}
static void sha256(const uint8_t *p, size_t n, uint8_t out[32]) {
    uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    size_t whole=n&~(size_t)63;
    for(size_t i=0;i<whole;i+=64) sha_block(h,p+i);
    uint8_t tail[128]={0}; size_t rem=n-whole, padded=rem<56?64:128;
    if(rem) memcpy(tail,p+whole,rem);
    tail[rem]=0x80;
    for(int i=0;i<8;i++) tail[padded-1-i]=(uint8_t)(((uint64_t)n*8)>>(8*i));
    sha_block(h,tail); if(padded==128) sha_block(h,tail+64);
    for(int i=0;i<32;i++) out[i]=(uint8_t)(h[i/4]>>(24-8*(i%4)));
}
static int identity(disasm_context_t *ctx,uint8_t digest[32],size_t *size) {
    uint8_t *source=read_file(ctx->options.input_file,size);
    if(!source) return bad("cannot read source identity");
    sha256(source,*size,digest);free(source);return 0;
}

static int locate(disasm_context_t *ctx,cov_map *m) {
    m->off=0;
    if(!ctx->omf) {
        if(m->index!=0) return bad("raw image requires segment index 0");
        if(ctx->data_size>MAP_LIMIT) return bad("raw image exceeds 24-bit range");
        m->len=(uint32_t)ctx->data_size;
    } else {
        if(!m->index || m->index>ctx->omf->segment_count) return bad("segment index out of range");
        for(size_t i=0;i<m->index-1;i++) m->off+=ctx->omf->segments[i].data_len;
        const omf_segment_t *seg=&ctx->omf->segments[m->index-1];
        if(seg->data_len>MAP_LIMIT) return bad("segment exceeds 24-bit range");
        if(seg->extern_ref_count)
            return bad("unresolved external reference; link the image first");
        /* SUPER ($F7) is expanded into reloc/interseg by rd_super (Apple Do_SUPER).
         * has_super_records is provenance only; materialize() applies those sites.
         * Foreign-file SUPER INTERSEG (file_num!=1) still refuses in materialize(). */
        m->len=(uint32_t)seg->data_len;
    }
    if(!m->len || m->base>=MAP_LIMIT || m->len>MAP_LIMIT-m->base)
        return bad("empty segment or runtime range outside 24-bit memory");
    return 0;
}
static int by_index(const void *a,const void *b) {
    const cov_map *x=*(const cov_map*const*)a,*y=*(const cov_map*const*)b;
    return (x->index>y->index)-(x->index<y->index);
}
static int by_base(const void *a,const void *b) {
    const cov_map *x=*(const cov_map*const*)a,*y=*(const cov_map*const*)b;
    return (x->base>y->base)-(x->base<y->base);
}
static int validate_maps(cov_map *m,size_t n) {
    const cov_map **order=(const cov_map**)malloc(n*sizeof(*order));
    if(!order)return bad("out of memory");
    for(size_t i=0;i<n;i++)order[i]=&m[i];
    qsort(order,n,sizeof(*order),by_index);
    for(size_t i=1;i<n;i++)if(order[i]->index==order[i-1]->index) {
        free(order);return bad("duplicate segment mapping");
    }
    qsort(order,n,sizeof(*order),by_base);
    for(size_t i=1;i<n;i++)if(order[i]->base<order[i-1]->base+order[i-1]->len) {
        free(order);return bad("overlapping runtime mappings; bind overlays in separate generations");
    }
    free(order);return 0;
}
static int patch(cov_map *m,uint8_t *occupied,uint32_t off,uint8_t size,int8_t shift,uint32_t value) {
    if(!size || size>4 || off>m->len || size>m->len-off || shift<=-32 || shift>=32)
        return bad("relocation size, shift or patch range invalid");
    if(shift>0) value<<=shift; else if(shift<0) value>>=-shift;
    for(unsigned k=0;k<size;k++) {
        if(occupied[off+k]) return bad("overlapping relocation patches");
        occupied[off+k]=1; m->bytes[off+k]=(uint8_t)(value>>(8*k));
    }
    return 0;
}
static int materialize(disasm_context_t *ctx,cov_map *m,size_t n) {
    for(size_t i=0;i<n;i++) {
        m[i].bytes=(uint8_t*)malloc(m[i].len);
        if(!m[i].bytes) return bad("out of memory");
        memcpy(m[i].bytes,ctx->data+m[i].off,m[i].len);
        if(!ctx->omf) continue;
        const omf_segment_t *seg=&ctx->omf->segments[m[i].index-1];
        uint8_t *occupied=(uint8_t*)calloc(m[i].len,1);
        if(!occupied) return bad("out of memory");
        int rc=0;
        for(size_t r=0;r<seg->reloc_count && !rc;r++) {
            const omf_reloc_t *q=&seg->relocs[r];
            rc=patch(&m[i],occupied,q->offset,q->size,(int8_t)q->shift,m[i].base+q->value);
        }
        for(size_t r=0;r<seg->interseg_count && !rc;r++) {
            const omf_interseg_t *q=&seg->intersegs[r];
            if(q->file_num!=1) {
                rc=bad("external file INTERSEG cannot be resolved from this source; link dependencies into one file");
                break;
            }
            size_t target=0, matches=0;
            /* Resolve the declared SEGNUM, not an assumed physical position. */
            for(size_t s=0;s<ctx->omf->segment_count;s++)
                if(ctx->omf->segments[s].seg_num==q->seg_num){target=s+1;matches++;}
            if(matches!=1) {rc=bad("unresolved or ambiguous intersegment target");break;}
            size_t j;for(j=0;j<n && m[j].index!=target;j++);
            if(j==n) {rc=bad("unmapped intersegment target; supply its runtime segment base");break;}
            rc=patch(&m[i],occupied,q->offset,q->size,(int8_t)q->shift,m[j].base+q->seg_offset);
        }
        free(occupied);if(rc) return rc;
    }
    return 0;
}

/* A start carries an instruction's full observed extent, not an arbitrary
 * byte-classification hint. Reject overlapping interpretations and proof that
 * has lost either its start or an operand, even with a recomputed checksum. */
static int validate_extents(disasm_context_t *ctx,const cov_map *m,
                            const uint8_t *bits,const uint8_t *modes) {
    size_t nb=(m->len+7)/8;
    uint8_t *seen=(uint8_t*)calloc(nb,1);
    if(!seen)return bad("out of memory");
    int rc=0;
    for(size_t j=0;j<m->len && !rc;j++)if(modes[j]) {
        mnemonic_t mnemonic;addr_mode_t addressing;uint32_t operand;
        int length=lib65816_decode(m->bytes+j,m->len-j,!(modes[j]&2),!(modes[j]&1),false,
                                  ctx->options.cpu_target,&mnemonic,&addressing,&operand);
        if(length<1 || (size_t)length>m->len-j ||
           m->bytes[j]!=ctx->data[m->off+j] ||
           (m->base+j)/65536!=(m->base+j+(size_t)length-1)/65536) {
            rc=bad("instruction extent crosses a boundary or uses an unsupported relocated opcode");
            break;
        }
        for(int k=0;k<length;k++) {
            size_t pos=j+(size_t)k;uint8_t mask=(uint8_t)(1u<<(pos%8));
            if((seen[pos/8]&mask) || !(bits[pos/8]&mask)) {
                rc=bad("instruction extent has overlapping starts or missing operand evidence");break;
            }
            seen[pos/8]|=mask;
        }
    }
    if(!rc && memcmp(seen,bits,nb))rc=bad("instruction extent has proof without an observed start");
    free(seen);return rc;
}

int coverage_export_plan(disasm_context_t *ctx) {
    const char *s=ctx->options.coverage_runtime_segments;
    if(!s || !*s) return bad("--coverage-plan requires --runtime-segments INDEX@HEX[,INDEX@HEX...]");
    cov_map *m=NULL;size_t n=0;int rc=-1;
    while(*s) {
        char *end;errno=0;unsigned long index=strtoul(s,&end,10);
        if(errno || end==s || *end!='@' || index>UINT32_MAX) {bad("invalid segment index; expected INDEX@HEX");goto done;}
        s=end+1;errno=0;unsigned long base=strtoul(s,&end,16);
        if(errno || end==s || (*end && *end!=',') || base>=MAP_LIMIT || n==MAP_COUNT_LIMIT)
            {bad("invalid runtime range or mapping list");goto done;}
        cov_map *grown=(cov_map*)realloc(m,(n+1)*sizeof(*m));
        if(!grown){bad("out of memory");goto done;}m=grown;
        memset(&m[n],0,sizeof(*m));m[n].index=(uint32_t)index;m[n].base=(uint32_t)base;n++;
        if(locate(ctx,&m[n-1])) goto done;
        s=end;if(*s && !*++s){bad("trailing comma in mapping list");goto done;}
    }
    if(validate_maps(m,n) || materialize(ctx,m,n)) goto done;
    uint8_t header[56]={0};size_t source_size;
    memcpy(header,"A2MAP1\0",8);put32(header+8,(uint32_t)n);put32(header+12,ctx->omf?2:1);
    if(identity(ctx,header+24,&source_size)) goto done;
    put64(header+16,source_size);
    FILE *f=fopen(ctx->options.coverage_plan_file,"wb");
    if(!f){bad("cannot create plan file");goto done;}
    bool ok=fwrite(header,1,sizeof(header),f)==sizeof(header);
    for(size_t i=0;i<n && ok;i++) {
        uint8_t desc[12];put32(desc,m[i].index);put32(desc+4,m[i].base);put32(desc+8,m[i].len);
        ok=fwrite(desc,1,12,f)==12 && fwrite(m[i].bytes,1,m[i].len,f)==m[i].len;
    }
    if(fclose(f)) ok=false;
    if(!ok){bad("failed writing complete coverage plan");goto done;}
    fprintf(stderr,"Coverage plan: %zu independently mapped segment(s), SHA-256 source identity; "
                   "load these relocated bytes, then cov map %s\n",n,ctx->options.coverage_plan_file);
    rc=0;
done:maps_free(m,n);return rc;
}

/* Ledger LOOPA-14 / LOOPAUDIT A27.  Evidence the caller explicitly requested
 * with --coverage and that cannot be read or parsed is refused (-1), the way
 * A2COV2 corruption and unbound OMF evidence already are.  INT-14 had left
 * these as warnings with exit 0, so a format bump (A2COV3) or a mistaken
 * hand-off of the fork's `cov counts write` profile JSON produced a
 * "successful" recovery that silently carried no evidence.  --coverage-optional
 * restores warn-and-continue for exactly this class (returns 0: no evidence);
 * it does not relax integrity or source-identity refusals. */
int coverage_unusable(const disasm_context_t *ctx, const char *why) {
    if (ctx->options.coverage_optional) {
        fprintf(stderr, "Warning: --coverage '%s': %s; --coverage-optional: "
                "continuing WITHOUT this evidence\n", ctx->options.coverage_file, why);
        return 0;
    }
    fprintf(stderr, "Error: --coverage '%s': %s (pass --coverage-optional to "
            "proceed without it)\n", ctx->options.coverage_file, why);
    return -1;
}

int coverage_read_bound(disasm_context_t *ctx,uint8_t **proof,uint8_t **starts) {
    *proof=NULL;*starts=NULL;
    FILE *f=fopen(ctx->options.coverage_file,"rb");
    if(!f)return coverage_unusable(ctx,"cannot open coverage evidence") < 0 ? -1 : 2;
    uint8_t head[32];size_t got=fread(head,1,sizeof(head),f);
    long file_size=-1;if(!fseek(f,0,SEEK_END))file_size=ftell(f);fclose(f);
    if(got<8 || memcmp(head,"A2COV2\0",8)) {
        bool v1 = got>=8 && !memcmp(head,"A2COV1",6);
        if(!v1) {
            /* Name what it looks like, so the hand-off error is obvious. */
            char why[160];size_t k=0;
            if(got>=3 && head[0]==0xEF && head[1]==0xBB && head[2]==0xBF)k=3;
            while(k<got && (head[k]==' '||head[k]=='\t'||head[k]=='\r'||head[k]=='\n'))k++;
            if(k<got && (head[k]=='{' || head[k]=='['))
                snprintf(why,sizeof why,"is JSON (a GSSquared `cov counts write` / "
                         "a2profile-v1 profile?), not an A2COV1 or A2COV2 coverage file");
            else if(got>=6 && !memcmp(head,"A2COV",5))
                snprintf(why,sizeof why,"is not an A2COV1 or A2COV2 coverage file: "
                         "unsupported format version '%.6s'",(const char*)head);
            else if(got<8)
                snprintf(why,sizeof why,"is not an A2COV1 or A2COV2 coverage file "
                         "(%zu-byte file, no magic)",got);
            else
                snprintf(why,sizeof why,"is not an A2COV1 or A2COV2 coverage file "
                         "(unrecognised magic)");
            return coverage_unusable(ctx,why) < 0 ? -1 : 2;
        }
        if(ctx->omf) return bad("unbound OMF evidence refused; generate --coverage-plan FILE "
            "--runtime-segments INDEX@HEX,..., then collect with GSSquared cov map FILE");
        return 0;
    }
    if(got!=32 || u32(head+12) || !u64(head+16) || !u64(head+24))return bad("invalid bound coverage header");
    if(file_size<40 || file_size>40*1024*1024)return bad("bound coverage size outside format limit");
    size_t size;uint8_t *data=read_file(ctx->options.coverage_file,&size);
    cov_map *m=NULL;size_t n=0;int rc=-1;
    if(!data)return bad("cannot read bound coverage");
    if(size<40 || artifact_hash(data,size-8)!=u64(data+size-8))
        {bad("artifact checksum mismatch or truncated evidence");goto done;}
    size-=8;
    uint32_t plan_size=u32(head+8);
    if(plan_size<56 || plan_size>MAP_LIMIT+12*MAP_COUNT_LIMIT+56 || size<32 || plan_size>size-32)
        {bad("truncated or oversized coverage plan");goto done;}
    const uint8_t *plan=data+32;
    n=u32(plan+8);
    if(memcmp(plan,"A2MAP1\0",8) || !n || n>MAP_COUNT_LIMIT || u32(plan+12)!=(ctx->omf?2u:1u))
        {bad("invalid plan format or map count");goto done;}
    uint8_t digest[32];size_t source_size;
    if(identity(ctx,digest,&source_size))goto done;
    if(source_size!=u64(plan+16) || memcmp(digest,plan+24,32))
        {bad("source identity mismatch: stale or different image/overlay");goto done;}
    m=(cov_map*)calloc(n,sizeof(*m));if(!m){bad("out of memory");goto done;}
    size_t p=56,total=0;
    for(size_t i=0;i<n;i++) {
        if(p>plan_size || plan_size-p<12){bad("truncated map descriptor");goto done;}
        m[i].index=u32(plan+p);m[i].base=u32(plan+p+4);uint32_t declared=u32(plan+p+8);p+=12;
        if(locate(ctx,&m[i]))goto done;
        if(declared!=m[i].len || m[i].len>plan_size-p || total>MAP_LIMIT-m[i].len)
            {bad("segment length or mapped range mismatch");goto done;}
        total+=m[i].len;p+=m[i].len;
    }
    if(p!=plan_size){bad("trailing plan data");goto done;}
    if(validate_maps(m,n) || materialize(ctx,m,n))goto done;
    p=56;
    for(size_t i=0;i<n;i++) {
        p+=12;
        if(memcmp(plan+p,m[i].bytes,m[i].len)){bad("relocated byte mismatch in source mapping");goto done;}
        p+=m[i].len;
    }
    *proof=(uint8_t*)calloc((ctx->data_size+7)/8,1);
    *starts=(uint8_t*)calloc(ctx->data_size,1);
    if(!*proof || !*starts){bad("out of memory");goto done;}
    p=32+plan_size;size_t covered=0,seeded=0;
    for(size_t i=0;i<n;i++) {
        size_t nb=(m[i].len+7)/8;
        if(p>size || nb>size-p || m[i].len>size-p-nb){bad("truncated mapped coverage");goto done;}
        const uint8_t *bits=data+p,*modes=bits+nb;
        if((m[i].len&7) && (bits[nb-1]>>(m[i].len&7))){bad("nonzero bitmap padding");goto done;}
        for(size_t j=0;j<m[i].len;j++) {
            bool ex=(bits[j/8]>>(j%8))&1;uint8_t mode=modes[j];size_t off=m[i].off+j;
            if(mode && (!ex || !(mode&0x80) || (mode&0x60) || (mode&0x18)>0x10 ||
                         ((mode&4) && (mode&3)) ||
                         ((mode&0x18)!=0x10 && (mode&7)!=4)))
                {bad("invalid instruction-start or mode evidence");goto done;}
            if(mode && ctx->options.cpu_target!=(cpu_target_t)(1u<<((mode>>3)&3))) {
                bad("CPU target mismatch; use --cpu matching the recorded execution CPU");goto done;
            }
            if(ex){(*proof)[off/8]|=(uint8_t)(1u<<(off%8));covered++;}
            if(mode){(*starts)[off]=mode;seeded++;}
        }
        if(validate_extents(ctx,&m[i],bits,modes))goto done;
        p+=nb+m[i].len;
    }
    if(p!=size){bad("trailing bound coverage data");goto done;}
    fprintf(stderr,"Coverage: validated source SHA-256, %zu segment map(s), run=%llu generation=%llu; "
            "%zu bytes in image, %zu observed instruction starts\n",n,
            (unsigned long long)u64(head+16),(unsigned long long)u64(head+24),covered,seeded);
    rc=1;
done:
    maps_free(m,n);free(data);
    if(rc<0){free(*proof);free(*starts);*proof=NULL;*starts=NULL;}
    return rc;
}
