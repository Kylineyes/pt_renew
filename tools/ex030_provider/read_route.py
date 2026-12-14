"""只读版的独立槽及握手见证。默认入口仅验证无窗口握手，不签发采样许可。"""
import argparse
from contextlib import ExitStack
import ctypes as ct
import json
import shutil
from time import perf_counter_ns
from uuid import uuid4

from guest_probe import bind_job, configure, count_processes
from guest_runtime import digest, inventory, need, simple_env
from pve_build import ROOT, check_machine
from pve_preflight import check_read_inputs
from pve_probe import CRITICAL, Observer, JobEvents, check_ports, job_pids, lock_file, query, verify_stage
from pve_witness import inspect
from read_build import GUARD, NODE_REL, P1, P2, READ, inputs, provider_bytes, target_hashes


def tick():
    n = ct.c_int64()
    need(ct.windll.kernel32.QueryPerformanceCounter(ct.byref(n)),'无法读取性能计数器')
    return n.value


def verify_build(approved,source=READ):
    check_read_inputs()
    need(source in (READ,GUARD,P1,P2),'未知校准构建目录')
    manifest = source/'manifest.json'
    need(digest(manifest)==approved,'未核准的校准构建')
    data = json.loads(manifest.read_bytes())
    for key,name in [('script','runtime.ps1'),('clock','read-clock.node'),('inputs','inputs.json'),('node',NODE_REL)]:
        need(digest(source/name)==data[key], '独立制品漂移：'+key)
    need((source/'runtime.ps1').read_bytes()==provider_bytes(source),'提供方与构建源不符')
    need(data['slot']==inventory(source/'orcad') and target_hashes(source).items()<=data.items(),'校准制品不符')
    expected = inputs(data['clock'],data['script'],p1=source!=READ,legacy=source==GUARD,selection=source==P2)
    need(json.loads((source/'inputs.json').read_bytes())==expected,'打包覆盖与来源不符')
    return data


def stage(root,data,stack,source=READ):
    need(root.parent==ROOT and root.resolve()==root and not root.exists(),'槽目录非全新或重定向')
    root.mkdir(mode=0o700)
    (root/'trace').mkdir()
    binary = root/'bin'
    binary.mkdir()
    slot = root/'orcad'
    node = root/NODE_REL
    node.parent.mkdir(parents=True)
    launcher = binary/'orca.exe'
    shutil.copytree(source/'orcad',slot)
    for src,dst,sha in [(source/NODE_REL,node,data['node']), (slot/'bin/orca.exe',launcher,data['slot']['bin/orca.exe']),
                        (source/'runtime.ps1',binary/'runtime.ps1',data['script']),
                        (source/'read-clock.node',binary/'read-clock.node',data['clock'])]:
        shutil.copyfile(src,dst)
        lock_file(stack,dst,sha)
    configure(root,node,slot/'out/cli/index.js')
    cfg = binary/'orca-launcher.cfg'
    lock_file(stack,cfg,digest(cfg))
    for name in CRITICAL:
        lock_file(stack,slot/name,data['slot'][name])
    need(inventory(slot)==data['slot'],'本槽运行时与核准清单不一致')
    return slot,node,launcher


def trace(root,n,record,cli,method,low,high):
    folder = root/'trace'
    def read(name):
        return json.loads((folder/f'{name}-{n}.json').read_bytes())
    request = (folder/f'request-{n}.raw').read_bytes()
    response = (folder/f'response-{n}.raw').read_bytes()
    rpc,sent,received = map(read,('rpc','sent','received'))
    need(rpc['runtimePid']==record['server'] and rpc['cliId']==cli['id'] and rpc['method']==method,
         'CLI 和运行时请求不一致')
    for item in (sent,received):
        for name in ('provider','sidecar'):
            need(item[name+'Pid']==record['identities'][name]['pid'],'提供方或侧车变化')
    stamps = dict(runtime_received=rpc['runtime_received'],provider_sent=sent['provider_sent'],
                  provider_received=received['provider_received'])
    ticks = [low,*stamps.values(),high]
    need(all(type(v) is int and v>0 for v in ticks) and ticks==sorted(ticks),'跨进程 QPC 时序错误')
    req,resp = json.loads(request),json.loads(response)
    need(type(req.get('requestId')) is int and type(resp.get('requestId')) is int and
         req['requestId']==resp['requestId'] and resp['ok'] is True,'原始提供方响应未关联')
    return stamps,request,response


def handshake(root,record,ready,stdout,begin):
    cli = json.loads(stdout)
    need(cli['_meta']['runtimeId']==ready['runtimeId'],'能力回执代次错误')
    stamps,request,response = trace(root,1,record,cli,'computer.capabilities',begin,tick())
    need(json.loads(request)['tool']=='handshake' and 'capabilities' in json.loads(response),'首帧非握手')
    need((root/'trace/provider-ready.raw').read_bytes() in (b'{"ready":true}\n',b'{"ready":true}\r\n'),
         '提供方原始就绪帧错误')
    record['handshake_qpc'] = stamps


def qualify(approved,source=READ):
    data = verify_build(approved,source)
    handshake_only(approved,source,data)


def handshake_only(approved,source,data):
    job = bind_job()
    root = ROOT/('ex030-'+uuid4().hex)
    record = dict(scope='read-build-handshake-only',build=approved,passed=False,p1_allowed=False,dispatch_allowed=False)
    observer = Observer(job)
    with ExitStack() as stack:
        slot,node,launcher = stage(root,data,stack,source)
        print('只读资格槽：',root,flush=True)
        env = dict(simple_env(root),EX030_ROOT=str(root),EX030_READ='1',EX030_PROBE_ONLY='1')
        verify_stage(env,root)
        start = perf_counter_ns()
        observer.events = JobEvents(stack,job)
        try:
            observer.worker.start()
            try:
                inspect(root,env)
                need(count_processes(job)==1 and not observer.failure,'启动前作业检查失败')
                check_ports(job_pids(job))
                begin = tick()
                def inspect_ready(server,children,ready,cli_env,stdout):
                    handshake(root,record,ready,stdout,begin)
                query(root,job,env,launcher,record,node=node,slot=slot,on_ready=inspect_ready)
            finally:
                observer.finish()
            observer.events.finish(record)
            need(inventory(slot)==data['slot'] and record['server'] in observer.seen,'退出时制品或见证不符')
            record['passed'] = True
        finally:
            record.update(samples=observer.samples,remaining=count_processes(job)-1,elapsed_ns=perf_counter_ns()-start)
            with (root/'read.json').open('x',encoding='utf-8') as f:
                json.dump(record,f,indent=2)
            print({k:v for k,v in record.items() if k not in ('identities','job_events')})


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true')
    parser.add_argument('--build-hash',required=True)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--p1',action='store_true')
    mode.add_argument('--p2',action='store_true',help='仅核选线版无窗握手，不读窗或投递')
    args = parser.parse_args()
    check_machine(args.project_pve)
    qualify(args.build_hash,P2 if args.p2 else P1 if args.p1 else READ)
