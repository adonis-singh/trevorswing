#!/usr/bin/env bash
# Regenerate the retained ped trees; native services and actual per-call TEB are required by the runtime.
set -euo pipefail
cd "$(dirname "$0")/../../.."
python3 - "$@" <<'PY'
from pathlib import Path
import re,shlex,subprocess,sys
roots=['1b67620','1b42d00','1b50640','1b53480','1b49250','1077ec0','106f530']
selected=set(sys.argv[1:])
if selected-set(roots):raise SystemExit(f'unknown ped roots {sorted(selected-set(roots))}')
if selected:roots=[root for root in roots if root in selected]
bounded={
    '1b67620':['narrow/process-walk-118','ped-runtime/traces/turns-pp_process-1008',
               'ped-runtime/traces/terrain-pp_process-42','ped-runtime/traces/terrain-pp_process-298'],
    '1b42d00':['narrow/post-walk-1','ped-runtime/traces/turns-pp_post-0'],
    '1b53480':['narrow/impacts-walk-903','ped-runtime/traces/turns-pp_impacts-1751',
               'ped-runtime/traces/terrain-pp_impacts-160','ped-runtime/traces/terrain-pp_impacts-257',
               'ped-runtime/traces/turns-pp_impacts-1488','ped-runtime/traces/turns-pp_impacts-1752',
               'ped-runtime/traces/terrain-pp_impacts-175','ped-runtime/traces/terrain-pp_impacts-235',
               'ped-runtime/traces/terrain-pp_impacts-278','ped-runtime/traces/terrain-pp_impacts-301'],
    '1b49250':['ped-runtime/traces/turns-pp_mover-14','ped-runtime/traces/turns-pp_mover-15',
               'ped-runtime/traces/terrain-pp_mover-0','ped-runtime/traces/terrain-pp_mover-4'],
    '106f530':[f'narrow/{name}-{index}' for name,indices in [('turns',[1850,2857,2873]),('terrain',[1432,1631,2442,4466])] for index in indices]
               +['ped-runtime/traces/terrain-nf_pair-4479','ped-runtime/traces/terrain-nf_pair-4481'],
}
for root in roots:
    p=Path(f'engine/src/physics/ped/{root}.inc')
    args=shlex.split(p.read_text().splitlines()[1][3:])
    args[args.index('--gs')+1]='pedTeb()'
    if root=='1077ec0':
        # Simulator owns this existing shared C export; colliderCall invokes the local retained root.
        for i in range(len(args)-2,-1,-1):
            if args[i]=='--export' and args[i+1]==root:del args[i:i+2]
    elif not any(args[i]=='--export' and args[i+1]==root for i in range(len(args)-1)):args+=['--export',root]
    for k in range(len(args)-1):
        if args[k] not in ('--call','--icall'):continue
        address=args[k+1].split('=')[0]
        if address in ['241aa30','138150','1381b0','15f120','15f480','c15d50','51215ac','5121374','5121f0c']:
            args[k+1]=f'{address}=tse::traffic::CallTrafficService(c,G(0x{address}),{{entry_rsp}}'+(',true);' if args[k]=='--icall' else ');')
    if root=='1b67620':
        # ff1b00 is the checked canonical world fragment-child query, with full native CPU/caller stack.
        if not any(args[i]=='--call' and args[i+1].startswith('ff1b00=') for i in range(len(args)-1)):
            args+=['--call','ff1b00=tse::traffic::CallTrafficService(c,G(0xff1b00),{entry_rsp});']
    if root in bounded:
        traces=[Path(f'data/scratch/physics-runtime/{name}.trace') for name in bounded[root]]
        observed={}
        for trace in traces:
            if not trace.exists():raise SystemExit(f'missing bounded trace {trace}')
            if str(trace) not in args:args+=['--executed',str(trace)]
            for site,target in re.findall(r'icall 0x([0-9a-f]+) -> rva 0x([0-9a-f]+)',trace.with_suffix('.log').read_text()):observed.setdefault(site,set()).add(target)
        for site,targets in observed.items():
            found=False
            for i,v in enumerate(args):
                if v.startswith(site+'=@'):
                    args[i]=site+'=@'+','.join(sorted(set(v.split('@')[1].split(','))|targets,key=lambda s:int(s,16)));found=True;break
            if not found:args+=['--site',site+'=@'+','.join(sorted(targets,key=lambda s:int(s,16)))]
    with p.open('w') as f:subprocess.run(args,stdout=f,check=True)
    print(root,flush=True)
PY
