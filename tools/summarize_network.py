"""Summarize diagnostics for one exact ROM; never mix older-build evidence."""
import argparse,hashlib,json,math,statistics
from pathlib import Path
HZ=28636360
FIELD=476638
ROOT=Path(__file__).resolve().parents[1]
def distribution(cycles):
    values=sorted(c*1000/HZ for c in cycles)
    if not values:return None
    return dict(samples=len(values),min_ms=values[0],median_ms=statistics.median(values),
                p95_ms=values[math.ceil(len(values)*.95)-1],max_ms=values[-1],mean_ms=statistics.mean(values))
def summarize(path,digest):
    d=json.loads(path.read_text())
    assert d['passed'] and d['rom_sha256']==digest,path
    repairs=[r for player in d['repairs'] for r in player]
    probes=d.get('network_probe',[])
    if not probes:
        paths=[path.parent/f'player-{i+1}/network-probe.json' for i in range(2)]
        if all(p.exists() for p in paths):probes=[json.loads(p.read_text()) for p in paths]
    return dict(evidence=str(path),steps=d['steps'],matched_checkpoints=d['matched_checkpoints'],
        balanced_clocks=d.get('balanced_clocks',False),network_probe=probes,
        repairs=len(repairs),replayed_frames=sum(r['count'] for r in repairs),
        maximum_repair_frames=max((r['count'] for r in repairs),default=0),
        repairs_per_100_grants=100*len(repairs)/sum(d['steps']),
        repair_by_length={str(n):distribution([t['cycles'] for t in d['repair_timings'] if t['count']==n]) for n in range(1,5)},
        restore=distribution(d['restore_cycles']),
        logic={str(r):distribution([t['cycles'] for t in d['timings'] if t['replay']==r]) for r in (False,True)},
        completed_frame_intervals=[dict(timing=distribution(v),over_1_5_video_fields=sum(c>FIELD*1.5 for c in v)) for v in d.get('frame_intervals',[])],
        uart_errors=d['uart_errors'],stack_guard_bytes=d['stack_guard_bytes'])
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('reports',type=Path,nargs='+')
    p.add_argument('--output',type=Path,default=ROOT/'build/network-diagnostics.json')
    p.add_argument('--rom',type=Path,default=ROOT/'default/FRGFEAST.uze')
    args=p.parse_args()
    digest=hashlib.sha256(args.rom.read_bytes()).hexdigest()
    result=dict(rom_sha256=digest,cpu_hz=HZ,video_field_ms=FIELD*1000/HZ,
        rom_instrumentation_bytes=0,rom_instrumentation_cycles=0,
        limitations=['Incoming UDP delays apply independently at each receiver, including direct-peer and relay traffic; TCP is unimpaired.',
                    'Loss is seeded per receiver; packet ordering still depends on host socket scheduling.',
                    'Completed-frame intervals include waits, VSync, rendering and repair; they are not input-to-display latency measurements.',
                    'Breakpoint-based diagnostics and short scripted matches are not a substitute for real-time or physical-console testing.'],
        runs=[summarize(path,digest) for path in args.reports])
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    for run in result['runs']:
        print(json.dumps({k:run[k] for k in ('evidence','repairs','replayed_frames','repair_by_length','completed_frame_intervals','uart_errors')}))
if __name__=='__main__':main()
