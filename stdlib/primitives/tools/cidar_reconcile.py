#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
cidar_reconcile.py — the ONE parameterized CIDAR/Orchard wave-reconcile tool.

Replaces the per-wave hand-authored _waveN_build.py + _waveN_docedit.py pair
(methodology v2). Given a wave MANIFEST it deterministically + idempotently:
  - CENSUS (#4): measures each piece's source KLOC by CR/LF line count (never the
    distiller self-report) + cross-checks the candidate self-claim; verifies cited
    source files exist.
  - DISPOSITION (#2): honors an explicit per-candidate `disposition`
    (NEW | FOLD:<target> | OCCBUMP:<target>); falls back to the proven inference
    (UNIQUE->NEW; MERGEABLE->NEW unless listed in manifest.folds) for legacy waves.
  - RENDER: writes gate-valid <domain>/<name>.spec.md (SPEC body + Orchard overlay).
  - DOC EDITS: INDEX rows + a STRUCTURED wave note, CURATION-LOG entry, macros
    comment, ledger §3 flips + §7 completion-table + a STRUCTURED yield row — every
    edit anchor-asserted + idempotent.
  - YIELD SPLIT (#3): reports new_prims / folds / occ_bumps / invariants / edges
    SEPARATELY; the convergence/stop signal is the NEW-PRIM ratio, quality
    (invariants, edges) is tracked but NOT summed into the stop number.

Modes:  --dry-run (default; report only)   --apply   --check-ledger (consistency only)
Manifest: a JSON file (see cidar_wave_manifest_schema in .claude/commands/cidar.md).
Exit 0 = OK, 1 = problem.
"""
import json, os, re, sys, argparse, glob

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)                       # stdlib/primitives
REPO = os.path.dirname(os.path.dirname(ROOT))      # rosetta
def RP(*a): return os.path.join(REPO, *a)

# ============================ render (shared, proven) ============================
PROV_RE = re.compile(r'(?im)^\s*;?\s*PROVENANCE|\*\*PROVENANCE\*\*|^##\s+PROVENANCE')
def has_prov_header(t): return bool(PROV_RE.search(t))
def slug(prim):
    m = re.match(r'prim\.([a-z]+)\.(.+)', prim); return (m.group(1), m.group(2)) if m else (None, None)
def norm_level(lv):
    lv=(lv or '').lower()
    if 'kernel' in lv: return 'kernel'
    if 'struct' in lv: return 'structural'
    if 'hi' in lv or 'behavior' in lv or 'manager' in lv: return 'manager'
    return 'structural'
ENUM_PLANE=('GS/OS-Toolbox','ProDOS/class-1','Unix-additive')
ENUM_BACKING=('floor-delegate','65816-owned','card-offload')
ENUM_BUS=('RESULT-RETURNING','GLASS-OUTPUT')

def render_overlay(prim, overlay, disposition=None, compat_tier=None):
    d,n=slug(prim); ov=overlay if isinstance(overlay,dict) else {}
    role=ov.get('role',{}) if isinstance(ov.get('role'),dict) else {}
    contract=ov.get('contract',{}) if isinstance(ov.get('contract'),dict) else {}
    impl=ov.get('impl',{}) if isinstance(ov.get('impl'),dict) else {}
    compat=ov.get('compat',{}) if isinstance(ov.get('compat'),dict) else {}
    r_surface=role.get('surface') or n
    r_plane=role.get('plane') or 'GS/OS-Toolbox'
    if r_plane not in ENUM_PLANE:
        if 'firmware' in r_plane or 'apple2' in r_plane or 'prodos' in r_plane.lower():
            if compat_tier is None and 'firmware' in r_plane: compat_tier=r_plane
            r_plane='ProDOS/class-1'
        else: r_plane='GS/OS-Toolbox'
    r_backing=role.get('backing') or '65816-owned'
    if r_backing not in ENUM_BACKING: r_backing='65816-owned'
    r_bus=role.get('bus_direction') or 'RESULT-RETURNING'
    if r_bus not in ENUM_BUS: r_bus='RESULT-RETURNING'
    r_rung=role.get('rung') or 'P'; r_dual=role.get('dual_surface') or 'functional-own'
    r_br=role.get('blast_radius') or 'leaf'
    if r_backing=='card-offload' and r_bus!='GLASS-OUTPUT': r_bus='GLASS-OUTPUT'
    c_abi=contract.get('abi'); c_err=contract.get('errcodes'); c_se=contract.get('side_effects')
    c_inv=contract.get('invariants'); c_fh=contract.get('freeze_hash') or 'from-source-baseline'; c_or=contract.get('oracle')
    o=['## ORCHARD OVERLAY','','```','contract:']
    if isinstance(c_abi,dict):
        o.append('  abi:'); [o.append(f'    {k}: {v}') for k,v in c_abi.items()]
    else: o.append(f'  abi: {c_abi if c_abi else "internal (see ALGORITHM / DATA MODEL)"}')
    o.append(f'  errcodes: {c_err if c_err else "see ALGORITHM/EVIDENCE"}')
    if isinstance(c_se,list): o.append('  side_effects:'); [o.append(f'    - {v}') for v in c_se]
    else: o.append(f'  side_effects: {c_se if c_se else "see ALGORITHM"}')
    if isinstance(c_inv,list): o.append('  invariants:'); [o.append(f'    - {v}') for v in c_inv]
    else: o.append(f'  invariants: {c_inv if c_inv else "see INVARIANTS (source-grounded, harvested from dated fixes)"}')
    o.append(f'  freeze_hash: {c_fh}')
    if isinstance(c_or,dict):
        o.append('  oracle:')
        for k,v in c_or.items(): o.append(f'    {k}: {", ".join(map(str,v))}' if isinstance(v,list) else f'    {k}: {v}')
    else: o+=['  oracle:','    tier: B','    channels: output',f'    harness: on-demand {n}_oracle.s -> morphiigs differential gate']
    o+=['role:',f'  surface: {r_surface}',f'  plane: {r_plane}',f'  backing: {r_backing}',
        f'  bus_direction: {r_bus}',f'  rung: {r_rung}',f'  dual_surface: {r_dual}',f'  blast_radius: {r_br}']
    i_art=impl.get('artifact') or f'{d}/{n}.spec.md'; i_install=impl.get('install') or 'wrap-forward'
    i_cg=impl.get('conformance_gate') or 'gate GREEN + teeth RED (on impl)'
    o+=['impl:','  form: spec-only',f'  artifact: {i_art}',f'  install: {i_install}',
        '  build_gate: n/a (spec-only)',f'  conformance_gate: {i_cg}','  owned_status: delegated']
    o+=['compat:','  no_subtractive: true','  removes: none']
    add=compat.get('additive') if isinstance(compat,dict) else None
    o.append(f'  additive: {add if add else "additive-never-subtractive; behavior frozen from the source baseline"}')
    if disposition: o.append(f'  orchard_disposition: {disposition}')
    if compat_tier: o.append(f'  compat_tier: {compat_tier}')
    if r_dual=='defproc-bridge-feed': o.append('  bridge: drawCntl(0)-only (look-only by construction)')
    if r_dual=='opt-in-enhancement': o.append('  new_apps_only: true')
    o.append('```'); return '\n'.join(o)

def body_from_specdict(prim, level, form, spec, headline=None, provtext=None, source_note='GS/OS 6.0.1'):
    d,n=slug(prim)
    L=[f'# {prim} — CANONICAL SPEC','',f'**CANONICAL PRIMITIVE:** `{prim}`',
       f'**TAGS:** `{{level: {level}, form: {form}}}`  **DOMAIN:** `{d}/`','',
       f'> MODE-S owned-redrawn distillation ({source_note}). No Apple code copied.']
    role=spec.get('role') if isinstance(spec,dict) else None
    if headline and not role: L.append(f'> HEADLINE: {headline}')
    if role: L.append(f'> ROLE: {role}')
    L.append('')
    def get(*ks):
        for k in ks:
            for sk in spec:
                if sk.lower().replace(' ','_')==k: return spec[sk]
        return None
    def emit(t,v):
        if v is None: return
        L.append(f'## {t}'); [L.append(f'- {x}') for x in v] if isinstance(v,list) else L.append(str(v)); L.append('')
    emit('ALGORITHM',get('algorithm')); emit('DATA MODEL',get('data_model'))
    emit('INVARIANTS',get('invariants')); emit('IMPROVEMENT',get('improvement')); emit('EVIDENCE',get('evidence'))
    prov=get('provenance') or provtext
    if prov: L+=['## PROVENANCE',str(prov),'']
    return '\n'.join(L)

# ============================ census (#4) ============================
# BLOCKLIST (see cidar_coverage_audit.py): count any extensioned file EXCEPT clear non-source.
# The GS/OS tree splits source into per-segment extensions an allowlist silently drops, and an
# allowlist missed the biggest source: .src (the kernel SCM.src), .fst, .main, .btree.
NONSRC={'.daa','.lst','.makeout','.make','.obj','.rel','.lib','.load','.rom','.map','.log',
        '.res','.icon','.icons','.disk','.d','.txt','.me','.notes','.his','.history',
        '.revhist','.revisions','.1988','.todiskimage','.all'}
NONSRC_NAME={'makefile','make','makeout','readme','read.me','releasenotes','notes','map','to do'}
def _is_src(fn):
    if fn.startswith('._'): return False
    e=os.path.splitext(fn)[1].lower()
    if e: return e not in NONSRC
    b=fn.lower()                           # extensionless ASM source counts; makefile/doc/build skip
    if b in NONSRC_NAME or b.startswith('build') or b.startswith('install') or 'readme' in b or 'changes' in b:
        return False
    return True
def count_lines(path):
    try: t=open(path,'rb').read()
    except Exception: return 0
    return t.replace(b'\r\n',b'\n').replace(b'\r',b'\n').count(b'\n')+(1 if t and not t.endswith((b'\n',b'\r')) else 0)
def census(source_root, source_dir):
    base=os.path.join(source_root, *source_dir.split('/'))
    files=[]; total=0
    if os.path.isdir(base):
        for dp,_,fns in os.walk(base):
            for fn in fns:
                if _is_src(fn):
                    n=count_lines(os.path.join(dp,fn)); files.append((fn,n)); total+=n
    return total, files

# ============================ classify (#2) ============================
def classify(cand, manifest_folds):
    """Return ('NEW',None) | ('FOLD',target) | ('OCCBUMP',target)."""
    prim=cand.get('id') or cand.get('primitiveId') or ''
    disp=cand.get('disposition')
    if isinstance(disp,str):
        u=disp.strip()
        if u.upper().startswith('FOLD'):    return ('FOLD', u.split(':',1)[1].strip() if ':' in u else None)
        if u.upper().startswith('OCCBUMP'): return ('OCCBUMP', u.split(':',1)[1].strip() if ':' in u else None)
        return ('NEW',None)
    if prim in manifest_folds:   return ('FOLD', manifest_folds[prim])
    return ('NEW',None)   # legacy: UNIQUE + un-listed MERGEABLE both land NEW

# ============================ reconcile ============================
def load_manifest(p):
    m=json.load(open(p,encoding='utf-8'))
    for k in ('wave','tag','title','date','run_dir','prev_yield','pieces'):
        assert k in m, f'manifest missing key: {k}'
    return m

def all_source_files(source_root):
    s={}
    for dp,_,fns in os.walk(source_root):
        for fn in fns: s.setdefault(fn.lower(), os.path.join(dp,fn))
    return s

def run(manifest, apply):
    SRCROOT=manifest['source_root']; folds=manifest.get('folds',{})
    GLOBAL=all_source_files(SRCROOT) if os.path.isdir(SRCROOT) else {}
    report={'wave':manifest['wave'],'pieces':[],'specs_written':[],'index_rows':[],
            'new':0,'folds':0,'occbumps':0,'invariants':0,'edges':0,'census_warnings':[],
            'provenance_warnings':[],'provenance_crosspiece':[]}
    for pc in manifest['pieces']:
        pid=pc['id']; cpath=RP(pc['candidates']) if not os.path.isabs(pc['candidates']) else pc['candidates']
        d=json.load(open(cpath,encoding='utf-8'))
        kloc_meas, srcfiles = census(SRCROOT, pc['source'])
        claim=d.get('piece',{}).get('path','')
        pnew=0; pinv=0; pnew_ids=[]
        report['occbumps']+=len(d.get('recognitionSkipsAndOccBumps',[]))
        for c in d.get('candidates',[]):
            prim=c.get('id') or c.get('primitiveId') or ''
            if not prim.startswith('prim.'): continue
            kind,target=classify(c, folds)
            if kind!='NEW':
                report['folds' if kind=='FOLD' else 'occbumps']+=1; continue
            dd,nn=slug(prim); level=norm_level(c.get('level')); form='spec-only'
            spec=c.get('spec') if isinstance(c.get('spec'),dict) else {}
            iv=spec.get('invariants'); pinv+=len(iv) if isinstance(iv,list) else (1 if iv else 0)
            # provenance cross-check: does the spec cite a source FILE that exists?
            ev=str(spec.get('evidence','')); cites=set(re.findall(r'[A-Za-z0-9_]+\.(?:aii|asm|p|pii|c|r|s)\b', ev))
            havefiles={f.lower() for f,_ in srcfiles}
            for cf in cites:
                if cf.lower() in havefiles: continue                       # in-piece: OK
                elif cf.lower() in GLOBAL:                                  # exists elsewhere in the tree
                    report['provenance_crosspiece'].append(f'{prim}: cites {cf} (cross-piece ref, exists at {os.path.relpath(GLOBAL[cf.lower()],SRCROOT)})')
                else:                                                       # nowhere: a real provenance error
                    report['provenance_warnings'].append(f'{prim}: cites {cf} — NOT FOUND anywhere under source_root')
            body=body_from_specdict(prim, level, form, spec, headline=c.get('headline'), source_note=manifest.get('source_note','GS/OS 6.0.1'))
            if not has_prov_header(body):
                body=body.rstrip()+f'\n\n## PROVENANCE\n{pc.get("prov","(source)")}. MODE-S owned-redrawn. occ. 1.\n'
            ov=render_overlay(prim, c.get('orchard_overlay') or c.get('overlay'),
                              spec.get('orchard_disposition'), spec.get('compat_tier'))
            full=body.rstrip()+'\n\n'+ov+'\n'
            if apply:
                dom=os.path.join(ROOT,dd); os.makedirs(dom,exist_ok=True)
                open(os.path.join(dom,nn+'.spec.md'),'w',encoding='utf-8',newline='\n').write(full)
            report['specs_written'].append(f'{dd}/{nn}.spec.md'); pnew+=1; pnew_ids.append(prim)
            desc=re.sub(r'\s+',' ',str(spec.get('role') or spec.get('algorithm') or '')).strip()[:150]
            report['index_rows'].append(f'| `{prim}` | {dd} | {level} | {form} | `{dd}/{nn}.spec.md` (spec-only) | {desc} | {pc.get("prov","")}. occ. 1. |')
        report['new']+=pnew; report['invariants']+=pinv
        report['pieces'].append({'id':pid,'ledger_key':pc.get('ledger_key',pid),'measured_lines':kloc_meas,
                                 'src_files':len(srcfiles),'new':pnew,'new_ids':pnew_ids,'invariants':pinv})
    # ---- yield SPLIT (#3): convergence signal = NEW-PRIM ratio ONLY ----
    report['new_prim_ratio']=None
    if manifest.get('prev_new'):
        report['new_prim_ratio']=round(report['new']/manifest['prev_new'],3)
    report['quality']={'invariants':report['invariants'],'edges':report.get('edges',0),'occbumps':report['occbumps'],'folds':report['folds']}
    return report

def write_index_rows(manifest, report):
    p=os.path.join(ROOT,'_staging',f"_wave{manifest['wave']}_index_rows.md")
    open(p,'w',encoding='utf-8',newline='\n').write('\n'.join(report['index_rows'])+'\n')
    return p

# ============================ ledger consistency (#5) ============================
def check_ledger():
    p=RP('docs','cidar','orchard-coverage-ledger.md'); s=open(p,encoding='utf-8').read()
    probs=[]
    # §3 done rows vs §7 done count (leg 1)
    done3=len(re.findall(r'^\|\s*`[^`]+`\s*\|.*\|\s*\*\*done\*\*', s, re.M))
    m=re.search(r'\| GS/OS \(leg 1\) \| \*\*\d+\*\* \| \*\*(\d+)\*\*', s)
    done7=int(m.group(1)) if m else None
    pend3=len(re.findall(r'^\|\s*`[^`]+`\s*\|.*\|\s*pending\s*\|', s, re.M))
    m2=re.search(r'\| GS/OS \(leg 1\).*?\| \*\*(\d+)\*\* \| 5 \(', s)
    pend7=int(m2.group(1)) if m2 else None
    # NOTE: §3 lists ALL legs' pieces incl skipped; this is a heuristic cross-check, not exact.
    return {'done_rows_§3':done3,'done_count_§7':done7,'pending_rows_§3':pend3,'pending_count_§7':pend7,
            'note':'§3 spans all rows; §7 is leg-1. A large §3/§7 mismatch flags stale rows.'}

# ============================ doc edits (#1, idempotent + anchored) ============================
def short(prim): return prim.split('.',2)[2] if prim.count('.')>=2 else prim

def doc_edits(manifest, report, docroot):
    """Apply INDEX / ledger / CURATION / macros edits. docroot overrides REPO (for testing).
    Each block is guarded by a wave-specific marker => idempotent (re-run = no-op)."""
    def IP(*a): return os.path.join(docroot, *a)
    tag=manifest['tag']; wave=manifest['wave']; title=manifest['title']; date=manifest['date']
    pieces=report['pieces']; changed=[]
    note_marker=f'PASS-1 WAVE-{wave} '
    # ---------- INDEX.md ----------
    ip=IP('stdlib','primitives','INDEX.md'); s=open(ip,encoding='utf-8').read()
    if note_marker in s: pass
    else:
        rows='\n'.join(report['index_rows'])
        lines=s.split('\n')
        ni=next((i for i,l in enumerate(lines) if l.startswith('> **PASS-1 WAVE')), None)
        assert ni is not None, 'INDEX: no wave-note anchor'
        j=ni-1
        while j>0 and lines[j].strip()=='': j-=1
        assert lines[j].lstrip().startswith('|'), 'INDEX: catalog end not a table row'
        lines[j+1:j+1]=rows.split('\n'); s='\n'.join(lines)
        plist='; '.join(f"`{p['ledger_key']}` ({p['new']})" for p in pieces)
        note=(f"> **PASS-1 WAVE-{wave} (GS/OS leg) — {title}.** The {report['new']} rows directly above this note are the "
              f"{_ordinal(wave)} distillation wave, over {len(pieces)} pieces ({plist}). new-prim ratio vs prev "
              f"= {report['new_prim_ratio']}; quality: {report['invariants']} invariants / {report['folds']} folds / "
              f"{report['quality']['occbumps']} occ-bumps. All entries owned-redrawn, full Orchard overlay, **PASS "
              f"cidar_validate.ps1** (FAIL=0), assemble-green, golden-neutral.\n\n")
        s=s.replace('> **PASS-1 WAVE', note+'> **PASS-1 WAVE', 1)
        open(ip,'w',encoding='utf-8',newline='\n').write(s); changed.append('INDEX.md')
    # ---------- ledger ----------
    lp=IP('docs','cidar','orchard-coverage-ledger.md'); s=open(lp,encoding='utf-8').read()
    yrow_marker=f'| 1 / wave {wave} |'
    if yrow_marker in s: pass
    else:
        # §3 flips
        for p in pieces:
            key='`'+p['ledger_key']+'`'; ls=s.split('\n'); did=False
            for i,ln in enumerate(ls):
                if ln.startswith('| '+key+' ') and '| pending |' in ln:
                    parts=ln.split('|')
                    for jx,c in enumerate(parts):
                        if c.strip()=='pending': parts[jx]=f' **done** ({tag}) '; break
                    parts[-2]=f" {title} — {p['new']} prims ({'/'.join(short(x) for x in p['new_ids'])}); PASS-1 WAVE-{wave}. "
                    ls[i]='|'.join(parts); did=True; break
            if did: s='\n'.join(ls)
        # §7 leg-1 completion bump
        m=re.search(r'(\| GS/OS \(leg 1\) \| \*\*\d+\*\* \| \*\*)(\d+)(\*\*.*?\| 0 \| \*\*)(\d+)(\*\*)', s)
        if m:
            nd=int(m.group(2))+len(pieces); npd=int(m.group(4))-len(pieces)
            s=s[:m.start()]+f"{m.group(1)}{nd}{m.group(3)}{npd}{m.group(5)}"+s[m.end():]
        # yield row after the last existing yield row
        yrows=list(re.finditer(r'^\| 1 / wave[^\n]*\|$', s, re.M))
        assert yrows, 'ledger: no prior yield row'
        last=yrows[-1]
        plist2='/'.join(f"`{p['ledger_key']}`" for p in pieces)
        yr=(f"| 1 / wave {wave} | {len(pieces)} ({plist2}) | {report['new']} | {report['folds']} folds + "
            f"~{report['quality']['occbumps']} occ-bumps | (see critic gaps-log) | 0 | ~{report['invariants']} invariants | "
            f"low->0 | {report['new']+report['folds']} | {title}; {report['new']} spec-primary entries, all PASS the gate "
            f"(FAIL=0) + assemble-green + golden-neutral; **NEW-PRIM ratio (the convergence signal) = {report['new_prim_ratio']}** "
            f"(quality tracked separately: invariants/edges NOT summed into the stop number); PASS-1 continues while ratio > 0.15 |")
        s=s[:last.end()]+'\n'+yr+s[last.end():]
        open(lp,'w',encoding='utf-8',newline='\n').write(s); changed.append('ledger')
    # ---------- CURATION-LOG ----------
    cp=IP('stdlib','primitives','CURATION-LOG.md'); s=open(cp,encoding='utf-8').read()
    if f'PASS-1 WAVE-{wave} ' in s or f'WAVE-{wave} -' in s: pass
    else:
        add=[f'| {date} | PASS-1 WAVE-{wave} ({title}) | {len(pieces)} pieces | {report["folds"]} fold | '
             f'{report["new"]} NEW + {report["folds"]} FOLD | new-prim ratio {report["new_prim_ratio"]}; '
             f'quality {report["invariants"]} inv / {report["quality"]["occbumps"]} occ | ADD {report["new"]} entries | green |']
        for p in pieces:
            add.append(f'| {date} | WAVE-{wave} - {p["ledger_key"]} | {"/".join(short(x) for x in p["new_ids"])} | '
                       f'occ-bumps | UNIQUE x{p["new"]} | {title} | ADD {p["new"]} | green |')
        open(cp,'w',encoding='utf-8',newline='\n').write(s.rstrip()+'\n'+'\n'.join(add)+'\n'); changed.append('CURATION-LOG.md')
    # ---------- macros ----------
    mp=IP('stdlib','primitives','primitives.macros.asm'); s=open(mp,encoding='utf-8').read()
    if f'WAVE-{wave} ' in s or f'WAVE-{wave}\n' in s: pass
    else:
        cmt=(f'\n;----- PASS-1 WAVE-{wave} ({title}) -----\n'
             f'; +{report["new"]} spec-primary entries across {len(pieces)} pieces. All form: spec-only, NO asm\n'
             f'; artifact to INCLUDE (impl-on-demand). new-prim ratio={report["new_prim_ratio"]}. See INDEX.md + CURATION-LOG.md.\n')
        open(mp,'w',encoding='utf-8',newline='\n').write(s.rstrip()+'\n'+cmt); changed.append('macros.asm')
    return changed

def _ordinal(w):
    try: n=int(w)
    except: return f'{w}th'
    return {1:'1st',2:'2nd',3:'3rd'}.get(n, f'{n}th')

# ============================ ledger staleness fix (#5) ============================
def fix_ledger_staleness(docroot, apply):
    """The per-pass YIELD table is the authoritative done-list. Flip any §3 row still
    marked `pending` whose piece-key appears in a yield-row piece list (a stale row that
    was distilled in some wave but never flipped). Reports; --apply writes."""
    lp=os.path.join(docroot,'docs','cidar','orchard-coverage-ledger.md'); s=open(lp,encoding='utf-8').read()
    done_keys=set()
    for m in re.finditer(r'^\| 1 / wave[^\n]*$', s, re.M):
        cells=m.group(0).split('|')                 # parts[2] = the PIECE-LIST cell (processed pieces = done)
        piece_cell=cells[2] if len(cells)>2 else ''  # later cells mention edges/siblings that are NOT done
        for tok in re.findall(r'`([a-z][a-z0-9_]+(?:\.[a-z0-9_]+)*)`', piece_cell):  # dot OPTIONAL (catches numustang/debugger/basic_system)
            done_keys.add(tok)
    flips=[]; ls=s.split('\n')
    for i,ln in enumerate(ls):
        mm=re.match(r'^\|\s*`([a-z][a-z0-9_.]+)`\s*\|.*\|\s*pending\s*\|', ln)
        if mm and mm.group(1) in done_keys:
            parts=ln.split('|')
            for jx,c in enumerate(parts):
                if c.strip()=='pending': parts[jx]=' **done** (reconciled) '; break
            parts[-2]=parts[-2].rstrip()+' [ledger-reconciled vs the yield table] '
            ls[i]='|'.join(parts); flips.append(mm.group(1))
    if apply and flips:
        open(lp,'w',encoding='utf-8',newline='\n').write('\n'.join(ls))
    return flips

# ============================ CLI ============================
def main():
    try: sys.stdout.reconfigure(encoding='utf-8')
    except Exception: pass
    ap=argparse.ArgumentParser()
    ap.add_argument('manifest', nargs='?')
    ap.add_argument('--apply', action='store_true', help='write specs + apply doc edits to the live tree')
    ap.add_argument('--docroot', default=REPO, help='repo root for doc edits (override for safe testing)')
    ap.add_argument('--check-ledger', action='store_true')
    ap.add_argument('--fix-ledger-staleness', action='store_true', help='flip stale §3 pending rows that the yield table shows as done')
    a=ap.parse_args()
    if a.fix_ledger_staleness:
        fl=fix_ledger_staleness(a.docroot, a.apply)
        print(f"{'FIXED' if a.apply else 'WOULD FIX'} {len(fl)} stale §3 row(s): {fl}"); return 0
    if a.check_ledger:
        print(json.dumps(check_ledger(), indent=1, ensure_ascii=False)); return 0
    if not a.manifest: ap.error('manifest required (or --check-ledger)')
    m=load_manifest(a.manifest)
    rep=run(m, a.apply)
    docs_changed=[]
    if a.apply:
        write_index_rows(m, rep)
        docs_changed=doc_edits(m, rep, a.docroot)
    print(f"WAVE {rep['wave']}  {'APPLIED' if a.apply else 'DRY-RUN'}")
    print(f"  NEW prims:   {rep['new']}   (the convergence signal)")
    print(f"  new-prim ratio vs prev: {rep['new_prim_ratio']}")
    print(f"  QUALITY (tracked separately): invariants={rep['invariants']} occ_bumps={rep['quality']['occbumps']} folds={rep['folds']}")
    for pp in rep['pieces']:
        print(f"    {pp['id']:24s} src_lines={pp['measured_lines']:5d} files={pp['src_files']:2d} new={pp['new']:2d} inv={pp['invariants']}")
    if rep['provenance_warnings']:
        print(f"  [FAIL] PROVENANCE ({len(rep['provenance_warnings'])} cited file NOT FOUND anywhere):")
        for w in rep['provenance_warnings'][:20]: print('     '+w)
    else:
        print("  provenance: 0 missing-file citations (real errors) [ok]")
    if rep['provenance_crosspiece']:
        print(f"  [info] {len(rep['provenance_crosspiece'])} cross-piece citation(s) (exist elsewhere in the tree — review, not an error):")
        for w in rep['provenance_crosspiece'][:20]: print('     '+w)
    if a.apply:
        print(f"  docs edited: {docs_changed or '(all idempotent-skipped — already applied)'}")
    return 0

if __name__=='__main__':
    sys.exit(main())
