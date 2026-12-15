"""三层原等待共用同一试验截止；之后只见证自然退出，不延长原预算，不消费现场。"""
import argparse
from contextlib import ExitStack
from pathlib import Path
import subprocess as sp
import sys

SELF=Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
import test_h2_faults as f
from h2_candidate import read, require, sha
from h2_ownership import claim, create, load, positive, receive_parent, remaining, same
from h2_entry_check import API, PYTHON, compact
from p2_continuation import regular


def command(name,role):
    if role in ('holder','target'):
        return f.command(name,role)
    require(role=='outer','非联合试验角色')
    return [str(PYTHON),'-X','utf8','-I','-S','-B',str(SELF),'--project-pve','--outer',name]


def joint(request):
    return dict(name=request['name'],start=request['start'],scope='joint-wait-only',dispatch_allowed=False,
                inner=sha(compact(request)),script=sha(read(regular(SELF)).replace(b'\r\n',b'\n')))


def observe(slot,role,r):
    proc=None
    def packet(child,link):
        nonlocal proc
        proc=child
        return compact(link)
    cutoff=r['start']+f.LIMIT['target']*f.HZ
    try:
        create(slot,role,command(slot.name,role),r,None,cutoff,packet)
    except sp.TimeoutExpired:
        # 独立留存同一原对象，不能让超时异常吞掉本层的未退出状态。
        begin=f.tick()
        link=load(slot/(role+'-created.json'))
        original=load(slot/(role+'-exit.json'))
        require(begin>=cutoff and original['original_wait'] is None and original['late'] is True and
                id(proc)==link['object'] and same(API.inspect(proc),link['child']),'未保持原超时对象')
        code=proc.wait(timeout=remaining(r['start'],r['start']+f.LIMIT[role]*f.HZ))
        claim(slot/(role+'-cleanup.json'),dict(begin=begin,end=f.tick(),code=code,handle=int(proc._handle),
              object=id(proc),pid=proc.pid,original=sha(compact(original)),dispatch_allowed=False))
        return code
    raise ValueError('未命中本层原等待超时')


