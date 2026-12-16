"""Independent, offline verification of the private Demo Disc measurements."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys

import trial
from timing import GROUPS, PROFILES, decode, records, require, samples
from gs_prefix import Prefix

sys.path.insert(0,str(trial.HERE/'trace'))
from validate import validate


def sha(data):
    """<summary>Compute the hash of the bytes used by a memory read receipt.</summary>"""
    return hashlib.sha256(data).hexdigest()


def take(rows, method):
    """<summary>Consume the expected RPC in order and validate the local timestamp bounds.</summary>"""
    row=next(rows,None)
    require(row and row['method']==method and row['startNs']<=row['endNs'],'expected '+method)
    return row


def status(rows, item, disc, frame):
    """<summary>Require a single managed launch and matching frozen PCSX2 clock throughout.</summary>"""
    s=take(rows,'status')['response']
    rt=s['runtime_instance']
    require(rt['content']==disc and rt['emulator_pid']==item['pid'] and rt['start_frozen']
            and rt['launch_id']==item['launch'] and s['frame']==frame and s['state']=='frozen',
            'wrong generation or clock')
    return s


def memory(rows, item, frame, address, data):
    """<summary>Bind EE bytes to the MCP receipt at exactly the intended frozen frame.</summary>"""
    row=take(rows,'read_memory_batch')
    area=dict(memory_type='ee',address=address,length=len(data))
    r=row['response']
    require(row['params']==dict(ranges=[area]) and r['state']=='frozen' and r['consistency']=='frozen_boundary'
            and r['boundary']['runtime_generation']==item['launch']
            and r['boundary']['clocks']==[dict(domain='pcsx2.frame',value=frame)]
            and r['reads']==[dict(**area,index=0,sha256=sha(data))],'EE receipt mismatch')


def journal(path, item, metadata, spec, frames):
    """<summary>Verify a fresh muted no-input run from the first instruction through managed stop.</summary>"""
    rows=iter(decode(line) for line in path.read_bytes().splitlines())
    start=take(rows,'launch')
    disc=start['params']['content_path']
    require(disc.endswith('/ps2/r3/output/game.iso') and start['params']==dict(system='ps2',
            content_path=disc,name='ps2_session',display=True,sound=False,start_frozen=True)
            and start['response']['launch_id']==item['launch'] and start['response']['adapter']=='pcsx2'
            and start['response']['pcsx2_pid']==item['pid'] and start['response']['host_build']==metadata,
            'wrong launch')
    boot=status(rows,item,disc,0)['launch_start']
    require(boot['controlled'] and boot['boundary']=='pre_first_instruction' and boot['entry_boundary_active']
            and boot['generation']==item['launch'] and boot['real_time_clock']['mode']=='fixed','wrong boot')
    require(take(rows,'debug')['params']['operation']=='describe','describe')
    require(take(rows,'debug')['params']['operation']=='execution_speed'
            and status(rows,item,disc,0)['execution_speed']['mode']=='unlimited','speed')
    buttons=take(rows,'debug')
    require(buttons['params']['operation']=='set_input' and buttons['params']['arguments']==dict(buttons=[])
            and buttons['response']['buttons']==[],'unexpected input')
    previous=0
    for frame,obs in zip(frames,item['readings'],strict=True):
        step=take(rows,'step')
        result=step['response']
        require(step['params']==dict(unit='frames',cpu='main',count=frame-previous)
                and result['advanced']==frame-previous and result['status']=='completed'
                and result['state']=='frozen' and obs['frame']==obs['native']==frame,'wrong step')
        status(rows,item,disc,frame)
        pixels=obs['pixels']
        require(len(bytes.fromhex(pixels['rgb']))==32 and pixels['width']==824
                and pixels['height']==568 and len(obs['ee'])==64,'invalid observation')
        memory(rows,item,frame,0,bytes.fromhex(obs['ee']))
        if spec and frame==frames[-1]:
            outcome=obs['probe']
            require(outcome==spec['expected' if item['ram']==256 else 'unexpanded'],'guest RAM mismatch')
            raw=struct.pack('<16I',*(outcome[k] for k in spec['fieldsLE32']))
            memory(rows,item,frame,spec['ramOffset'],raw)
        previous=frame
    stop=take(rows,'stop')
    require(stop['params']['launch_id']==stop['response']['launch_id']==item['launch']
            and stop['response']['stopped'] and next(rows,None) is None,'stop mismatch')


def telemetry(path, cpu, gpu, ram, probe=False):
    """<summary>Require consistent clocks and native RAM evidence specific to the test.</summary>"""
    clocks=samples(records(path,b'HELWORKS_PS2_CLOCKS '),cpu,gpu)
    banks=list(records(path,b'HELWORKS_PS2_RAM '))
    expected=[]
    if ram==256:
        expected.append(dict(event='active',native_mib=32,extra_mib=224,total_mib=256))
        if probe:
            expected.extend([dict(event='write',slice_mask=254),dict(event='read',slice_mask=254)])
    require(banks==expected,'RAM events')
    return dict(ee=clocks[-1]['ee'],gs=clocks[-1]['gs'],ramEvents=banks,
                sampleSha256=sha(json.dumps(clocks,sort_keys=True).encode()))


def audit(root,name,group,metadata,spec,extended=False):
    """<summary>Cross-check process receipts, configuration, timing and completed GS intervals.</summary>"""
    path=root/name
    item=decode((path/'trial.json').read_bytes())
    cpu,gpu=PROFILES[group['profile']]
    disc=spec['imageSha256'] if spec else trial.REPLAY
    if spec:
        require(item['manifest']==trial.PROBE_MANIFEST,'wrong RAM probe manifest')
    require(item['profile']==group['profile'] and item['ram']==group['ram'] and item['cpu']==cpu
            and item['gpu']==gpu and item['host']==trial.HOST and item['disc']==disc
            and item['ranking_eligible'] is False and not item['pilot'],'trial identity')
    frames=trial.PROBE_FRAMES if spec else trial.FRAMES if extended else trial.route(cpu)
    journal(path/'journal.jsonl',item,metadata,spec,frames)
    clocks=telemetry(path/'host.log',cpu,gpu,group['ram'],bool(spec))
    prefix=Prefix(path/'gif.jsonl')
    trace=validate(prefix,partial=True)
    require(trace['fields']==frames[-1],'unexpected VSync count')
    common=trace if trace['fields']==trial.COMMON else validate(Prefix(path/'gif.jsonl',trial.COMMON),partial=True)
    require(common['fields']==trial.COMMON,'wrong comparison boundary')
    result=dict(**group,cpu=cpu,gpu=gpu,clocks=clocks,gs=trace,commonGS=common,readings=item['readings'])
    hashes={k:trial.digest(path/k) for k in ['trial.json','journal.jsonl','host.log','gif.jsonl']}
    return dict(result=result,receipt=dict(launch=item['launch'],hashes=hashes,
                postVSyncBytes=prefix.Trailing,prefixSha256=prefix.Digest))


def review(root,groups,spec=None):
    """<summary>Require two fresh generations per profile and compare their independently checked results.</summary>"""
    host=root.parent/'host'
    sidecar=host/'emucap-pcsx2-build.json'
    require(trial.digest(host/'pcsx2-qt')==trial.HOST and trial.digest(sidecar)==trial.SIDECAR
            and trial.digest(host/'upstream.lock')==trial.LOCK,'package mismatch')
    metadata=decode(sidecar.read_bytes())
    seen=set()
    pairs={}
    for name,group in groups.items():
        suffixes='BC' if name=='MaxCpu32' else 'AB'
        runs=[audit(root,name+suffix,group,metadata,spec) for suffix in suffixes]
        for run in runs:
            generation=run['receipt']['launch']
            require(generation not in seen,'reused launch')
            seen.add(generation)
        first=runs[0]['result']
        for key in first:
            require(first[key]==runs[1]['result'][key],name+' mismatch '+key)
        pairs[name]=dict(**first,receipts=[run['receipt'] for run in runs])
    report=dict(host=trial.HOST,disc=spec['imageSha256'] if spec else trial.REPLAY,
                ranking_eligible=False,pairs=pairs)
    if 'MaxCpu32' in groups:
        extra=audit(root,'MaxCpu32A',groups['MaxCpu32'],metadata,None,extended=True)
        short=pairs['MaxCpu32']
        require(extra['receipt']['launch'] not in seen and extra['result']['commonGS']==short['commonGS']
                and extra['result']['readings'][0]==short['readings'][0],'long trial diverged at F340')
        report['additionalMaxCpu32']=extra
    return report


def sanitized(report):
    """<summary>Remove local launch IDs, raw guest memory and all host paths.</summary>"""
    safe=dict(host=report['host'],disc=report['disc'],ranking_eligible=False,profiles={})
    for name,pair in report['pairs'].items():
        safe['profiles'][name]=dict(cpu=pair['cpu'],gpu=pair['gpu'],ramMiB=pair['ram'],
            launches=len(pair['receipts']),commonGS=pair['commonGS'],eeCost=pair['clocks']['ee'],
            gifCost=pair['clocks']['gs'],sampleWindowEnd=pair['gs']['fields'],
            postVSyncBytes=[r['postVSyncBytes'] for r in pair['receipts']],
            rgbSha256={str(r['frame']):r['pixels']['rgb'] for r in pair['readings']})
        if pair['gs']['fields']>trial.COMMON:
            safe['profiles'][name]['extendedGS']=pair['gs']
        if 'probe' in pair['readings'][-1]:
            outcome=pair['readings'][-1]['probe']
            safe['manifest']=trial.PROBE_MANIFEST
            safe['profiles'][name]['probe']={k:outcome[k] for k in
                ['capacityMiB','status','completed','errors','words','sliceMask','written','submissions']}
    if 'additionalMaxCpu32' in report:
        extra=report['additionalMaxCpu32']['result']
        safe['additionalMaxCpu32']=dict(launches=1,gs=extra['gs'],
            rgbSha256={str(r['frame']):r['pixels']['rgb'] for r in extra['readings']})
    return safe


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('root',type=Path)
    cli.add_argument('--groups',nargs='+',choices=GROUPS)
    cli.add_argument('--save',action='store_true')
    cli.add_argument('--summary',action='store_true')
    cli.add_argument('--probe',action='store_true')
    args=cli.parse_args()
    groups={k:GROUPS[k] for k in args.groups} if args.groups else GROUPS
    spec=None
    if args.probe:
        require(not args.groups,'separate RAM guest test')
        groups={f'Ram{ram}':dict(profile='stock',ram=ram) for ram in [32,256]}
        spec=trial.probe_spec(args.root.parent)
    report=review(args.root,groups,spec)
    if args.summary:
        report=sanitized(report)
    data=json.dumps(report,sort_keys=True,indent=2)+'\n'
    if args.save:
        require(not args.groups and not args.summary,'only the entire matrix may be saved')
        with (args.root/('ram-review.json' if args.probe else 'review.json')).open('xb') as f:
            f.write(data.encode())
        print(sha(data.encode()))
    else:
        print(data,end='')
