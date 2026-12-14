"""双放弃校准外层持有者：只启动本次受限校准器，保存其原 Popen 等待。"""
import argparse
import os
from pathlib import Path
import subprocess as sp
import time

from guest_runtime import digest,need
from p2_plan import BASE,HERE,check_machine,fresh,idle,load,load_checks,save
from discard_sample import holder_image


def command(name,sha,mode='discard'):
    need(mode in ('discard','continuation','finish','transition'),'非双框校准')
    return [str(holder_image()),'-B',str(HERE/'p2_live.py'),'--project-pve','--mode',mode,'--run',name,'--plan-hash',sha]


def outer(name,sha,mode='discard'):
    permit = load(mode,name,sha)
    fresh(permit)
    audit,_,active,_,api = load_checks()
    need(os.environ['PI_MODEL']=='gpt-6.2-sol' and os.environ['PI_REASONING_LEVEL']=='high' and
         os.environ['PI_SESSION_ID']!=permit['owner'],'不是独立操作者')
    parent = api.current_identity()
    start = dict(parent=parent,plan=sha,session=os.environ['PI_SESSION_ID'],argv=command(name,sha,mode),
                 image_sha=digest(holder_image()),
                 input_stamp=idle(active),start_ns=time.perf_counter_ns())
    launch = BASE/(name+'.outer.json')
    save(launch,start)
    with sp.Popen(start['argv'],stdin=sp.DEVNULL,creationflags=sp.CREATE_NO_WINDOW) as holder:
        try:
            ident = api.inspect(holder)
            need(ident['image']==start['argv'][0] and digest(Path(ident['image']))==start['image_sha'],
                 '原持有者映像或摘要改变')
        finally:
            code = holder.wait({'continuation':300,'finish':180,'transition':300}.get(mode,100))
            end = time.perf_counter_ns()
    result = dict(start_hash=digest(launch),holder=ident,holder_wait=code,holder_wait_ns=end)
    save(BASE/(name+'.wait.json'),result)
    print('原持有者等待：',result,flush=True)
    need(code==0,'原持有者未正常完成，不重试')
    verify_outer(audit,name,sha,audit.read(BASE/name/'route.json'))


def verify_outer(audit,name,sha,report):
    path = BASE/(name+'.outer.json')
    start,end = audit.read(path),audit.read(BASE/(name+'.wait.json'))
    ident = end['holder']
    need(end['start_hash']==digest(path) and start['plan']==sha and start['session']==report['session'] and
         start['argv']==command(name,sha,report['mode']) and start['input_stamp']==report['input_stamp'] and
         start['parent']['pid']==report['outer_pid'] and start['parent']['original_handle'] is True and
         ident['pid']==report['job_owner'] and audit.eq(report['holder'],{k:ident[k] for k in ('pid','birth','original_handle')})
         and ident['image']==start['argv'][0] and start['image_sha']==digest(holder_image())
         and ident['original_handle'] is True and audit.integer(ident['handle'])
         and start['parent']['birth']<=ident['birth']<=report['target']['birth'] and
         start['start_ns']<report['target_start_ns']<report['target_wait_ns']<end['holder_wait_ns'] and
         audit.eq(end['holder_wait'],0) and audit.eq(report['target_wait'],0),'两级原等待或创建身份不符')


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-pve',action='store_true')
    parser.add_argument('--run',required=True)
    parser.add_argument('--plan-hash',required=True)
    parser.add_argument('--mode',choices=('discard','continuation','finish','transition'),default='discard')
    args = parser.parse_args()
    check_machine(args.project_pve)
    outer(args.run,args.plan_hash,args.mode)