def review(name):
    slot=f.folder(name)
    r=f.model(slot,replay=True)
    path=slot/'joint.json'
    envelope=load(path)
    if name=='fault-a825bc51f7b147c58502716a78037ebf':
        require(sha(read(regular(path)))==sha(compact(envelope))==
                '1d3d6550d6da3b430b50b7dd59a5771f2be42bbfc52bbee6ca8f0350d8275fb1' and
                envelope['inner']==sha(compact(r)),'联合原请求漂移')
    else:
        require(r['case']=='timeout' and same(envelope,joint(r)),'不是本批联合原等待试验')
    cutoff=r['start']+f.LIMIT['target']*f.HZ
    last=None
    pids=[]
    ends={}
    collected={}
    files={'joint.json','request.json','holder.once','owner.json','outcome.json','pending.json','ready.json','return.json'}
    for role,code in [('outer',58),('holder',53),('target',0)]:
        path=slot/(role+'-created.json')
        link=load(path)
        end=load(slot/(role+'-exit.json'))
        cleanup='reaped.json' if role=='target' else role+'-cleanup.json'
        final=load(slot/cleanup)
        files.update({path.name,cleanup,role+'-exit.json',role+'.log'})
        child=link['child']
        require(link['request']==sha(compact(envelope if role=='outer' else r)) and link['role']==role and
                link['slot']==name and link['argv']==command(name,role) and Path(child['image'])==PYTHON and
                child['original_handle'] is link['owner']['original_handle'] is True and not read(regular(slot/(role+'.log')))
                and all(positive(n) for n in (child['handle'],child['birth'],child['pid'],link['inherited'],link['object']))
                and child['birth']>=link['owner']['birth'],'原进程、句柄、映像或参数变化')
        if last is not None:
            require(last['created']<=link['start'] and all(same(last['child'][k],v) for k,v in link['owner'].items()),
                    '联合等待父子断链')
        else:
            pids.append(link['owner']['pid'])
        pids.append(child['pid'])
        binding=dict(pid=child['pid'],object=link['object'],handle=child['handle'])
        require(r['start']<=link['start']<=link['created']<cutoff<=end['end']<=final['begin']<final['end'] and
                same(end,dict(binding,end=end['end'],original_wait=None,late=True,created=sha(read(regular(path))))) and
                same(final,dict(binding,begin=final['begin'],end=final['end'],code=code,dispatch_allowed=False,
                                original=sha(compact(end)),**({'console':0,'remaining':0} if role=='target' else {}))),
                '原等待不再是超时未知或收尾替换了原对象')
        require(final['end']<r['start']+f.LIMIT['holder' if role=='target' else role]*f.HZ,'试验清理也已越界')
        ends[role]=end['end']
        collected[role]=final['end']
        last=link
    rec=load(slot/'owner.json')
    returned=load(slot/'return.json')
    pending=load(slot/'pending.json')
    outcome=load(slot/'outcome.json')
    console=rec['console']
    require(len(set(pids))==4 and same(f.get_once(slot),f.proof(load(slot/'holder-created.json'))) and
            rec['error']=='TimeoutExpired' and rec['job_owner']==pids[2] and rec['remaining']==2 and rec['samples']>0 and
            rec['job_active']==3 and rec['job_terminated']==0 and rec['job_children']==2 and rec['dispatch_allowed'] is False
            and f.CONSOLE==Path(console['image']) and positive(console['birth']) and positive(console['handle']) and
            console['pid'] not in pids and {pid for event,pid,_ in rec['job_events'] if event==6}=={*pids[2:],console['pid']}
            and len(rec['job_events'])==3 and same(rec['members'],dict(target=[child[k] for k in ('pid','birth','handle')]))
            and load(slot/'reaped.json')['remaining']==0,'不能将目标超时时的作业残留改报为零')
    require(pending['observed']<cutoff and same(pending['report']['waits'],dict(target=None,holder=None)) and
            max(ends.values())<returned['qpc']<collected['target']<=outcome['qpc']<collected['holder']<collected['outer']
            and ends['target']<=rec['collected']<=load(slot/'reaped.json')['begin'] and returned['me']['pid']==pids[-1]
            and returned['code']==0 and outcome['holder']==53 and outcome['problem']=='TimeoutExpired','联合超时与结算次序错误')
    require({p.name for p in slot.iterdir()}==files,'联合试验原件集合不符')
    digest=sha(compact({p.name:sha(read(regular(p))) for p in slot.iterdir()}))
    def elapsed(points):
        return [(points[role]-r['start'])/10000 for role in f.LIMIT]
    return dict(run=name,pids=pids,waits=[None]*3,wait_ms=elapsed(ends),cleanup_codes=[0,53,58],
                cleanup_ms=elapsed(collected),remaining_reported=2,cleanup_remaining=0,evidence=digest,
                passed=False,retry_allowed=False,dispatch_allowed=False)


def main():
    parser=argparse.ArgumentParser(description=__doc__,allow_abbrev=False)
    parser.add_argument('--project-pve',required=True,action='store_true')
    group=parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--exercise',action='store_true')
    group.add_argument('--outer')
    group.add_argument('--review')
    args=parser.parse_args()
    f.validate_clock()
    if args.review:
        print(review(args.review))
        return 0
    if args.outer:
        slot=f.folder(args.outer)
        r=f.model(slot)
        require(r['case']=='timeout' and same(load(slot/'joint.json'),joint(r)),'非同次联合超时试验')
        receive_parent(slot,'outer',command(slot.name,'outer'),joint(r))
        require(observe(slot,'holder',r)==53,'持有者清理结果不符')
        return 58
    f.check_machine(True)
    slot=f.folder('fault-'+f.uuid4().hex)
    slot.mkdir(parents=True)
    print('三层共用截止：',slot.name,flush=True)
    with ExitStack() as stack:
        for path in (SELF,f.SELF):
            f.lock_file(stack,path,sha(read(regular(path))))
        r=f.request(slot.name,'timeout',f.tick())
        claim(slot/'request.json',r)
        claim(slot/'joint.json',joint(r))
        require(observe(slot,'outer',joint(r))==58,'外层清理结果不符')
        print(review(slot.name))
    return 0


if __name__=='__main__':
    sys.exit(main())
