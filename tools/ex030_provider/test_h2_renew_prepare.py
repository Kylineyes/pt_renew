"""修复版真实资格回执和无窗父子交接。无计划、批准、目标或桌面操作。"""
from contextlib import ExitStack
from pathlib import Path
import sys
import time

SELF=Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
import h2_renew_chain as chain
from h2_candidate import parse, read, require, sha
from h2_ownership import (claim, compact, create, load, parent_identity, positive, receive_parent,
                          remaining, same, validate_clock, verify_wait)
from p2_continuation import regular
from pve_probe import lock_file
from read_route import tick
from async_product_client.review import wall_ns

BASE=chain.batch.EV.parent/'renew-preparation'
COHORT='3df5a7d0f71ee4b2f3713b7110474ba654e4ea5de5f9aa804f0bf82efdbdf0a9'
SOURCE='688f1969a53e0076fef7f67878f46457a30dc18978692ad4cd0a197b5259513d'
SESSION='01a27d2f-33f5-725b-ab59-ef7c4cd33792'


LENGTH=4132211
DIGEST='6923eee9bf02d06825fb748c8300aae9f9a551ac6672990b5989e03ee00350c7'
IDS=('1db5f425','7914ae6f')


def origin(ready):
    path,=ready.gate.JOURNALS.glob('*/*_'+SESSION+'.jsonl')
    with regular(path).open('rb') as stream:
        raw=stream.read(LENGTH)
    require(len(raw)==LENGTH and sha(raw)==DIGEST,'原会话前缀变化')
    lines=raw.splitlines(keepends=True)
    call,result,report=ready.tool_result([parse(line) for line in lines[-2:]],ready.COMMAND+'qualify')
    prefix=ready.journal_prefix(SESSION,path,LENGTH-len(lines[-1]))
    expected=dict(scope='h2-operator-only',operator=SESSION,journal=str(path),dispatch_allowed=False,
                  readiness=dict(cohort=COHORT,prefix=prefix))
    require(same(report,expected) and (call['id'],result['id'])==IDS,'非本次在用操作者原资格')
    return report,wall_ns(result['timestamp'])


def request(ready,start,wall):
    report,end=origin(ready)
    require(positive(start) and positive(wall) and end<=wall,'资格晚于原交接起点')
    return dict(scope='renew1-offline-only',script=sha(read(regular(SELF))),report=report,sources=SOURCE,
                start=start,wall=wall,deadline=start+300_000_000,dispatch_allowed=False)


def command():
    return [str(chain.batch.PYTHON),'-X','utf8','-I','-S','-B',str(SELF),'receiver']


def hold(stack,ready,r):
    gate=ready.gate
    require(gate.APPROVED_PLAN_SHA is gate.APPROVED_GRANT_SHA is None and not gate.ONCE.exists()
            and gate.sources()==SOURCE,'非本批未批准未消费状态')
    # 仅检查资格时钟是否早于本次实际无窗起点，不生成确认记录。
    ready.check_readiness(dict(r['report'],confirmation=dict(start_wall_ns=r['wall'])),SOURCE,stack=stack)
    held=ready.hold_package(stack)
    require(same(held,dict(files=301,children=17,remaining=0,binding=gate.binding(),dispatch_allowed=False)),
            '同批运行时、资格或等待变化')
    remaining(r['start'],r['deadline'])


def exercise(ready):
    require(not BASE.exists(),'已用无窗交接槽')
    r=request(ready,tick(),time.time_ns())
    with ExitStack() as stack:
        lock_file(stack,SELF,r['script'])
        hold(stack,ready,r)
        BASE.mkdir(mode=0o700)
        claim(BASE/'request.json',r)
        lock_file(stack,BASE/'request.json',sha(compact(r)))
        claim(BASE/'held.json',dict(qpc=tick(),request=sha(compact(r))))
        require(create(BASE,'reader',command(),r,None,r['deadline'],lambda proc,launch:compact(launch))==0,
                '无窗交接原等待异常')
        remaining(r['start'],r['deadline'])
        claim(BASE/'released-after.json',dict(qpc=tick(),request=sha(compact(r))))


def receiver(ready):
    r=load(BASE/'request.json')
    require(same(r,request(ready,r['start'],r['wall'])),'原交接请求变化')
    link=receive_parent(BASE,'reader',command(),r)
    accepted=tick()
    with ExitStack() as stack:
        hold(stack,ready,r)
        parent_identity(link['inherited'],link['owner'])
        claim(BASE/'observed.json',dict(accepted=accepted,qpc=tick(),request=sha(compact(r)),dispatch_allowed=False))


def review(ready):
    files={'request.json','reader.log','reader-created.json','reader-exit.json','held.json','observed.json','released-after.json'}
    require(set(p.name for p in BASE.iterdir())==files and not read(regular(BASE/'reader.log')),'原件或错误流变化')
    r=load(BASE/'request.json')
    require(same(r,request(ready,r['start'],r['wall'])),'原交接请求变化')
    first,last=verify_wait(BASE,'reader',command(),r,r['deadline'],0)
    held,seen,released=[load(BASE/(k+'.json')) for k in ('held','observed','released-after')]
    pin=sha(compact(r))
    require(same(seen,dict(accepted=seen['accepted'],qpc=seen['qpc'],request=pin,dispatch_allowed=False)) and
            all(same(v,dict(qpc=v['qpc'],request=pin)) for v in (held,released)),'原交接凭据变化')
    stamps=[r['start'],held['qpc'],first['start'],first['created'],seen['accepted'],seen['qpc'],last['end'],
            released['qpc'],r['deadline']]
    require(all(positive(v) for v in stamps) and stamps==sorted(set(stamps)),'交接错序或超时')
    return dict(evidence=sha(compact({k:sha(read(regular(BASE/k))) for k in files})),original_wait=last['original_wait'],
                held_ms=(held['qpc']-r['start'])/10000,wait_ms=(last['end']-r['start'])/10000,dispatch_allowed=False)


if __name__=='__main__':
    require(sys.argv[1:] in (['exercise'],['receiver'],['review']) and BASE.resolve()==BASE,'无窗参数或位置不符')
    chain.checked_paths()
    sys.path.insert(0,str(chain.DEST))
    import r1_h2_readiness as ready
    validate_clock()
    if sys.argv[1]=='receiver':
        receiver(ready)
    else:
        if sys.argv[1]=='exercise':
            chain.batch.prior.check_machine(True)
            exercise(ready)
        print(review(ready))
