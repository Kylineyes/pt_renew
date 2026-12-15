"""仅核对已链接关闭入口的校准批，联合预热九个绑定读取器。绝不创建目标或发出窗口请求。"""
from contextlib import ExitStack
import os
import re
import sys
from pathlib import Path
from time import perf_counter_ns

sys.path.insert(0,str(Path(__file__).resolve().parent))
import cli_tab_visible as build
from cli_tab_joint import Child, JobEvents, bind_job, dump, event_counts, lock_file
from cli_tab_sampler import STAGES
from h2_candidate import parse, read, require, sha


PIN = '1b41047c6da616612dcf12ca51dc24fe379e04bc69e8203dfb47810974b981ce'
SOURCE = Path(__file__).resolve().with_name('audit_cli_tab_visible.py')


def prepare(stack,job,folder,env,image,journal):
    readers = {}
    for stage in STAGES:
        child = readers[stage] = Child(stack,job,folder,stage,image,[stage,'batch'],env,journal)
        expected = f'{stage}-batch:{child.proc.pid}:query=false'.encode('ascii')
        require(child.receive(perf_counter_ns()+4_000_000_000)==expected, '非本批读取器就绪行')
        child.log['ready'] = perf_counter_ns()
    require(all(c.proc.poll() is None for c in readers.values()), '联合就绪前已有读端退出')
    return readers


def review(folder):
    record = parse(read(folder/'preload.json'))
    require(record['query'] is False and record['port']==sha(read(SOURCE)) and record['reader']==PIN
            and record['job_active']==1 and record['job_terminated']==0, '非本次无窗预热')
    children = record['children']
    events = event_counts(record['job_events'],record['job_children'],record['job_owner'])
    require(tuple(children)==STAGES and len(events)==len(STAGES)
            and all(events.get(c['pid'])==1 for c in children.values()), '作业事件或阶段缺失')
    for stage,child in children.items():
        require(child['args']==[stage,'batch'] and child['image']==PIN and child['wait']==24
                and child['handle']==child['wait_handle'] and child['object']==child['wait_object']
                and child['created']<=child['ready']<=record['all_ready']<child['ended'] and child['eof'] is True
                and not child['forced'] and not child['extra'] and 'close_error' not in child, '读取器原等待异常')
        require(not read(folder/(stage+'.err')) and read(folder/(stage+'.out'))==
                f"{stage}-batch:{child['pid']}:query=false\n".encode('ascii'), '存在额外回执或错误流')
    return record


def qualify(name):
    require(re.fullmatch(r'preload-[1-9][0-9]{0,3}',name), '仅接受无窗预热新槽')
    manifest = build.verify('v1')
    require(manifest['reader']==PIN and manifest['dispatch_allowed'] is False, '读取器绑定错误')
    folder = build.BASE/name
    require(folder.resolve()==folder and not folder.exists(), '拒绝覆盖已有证据')
    folder.mkdir()
    image = build.BUILD/'v1/keys-read.exe'
    env = dict(os.environ, TEMP=str(folder), TMP=str(folder))
    record = dict(query=False,reader=PIN,port=sha(read(SOURCE)),children={})
    job = bind_job()
    with ExitStack() as stack:
        events = JobEvents(stack,job)
        lock_file(stack,image,PIN)
        lock_file(stack,image.with_name('tab-windows.exe'),manifest['target'])
        try:
            with ExitStack() as group:
                prepare(group,job,folder,env,image,record['children'])
                record['all_ready'] = perf_counter_ns()
                # 关闭原写端。此处不开目标，不调用 send，不向读取器提供任何进程或窗口。
        finally:
            events.collect(record)
            dump(folder/'preload.json',record)
    print('联合预热通过，未查询桌面，进程数：',review(folder)['job_children'])


if __name__=='__main__':
    require(len(sys.argv)==2,'只接受一个新槽名称')
    qualify(sys.argv[1])
