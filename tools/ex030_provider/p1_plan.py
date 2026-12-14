"""P1 父级预检与单槽授权。不会启动校准器、提供方或运行时。"""
import argparse
import json
import os
import re
import time
from uuid import uuid4

from guest_runtime import digest, need
from pve_build import ROOT, check_machine
from pve_witness import SHELL, check_events
from pve_preflight import WAVE
from read_build import GUARD, HERE, NODE_REL, P1
from read_main import PIN, load_checks
from read_route import verify_build

GUARD_BUILD = '275ad0ef85a62ca7e516623e8c208da4d2b02507c25390732cc28de73b61dd86'
GUARD_HELLO = 'ex030-8b6f25f369da484f93fbafad6f9321d4'
BUILD = 'a469c13f5307419810830c3fabff54c5520382a16ae0ca2bcd26b332fbeb5824'
HELLO = 'ex030-f713adc86b9f40ee9e7b7d3a54ba496d'
BASE = WAVE/'ex030-orca/pve/p1'
STAGES = ('main','menu','x','values')


def save(path,value):
    data = value if isinstance(value,bytes) else json.dumps(value,ensure_ascii=False,allow_nan=False,indent=2).encode()
    with path.open('xb') as out:
        out.write(data)


def lifecycle(root,ids,frames,*,legacy=False):
    trace = root/'trace'
    start,end = [json.loads((trace/f'provider-{key}.json').read_bytes()) for key in ('start','exit')]
    need(start['providerPid']==ids['provider']['pid'] and start['sidecarPid']==ids['sidecar']['pid']
         and 0<start['started']<=start['created']<end['closed'] and end==dict(start,code=0,signal=None,
         closed=end['closed'],frames=frames) and not (trace/'provider.stderr').read_bytes(),
         '提供方原创建者、等待、帧数或错误流不符')
    if not legacy:
        exited = json.loads((trace/'provider-terminated.json').read_bytes())
        need(type(exited['exited']) is int and start['created']<exited['exited']<=end['closed']
             and type(exited['code']) is type(end['code']) is int
             and exited==dict(start,code=0,signal=None,exited=exited['exited']),
             '提供方原创建者退出与流关闭不符')
        end['exited'] = exited['exited']
    return end


def preflight(*,legacy=False):
    build,source,name = (GUARD_BUILD,GUARD,GUARD_HELLO) if legacy else (BUILD,P1,HELLO)
    old,data = verify_build(PIN),verify_build(build,source)
    need(all(old[k]==data[k] for k in ('script','node','batch','clock')) and old['slot'].keys()==data['slot'].keys()
         and {k for k in data['slot'] if old['slot'][k]!=data['slot'][k]}=={'.version','computer-sidecar.js'},
         '非第七批同提供方的见证构建')
    hello = ROOT/name
    report = json.loads((hello/'read.json').read_bytes())
    need(report['build']==build and report['scope']=='read-build-handshake-only' and report['passed'] is True
         and report['remaining']==0 and report['fresh_profile'] and report['pipe_owner'] and report['command_chain'],
         '无独立无窗资格记录')
    if not legacy:
        need(report['job_active']==1 and report['job_terminated']==0 and report['server_exit']==0
             and all(report[key+'_wait']==0 for key in ('cli','runtime','provider','sidecar')),
             '无窗握手未自然退出')
        pids = {report['launcher']['pid'],*(item['pid'] for item in report['identities'].values())}
        check_events(report['job_events'],report['job_children'],pids,report['job_owner'])
    lifecycle(hello,report['identities'],1,legacy=legacy)
    need(digest(WAVE/'ex030-latency/segments.py')=='e0e9a2bd7da59d27156dec6f446be1e9ec1ba9bbbaf3f8cea6c710df0ee8ffec',
         '跨进程计时来源变化')
    return data


def plan(run,owner,at):
    need(re.fullmatch('ex030-[0-9a-f]{32}',run) and owner and type(at) is int and at>0,'现场编号或负责人无效')
    need(BASE.resolve()==BASE and BASE.is_dir() and not (ROOT/run).exists() and not (BASE/run).exists(),
         '槽已存在或证据根重定向')
    sources = {p.name:digest(p) for p in HERE.glob('*.py')}
    manifest = json.loads((P1/'manifest.json').read_bytes())
    artifacts = {k:dict(path=str(p),sha256=sha) for k,p,sha in (
        ('cli',ROOT/run/'bin/orca.exe',manifest['slot']['bin/orca.exe']),('runtime',ROOT/run/NODE_REL,manifest['node']),
        ('provider_script',ROOT/run/'bin/runtime.ps1',manifest['script']),('provider_host',SHELL,
         json.loads((ROOT/HELLO/'read.json').read_bytes())['identities']['provider']['image']))}
    return dict(run=run,owner=owner,issued=at,build=BUILD,artifacts=artifacts,source=sources,stages=list(STAGES),session=2,
                evidence_dir=str(BASE/run),isolated_root=str(ROOT/run),permission='observe-only',
                cli=str(ROOT/run/'bin/orca.exe'),node=str(ROOT/run/NODE_REL),provider=str(ROOT/run/'bin/runtime.ps1'))


def reserve():
    # 仅由父级在确认本机可用后独立运行。动态端点待实际启动并核对持有者后再绑定。
    preflight()
    load_checks()[2](2)
    need(not (BASE/(BUILD+'.once')).exists(),'本构建已消费，不能重新核准')
    permit = plan('ex030-'+uuid4().hex,os.environ['PI_SESSION_ID'],time.perf_counter_ns())
    path = BASE/(permit['run']+'.plan.json')
    save(path,permit)
    print(permit['run'],digest(path))


def load_plan(run,sha):
    need(re.fullmatch('ex030-[0-9a-f]{32}',run),'非本批槽名')
    path = BASE/(run+'.plan.json')
    need(not (BASE/(run+'.refused.json')).exists(),'本计划已拒绝，不能重新消费')
    raw = path.read_bytes()
    from hashlib import sha256
    need(digest(path)==sha==sha256(raw).hexdigest(),'槽外授权摘要不符')
    permit = json.loads(raw)
    need(permit==plan(run,permit['owner'],permit['issued']) and permit['owner']!=os.environ['PI_SESSION_ID']
         and 0<time.perf_counter_ns()-permit['issued']<300_000_000_000,'计划漂移、自批或预备已超时')
    return permit


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true')
    parser.add_argument('--reserve',action='store_true')
    args = parser.parse_args()
    check_machine(args.project_pve)
    if args.reserve:
        reserve()
    else:
        print('只读预检制品数：',len(preflight()['slot']),'，未签发现场计划')
