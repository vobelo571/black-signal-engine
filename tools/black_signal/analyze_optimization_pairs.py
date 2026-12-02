"""Strict same-binary paired analysis; no game launch or private paths in output."""
import argparse
import hashlib
import json
import math
import re
import statistics as stats
from pathlib import Path


def require(condition, message):
    if not condition:
        raise ValueError(message)


def load_json(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def fields(line):
    return dict(re.findall(r'(\w+)=([^\s]+)', line))


def summarize(values):
    ordered = sorted(values)
    require(bool(ordered), 'empty native frame window')
    percentile = lambda q: ordered[max(0, math.ceil(len(ordered)*q)-1)] / 1000
    return dict(samples=len(ordered), mean_ms=stats.mean(ordered)/1000,
                median_ms=stats.median(ordered)/1000, p95_ms=percentile(.95),
                p99_ms=percentile(.99), max_ms=max(ordered)/1000,
                rendered_engine_cadence_hz=1e6/stats.mean(ordered))


def native_windows(text):
    windows, gpu, current = [], [], None
    for line in text.splitlines():
        if 'BS_QA event=frame_window_begin ' in line:
            require(current is None, 'nested frame windows')
            data = fields(line)
            current = dict(step=int(data['step']), level=data['level'], values=[],
                           first=True, frame_ids=[], seen=0)
        elif 'BS_QA event=frames ' in line:
            require(current is not None, 'frame end without begin')
            data = fields(line)
            require(int(data['step']) == current['step'], 'frame window step mismatch')
            ids = current['frame_ids']
            require(len(ids) == len(set(ids)), 'duplicate native frame IDs')
            require(all(b > a for a, b in zip(ids, ids[1:])), 'nonmonotonic native frames')
            require(len(ids) > 30, 'insufficient rendered native frame samples')
            result = summarize(current['values'])
            result.update(step=current['step'], level=current['level'],
                          native_rows_in_window=current['seen'],
                          qualifying_rows=len(ids), first_qualifying_interval_excluded=True,
                          nonconsecutive_qualifying_frames=sum(b != a+1 for a,b in zip(ids,ids[1:])))
            windows.append(result)
            current = None
        elif 'BS_MAIN_FRAME ' in line and current is not None:
            current['seen'] += 1
            data = fields(line)
            if all(data.get(k) == v for k,v in [('rendered','1'),('active','1'),('precache','0')]):
                current['frame_ids'].append(int(data['frame']))
                if current['first']:
                    current['first'] = False
                else:
                    interval = int(data['interval_us'])
                    require(interval > 0, 'nonpositive active frame interval')
                    current['values'].append(interval)
        # GPU log batches may arrive outside QA markers; do not pretend they
        # cover precisely the same frame window or attach them to a route step.
        if '[gpu_timeline]' in line:
            match = re.search(r'\[gpu_timeline\]\s+(.+?) median ([\d.]+) p95 ([\d.]+) max ([\d.]+) self ([\d.]+) cpu ([\d.]+) ms, ([\d.]+) calls per frame, in (\d+) frames?', line)
            if match and re.search(r'(?:^|[^A-Za-z])AO(?:$|[^A-Za-z])|ambient.occlusion|SSAO', match[1], re.I):
                gpu.append(dict(scope=re.sub(r'[^A-Za-z0-9_ -]','',match[1]), median_ms=float(match[2]), p95_ms=float(match[3]),
                                max_ms=float(match[4]), frames=int(match[8])))
    require(current is None, 'unterminated native frame window')
    require([w['step'] for w in windows] == [0,1,2], 'missing/duplicate route frame windows')
    require([w['level'] for w in windows] == ['l05_bar','l02_garbage','l05_bar'], 'unexpected route levels')
    return windows, gpu


def read_run(folder):
    report = load_json(folder/'report.json')
    require(report.get('status') == 'PASS' and report.get('engine_exit_code') == 0
            and report.get('exit_code_observed'), 'run not successful with observed normal exit')
    require(report.get('mode') == 'route', 'not a route run')
    plan = dict(line.split('=',1) for line in (folder/'bs_qa_plan.txt').read_text(encoding='utf-8-sig').splitlines() if '=' in line)
    overlay = load_json(folder/'bs_qa_overlay.json')
    if isinstance(overlay,dict): overlay=[overlay]
    overlay = sorted((item['path'].replace('\\','/').lower(),item['sha256'].lower()) for item in overlay)
    require(bool(overlay), 'missing QA overlay evidence')
    require(not any('modxml_000_black_signal_xml_cache' in p for p,_ in overlay), 'Lua QA cache adapter contaminates native comparison')
    logs = list((folder/'logs').glob('xray*.log'))
    require(len(logs) == 1, 'expected exactly one native log')
    text = logs[0].read_text(encoding='utf-8',errors='replace')
    require(plan.get('run')==folder.name and report.get('run')==folder.name, 'run identity differs')
    require(f"BS_QA event=armed mode=route run={folder.name}" in text, 'missing current run arm marker')
    windows,gpu = native_windows(text)
    flags = set(re.findall(r'(?<!\S)-[\w]+', report.get('launch_flags','')))
    optimized = report['variant'] == 'candidate'
    require(('-bs_xml_cache' in flags) == optimized and ('-bs_ao_compute' in flags) == optimized,
            'optimization flags do not match variant')
    require('-bs_frame_profile' in flags, 'missing native frame profile flag')
    require('-bs_ao_compare' not in flags, 'AO image readback contaminates performance run')
    require('-bs_script_cache' not in flags, 'unexpected script bytecode cache')
    xml_enabled = 'xml-cache enabled source=sha256-known' in text
    ao_enabled = 'BS_AO event=enabled ' in text
    require(xml_enabled == optimized and ao_enabled == optimized, 'optimization enabled evidence missing or unexpected')
    require('xml-cache skipped' not in text, 'XML optimization fell back')
    require(not re.search(r'BS_AO[^\r\n]*(?:fallback|noop|failed|disabled)',text,re.I), 'AO fallback/NOOP evidence')
    ready = {int(row['step']):row['request_to_ready_ms'] for row in report['ready']}
    require(set(ready)=={0,1,2} and all(ready[k]>0 for k in (1,2)), 'missing request-to-ready evidence')
    manifest = load_json(folder/'manifest.json')
    seed = [item['sha256'].lower() for item in manifest['immutable_inputs']
            if item['path'].replace('\\','/').lower().endswith('/seed/user.ltx')]
    require(len(seed)==1, 'missing immutable settings seed hash')
    selected_settings=report.get('settings_file_values',{})
    require(set(selected_settings)=={'renderer','r4_hdr10_on','vid_mode','rs_screenmode','g_always_active'}, 'incomplete recorded settings')
    require(selected_settings['g_always_active']=='on', 'inactive measurement setting')
    # Verify collected native log/plan/overlay bytes when listed by collector.
    recorded = {item['path'].replace('\\','/'):item['sha256'].lower() for item in report.get('files',[])}
    for evidence in [logs[0],folder/'bs_qa_plan.txt',folder/'bs_qa_overlay.json']:
        relative = evidence.relative_to(folder).as_posix()
        require(relative in recorded and digest(evidence)==recorded[relative], 'archived evidence digest missing/mismatch')
    provenance = dict(exe=report['exe_sha256'].lower(), seed=seed[0],
                      qa=report['qa_script_sha256'].lower(), overlay=overlay,
                      settings=selected_settings,
                      base_flags=sorted(flags-{'-bs_xml_cache','-bs_ao_compute'}),
                      route=plan.get('route'), policy=plan.get('route_policy'),
                      dwell=plan.get('dwell_ms'), callback=plan.get('qa_callback_sha256'))
    safe = dict(run=folder.name, variant=report['variant'], windows=windows,
                request_to_ready_ms={str(k):ready[k] for k in (1,2)},
                gpu_ao_batches_not_window_aligned=gpu, native_log_sha256=digest(logs[0]),
                xml_cache_enabled=xml_enabled, ao_compute_enabled=ao_enabled)
    return safe,provenance


def analyze(root, since, until, pairs):
    folders=[]
    for folder in (root/'runs').iterdir():
        match=re.fullmatch(r'(baseline|candidate)-(\d{8}-\d{6})-\d+',folder.name)
        if match and match[2]>=since and (not until or match[2]<=until): folders.append(folder)
    folders.sort(key=lambda p:p.name.split('-',1)[1])
    require(len(folders)==pairs*2, 'expected exactly requested completed runs in time range')
    runs,provenances=zip(*(read_run(folder) for folder in folders))
    require(all(p==provenances[0] for p in provenances), 'binary/settings/seed/QA-overlay/flags/route provenance differs')
    comparisons=[]
    for index in range(pairs):
        chunk=runs[index*2:index*2+2]
        require({r['variant'] for r in chunk}=={'baseline','candidate'}, 'adjacent runs do not form one control/optimized pair')
        control=next(r for r in chunk if r['variant']=='baseline')
        optimized=next(r for r in chunk if r['variant']=='candidate')
        comparisons.append(dict(pair=index+1, order=[r['variant'] for r in chunk], steps=[
            dict(step=step,
                 mean_frame_delta_ms=optimized['windows'][step]['mean_ms']-control['windows'][step]['mean_ms'],
                 median_frame_delta_ms=optimized['windows'][step]['median_ms']-control['windows'][step]['median_ms'],
                 request_to_ready_delta_ms=(optimized['request_to_ready_ms'][str(step)]-control['request_to_ready_ms'][str(step)]) if step else None)
            for step in (0,1,2)]))
    aggregate=[]
    for step in (0,1,2):
        item={'step':step}
        for variant in ('baseline','candidate'):
            selected=[r for r in runs if r['variant']==variant]
            item[variant]=dict(median_run_mean_frame_ms=stats.median(r['windows'][step]['mean_ms'] for r in selected),
                               median_rendered_engine_cadence_hz=stats.median(r['windows'][step]['rendered_engine_cadence_hz'] for r in selected),
                               median_run_median_frame_ms=stats.median(r['windows'][step]['median_ms'] for r in selected),
                               median_run_p99_frame_ms=stats.median(r['windows'][step]['p99_ms'] for r in selected),
                               median_request_to_ready_ms=stats.median(r['request_to_ready_ms'][str(step)] for r in selected) if step else None)
        control,optimized=item['baseline'],item['candidate']
        item['group_median_cadence_gain_percent']=(optimized['median_rendered_engine_cadence_hz']/control['median_rendered_engine_cadence_hz']-1)*100
        item['group_median_frame_interval_reduction_percent']=(1-optimized['median_run_mean_frame_ms']/control['median_run_mean_frame_ms'])*100
        if step:
            item['group_median_request_ready_reduction_percent']=(1-optimized['median_request_to_ready_ms']/control['median_request_to_ready_ms'])*100
        for metric in ('mean_frame_delta_ms','median_frame_delta_ms','request_to_ready_delta_ms'):
            values=[p['steps'][step][metric] for p in comparisons]
            if values[0] is not None: item['paired_'+metric]={'median':stats.median(values),'min':min(values),'max':max(values)}
        aggregate.append(item)
    p=provenances[0]
    return dict(schema='black-signal-native-ab-v1',status='PASS',pairs=pairs,valid_pairs=pairs,
                native_optimizations_validated=True,candidate_exe_sha256=p['exe'],
                control_flags=p['base_flags'], treatment_flags=sorted(p['base_flags']+['-bs_xml_cache','-bs_ao_compute']),
                native_evidence=dict(xml_enabled_all_treatment=True,ao_enabled_all_treatment=True,
                                     neither_requested_in_control=True,no_fallbacks=True,
                                     same_binary_settings_seed_qa_overlay=True),
                metric='rendered_engine_cadence_NOT_display_FPS',
                exe_sha256=p['exe'],immutable_settings_seed_sha256=p['seed'],qa_script_sha256=p['qa'],
                qa_overlay_digest=hashlib.sha256(json.dumps(p['overlay']).encode()).hexdigest(),
                recorded_settings=p['settings'],runs=runs,paired=comparisons,aggregate=aggregate,
                limitations=['Native frame rows emitted every profiled main iteration, not every 60 frames.',
                             'Intervals filtered rendered=1, active=1, precache=0 within explicit QA windows; first qualifying interval excluded.',
                             'Engine cadence is not GPU Present/display FPS; instrumentation overhead is present in both variants.',
                             'Settings seed hash plus recorded runner SeedSettings invocation establishes intended settings; no complete runtime graphics-state capture.',
                             'Only five post-run config values were captured for earliest runs; no invented full launch-time settings hash.',
                             'GPU AO summaries, when present, are log batches and not asserted to align with QA windows.',
                             'AO and XML optimizations change together; this comparison does not separate their effects.'])


def markdown(data):
    lines=['# Same-binary optimization comparison','',f"Validated pairs: {data['pairs']}. Metric: rendered engine cadence, not display FPS.",'',
           '| Step | Control mean interval median, ms | Optimized, ms | Paired median difference, ms | Control ready, ms | Optimized ready, ms |',
           '|---|---:|---:|---:|---:|---:|']
    for item in data['aggregate']:
        a,b=item['baseline'],item['candidate']
        lines.append(f"| {item['step']} | {a['median_run_mean_frame_ms']:.3f} | {b['median_run_mean_frame_ms']:.3f} | {item['paired_mean_frame_delta_ms']['median']:+.3f} | {a['median_request_to_ready_ms'] or 'N/A'} | {b['median_request_to_ready_ms'] or 'N/A'} |")
    lines.extend(['','Group medians below are separate from medians of within-pair differences.','',
                  '| Step | Control cadence, Hz | Optimized, Hz | Cadence gain | Transition reduction from group medians |',
                  '|---|---:|---:|---:|---:|'])
    for item in data['aggregate']:
        transition=f"{item['group_median_request_ready_reduction_percent']:.2f}%" if item['step'] else 'N/A'
        lines.append(f"| {item['step']} | {item['baseline']['median_rendered_engine_cadence_hz']:.2f} | {item['candidate']['median_rendered_engine_cadence_hz']:.2f} | {item['group_median_cadence_gain_percent']:.2f}% | {transition} |")
    lines.extend(['','Negative differences mean shorter intervals/durations.','']+['- '+v for v in data['limitations']])
    return '\n'.join(lines)+'\n'


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',type=Path,required=True,help='Evidence directory containing runs/; no fixed machine paths')
    parser.add_argument('--since',required=True,help='Inclusive run timestamp YYYYMMDD-HHMMSS')
    parser.add_argument('--until')
    parser.add_argument('--pairs',type=int,default=3)
    parser.add_argument('--output',type=Path,required=True,help='Output basename; creates .json and .md only after validation')
    args=parser.parse_args()
    try:
        result=analyze(args.root,args.since,args.until,args.pairs)
    except (ValueError,KeyError,OSError,json.JSONDecodeError) as error:
        # Never echo exception file paths/save names into public diagnostics.
        print(json.dumps({'status':'FAILED','reason':str(error) if isinstance(error,ValueError) and not isinstance(error,json.JSONDecodeError) else 'missing or malformed evidence'}))
        raise SystemExit(1)
    args.output.with_suffix('.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
    args.output.with_suffix('.md').write_text(markdown(result),encoding='utf-8')
    print('VALIDATED: sanitized JSON and Markdown written')
