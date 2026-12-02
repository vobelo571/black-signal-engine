"""Summarize opt-in BS_FRAME_SCOPE/BS_MAIN_FRAME diagnostics (CPU wall, NOT GPU FPS)."""
import argparse
import collections
import json
from pathlib import Path
import re
import statistics


def summarize(text):
    groups={};main=[];scopes=[];sort=[]
    for line in text.splitlines():
        match=re.search(r'\b(BS_MAIN_FRAME|BS_FRAME_SCOPE|BS_SPAWN_SORT)\s+(.*)',line)
        if not match:continue
        fields=dict(re.findall(r'(\w+)=([^\s]+)',match[2]));fields['record']=match[1]
        if match[1]=='BS_MAIN_FRAME':main.append(fields)
        elif match[1]=='BS_FRAME_SCOPE':scopes.append(fields)
        else:sort.append(fields)
    if not main:raise ValueError('No BS_MAIN_FRAME records; enable -bs_frame_profile and verify actual log')
    cycles=[];mapping={};current=None;previous=0
    for row in main:
        remaining=int(row['precache']);frame=int(row['frame'])
        if remaining and (not previous or remaining>previous):
            current={'cycle':len(cycles)+1,'frames':0,'cpu_wall_us':collections.Counter(),'scope_inclusive_us':collections.Counter(),'scope_calls':collections.Counter(),'spawn_sorts':[]};cycles.append(current)
        if remaining:
            mapping[frame]=current
            current['frames']+=1
            for key in ('move_us','setup_us','draw_end_us','join_us','total_us'):current['cpu_wall_us'][key]+=int(row[key])
        previous=remaining
    for row in scopes:
        cycle=mapping.get(int(row['frame']))
        if cycle is not None and int(row['precache']):
            cycle['scope_inclusive_us'][row['name']]+=int(row['duration_us']);cycle['scope_calls'][row['name']]+=1
    for row in sort:
        cycle=mapping.get(int(row['frame']))
        if cycle is not None:cycle['spawn_sorts'].append({k:int(v) for k,v in row.items() if k not in ('record',)})
    for cycle in cycles:
        cycle['scope_inclusive_us']=dict(cycle['scope_inclusive_us'].most_common())
    intervals=[int(r['interval_us']) for r in main if r['active']=='1' and r['precache']=='0' and int(r['interval_us'])>0]
    ordered=sorted(intervals)
    cadence={'samples':len(intervals),'median_us':statistics.median(intervals) if intervals else None,'p95_us':ordered[max(0,(95*len(ordered)+99)//100-1)] if ordered else None,'max_us':max(intervals) if intervals else None}
    return {'precache_cycles':cycles,'active_main_cadence':cadence,'main_records':len(main),'scope_records':len(scopes),
            'limitations':['Inclusive scopes overlap: never sum nested or worker scopes into wall time.',
                          'Active detail sampled each60th frame; precache detail every measured frame.',
                          'Main cadence is CPU FrameMove-start to next FrameMove-start, not GPU Present FPS.',
                          'Diagnostic per-frame logging adds overhead; measure final A/B with profiling disabled.']}


def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('log',type=Path);parser.add_argument('--output',type=Path);args=parser.parse_args()
    if args.output and args.log.resolve()==args.output.resolve():parser.error('Output must differ from input log')
    try:result=summarize(args.log.read_text(encoding='utf-8-sig',errors='replace'))
    except ValueError as error:parser.error(str(error))
    content=json.dumps(result,indent=2)+'\n'
    if args.output:args.output.write_text(content,encoding='utf-8')
    else:print(content,end='')

if __name__=='__main__':main()
