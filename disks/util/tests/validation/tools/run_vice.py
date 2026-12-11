"""Run the real PRG in Kawari x64sc; fail closed on incomplete execution."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys


def decode(raw, manifest):
    if len(raw) != 2048 or raw[:4] != b'KWT\x01':
        raise ValueError('Missing or invalid native result buffer')
    statuses={0:'NOT RUN',1:'PASS',2:'FAIL',3:'SKIP',4:'TIMEOUT'}
    cases=[]
    for index,case in enumerate(manifest['cases']):
        r=raw[32+8*index:40+8*index]
        cases.append(dict(case,status=statuses.get(r[1],'INVALID'),record_id=r[0],expected=r[2],actual=r[3],address=int.from_bytes(r[4:6],'little'),index=int.from_bytes(r[6:8],'little')))
    complete=raw[4]==1 and raw[15]==len(cases) and all(c['record_id']==c['id'] and c['status'] in ('PASS','FAIL','SKIP') for c in cases)
    return {'state':raw[4],'complete':complete,'passed':raw[5],'failed':raw[6],'skipped':raw[7],'completed_cases':raw[15],'firmware':f'{raw[8]}.{raw[9]}','capabilities':list(raw[10:12]),'chip_model':raw[12],'lock_status':raw[13],'cases':cases}


def main():
    p=argparse.ArgumentParser()
    p.add_argument('--vice',required=True)
    p.add_argument('--data',required=True)
    p.add_argument('--build',default=str(Path(__file__).resolve().parents[1]/'build'))
    p.add_argument('--standard',choices=['pal','ntsc','ntscold','paln'],default='pal')
    p.add_argument('--visuals',action='store_true')
    p.add_argument('--media',choices=['prg','d64'],default='prg')
    p.add_argument('--output',help='Separate output directory for this run')
    p.add_argument('--color',choices=['rgb','yuv'],help='Pass -VICIIkawaricolor (needs a VICE with the option). '
                   'The other scheme\'s configurable-palette case is then an expected skip.')
    args=p.parse_args()
    suffix='-'+args.color if args.color else ''
    build=Path(args.build).resolve(); out=Path(args.output).resolve() if args.output else build/('vice-'+args.standard+'-'+args.media+suffix)
    out.mkdir(parents=True,exist_ok=True)
    symbols=json.loads((build/'symbols.json').read_text()); manifest=json.loads((build/'manifest.json').read_text())
    prg=build/'kawari-test.prg'
    sha=hashlib.sha256(prg.read_bytes()).hexdigest()
    if sha!=manifest['prg_sha256']: raise ValueError('PRG does not match manifest; rebuild')
    dump=out/'results.bin'
    # A previous run's dump or image must never satisfy this run's checks.
    for stale in [dump,out/'summary.png',*(out.glob('visual-*.png'))]:
        if stale.exists(): stale.unlink()
    commands=[f'break ${symbols["suite_done"]:04x}']
    if args.media=='prg': commands += [f'load "{prg.as_posix()}" 0','g $0810']
    else: commands += ['x']
    commands += [f'bsave "{dump.as_posix()}" 0 $c000 $c7ff',f'screenshot "{(out/"summary.png").as_posix()}" 2','delete 1']
    visuals=len(manifest['visuals'])
    if args.visuals:
        commands += [f'break ${symbols["visual_ready"]:04x}']
        for index in range(1,visuals+1):
            commands += [f'> $02f0 ${index:02x}','x',f'screenshot "{(out/f"visual-{index:02}.png").as_posix()}" 2']
    commands += ['quit']
    monitor=out/'run.mon'; monitor.write_text('\n'.join(commands)+'\n')
    cmd=[str(Path(args.vice).resolve()),'-default','-'+args.standard,'-warp','+sound','-directory',str(Path(args.data).resolve()),'-VICIIfilter','0','-VICIIsaturation','1000','-VICIIcontrast','1000','-VICIIbrightness','1000','-VICIIgamma','2800','-VICIItint','1000','-moncommands',str(monitor),'-initbreak','ready' if args.media=='prg' else 'reset','-limitcycles','250000000']
    if args.color: cmd += ['-VICIIkawaricolor',args.color]
    if args.media=='d64': cmd += ['-autostart',str(build/'kawari-test.d64')]
    # Each color scheme reports only its own configurable-palette capability.
    expected_skips={'rgb':{'luma'},'yuv':{'rgb'}}.get(args.color,set())
    log=out/'vice.log'
    try:
        with log.open('w') as f:
            proc=subprocess.run(cmd,stdout=f,stderr=subprocess.STDOUT,timeout=240)
        result=decode(dump.read_bytes(),manifest)
        result.update(exit_code=proc.returncode,command=cmd,prg_sha256=sha,standard=args.standard,media=args.media,color=args.color or 'default')
        result['captures_complete']=(out/'summary.png').is_file() and (not args.visuals or all((out/f'visual-{i:02}.png').is_file() for i in range(1,visuals+1)))
        unexpected=[c['id'] for c in result['cases'] if c['status']=='SKIP' and c['gate'] not in expected_skips]
        result['expected_skips']=result['skipped']-len(unexpected)
        result['accepted']=proc.returncode==0 and result['complete'] and result['failed']==0 and not unexpected and result['captures_complete']
        # Capture the actual installed checkout and local source modifications.
        tree=Path(args.vice).resolve().parents[1]
        for key,gitargs in [('vice_commit',['rev-parse','HEAD']),('vice_tracked_diff',['diff','--stat']),('vice_remotes',['remote','-v'])]:
            q=subprocess.run(['git','-C',str(tree),*gitargs],capture_output=True,text=True)
            result[key]=q.stdout.strip()
    except (OSError,ValueError,subprocess.TimeoutExpired) as e:
        result={'accepted':False,'error':str(e),'prg_sha256':sha}
    (out/'results.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps({k:v for k,v in result.items() if k not in ('cases','command')},indent=2))
    for c in result.get('cases',[]):
        if c['status']!='PASS': print(f"{c['id']:02X} {c['status']} {c['name']}: expected {c['expected']:02x}, actual {c['actual']:02x}, at ${c['address']:04x}, index ${c['index']:04x}")
    if not result['accepted']:
        print(log.read_text(errors='replace')[-2500:])
        return 1
    return 0


if __name__=='__main__': sys.exit(main())
