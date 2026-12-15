"""H2 协调循环。持有者提供进程与运行时；此模块无启动和签发入口。"""
from dataclasses import dataclass
from pathlib import Path
import re
import time

from h2_authority import APPROVED_PLAN_SHA
from h2_candidate import parse, read, require, sha
from h2_channel import FRAMES, IMAGES
from h2_dual import ACTIONS, HZ, READS
from h2_entry_check import OUT, PIN, compact
from h2_entry_build import LIVE
from h2_observe import LAST, Stream, check_prefix_input, observe, original_focus, prefix
from h2_receipt import Ledger
from h2_reviews import Reviews
from h2_runtime import BASE, ROOT, IMAGE
from h2_warm import RUNTIME_PIN, check_binding as check_runtime, check_package, confirm_caps
from h2_timeline import ORDER, check_events, check_input, number
from p2_continuation import regular
from read_main import input_stamp
from read_route import tick


@dataclass(frozen=True)
class Context:
    audit: object
    slot: Path
    root: Path
    plan_hash: str
    session: str
    journal: Path
    start: int
    target: dict
    thread: int
    runtime: str
    build: dict

    def deadline(self,n):
        require(type(n) is int and 1<=n<=26,'无效全局帧号')
        return self.start+HZ*(300 if n==1 else 1080 if n<21 else 1500)


def check_binding(ctx,plan_bytes,entry_bytes,approval,now):
    """验证来自外部的独立批准及两份原件；不允许用计划自报摘要替代上层批准。"""
    require(approval is not None and re.fullmatch('ex030-[a-f0-9]{32}',ctx.slot.name)
            and ctx.slot==BASE/ctx.slot.name and ctx.root==ROOT/ctx.slot.name and
            type(ctx.start) is int and 0<ctx.start<=now<ctx.deadline(1),'无独立批准、槽不符或准备期已过')
    p=parse(plan_bytes)
    require(ctx.plan_hash==sha(plan_bytes)==approval['plan'] and approval['run']==ctx.slot.name and
            approval['operator']==ctx.session and approval['journal']==str(ctx.journal) and
            approval['idle_confirmed'] is True and approval['windows_session']==2 and
            approval['model']=='cyxbmw/gpt-6.2-sol' and approval['thinking']=='high' and
            0<approval['confirmed']<=ctx.start<=now<approval['prepare_until']<=ctx.deadline(1),
            '外部批准与原操作者、桌面、有效期或计划不符')
    require(p['name']==ctx.slot.name and p['scope']=='h2-external-once' and p['scenario']=='H2'
            and p['start']==str(ctx.start) and p['target']==IMAGE and p['candidate']==PIN and
            p['runtime']==RUNTIME_PIN and p['dispatch_allowed'] is True and p['operator']==ctx.session
            and p['journal']==str(ctx.journal) and ctx.build['artifacts'][LIVE][1]==IMAGE,'非本批 H2 计划')
    ctx.audit.identity(ctx.target,str(OUT/LIVE),IMAGE)
    require(ctx.audit.integer(ctx.thread) and ctx.audit.text(ctx.runtime),'缺 GUI 线程或运行时标识')
    entry=parse(entry_bytes)
    owner=approval['holder']
    expected=dict(mode='--external-h2',slot=ctx.slot.as_posix(),nonce=ctx.slot.name[6:],image=IMAGE,
                  holder=str(owner['pid']),holder_birth=str(owner['birth']),handle=str(owner['inherited']),
                  pid=str(ctx.target['pid']),birth=str(ctx.target['birth']),start=str(ctx.start))
    require(entry_bytes==compact(expected) and entry==expected and owner['pid']!=ctx.target['pid'] and
            all(ctx.audit.integer(owner[k]) for k in ('pid','birth','inherited')) and
            owner['birth']<=ctx.target['birth'] and sha(entry_bytes)==approval['entry'],'非同批入口或原持有者')


def stable(audit,a,b):
    omit={'seq','qpc','begin'}
    require(a['hwnd']==b['hwnd'] and a['stamp']==b['stamp'] and a['observed']<=b['observed'] and
            a['qt']['seq']<=b['qt']['seq'] and number(a['qt']['qpc'])<=number(b['qt']['qpc']) and
            audit.eq(a['windows'],b['windows']) and audit.eq({k:v for k,v in a['qt'].items() if k not in omit},
                                                            {k:v for k,v in b['qt'].items() if k not in omit}),
            '最后守卫与双读时的原窗口或业务状态不一致')


def cycle(port):
    """唯一顺序。图像意见、下一次双读与最终投递分别计时；任一异常立刻毒化整条链。"""
    if port.state!='new':
        port.state='rejected'
        port.ledger.next=None
        raise ValueError('本协调器已开始或已封闭')
    port.state='running'
    try:
        port.begin()
        for n in READS:
            require(port.ledger.next==n,'全局读帧不连续')
            port.wait_ready(n)
            port.reviews.verify(n,port.now())
            with port.prepare(n) as step:
                result=step.sample()
                require(port.ledger.next==n+1,'双读未按本帧结算')
                step.recheck()
                if n in IMAGES:
                    require(set(result)=={'png'},'取图帧不得提供动作参数')
                    step.image(result['png'])
                elif n==17:
                    require(result=={'declaration_required':True},'第 17 帧只能发布一次声明')
                    step.authorize()
                else:
                    require(n+1 in ACTIONS and set(result)=={'xy','extra'},'动作没有本代独立读数')
                    step.dispatch(result)
                require(port.ledger.next==n+(2 if n+1 in ACTIONS else 1),'动作或观察结算错序')
            require(port.state=='running','协调器发生重入')
        result=port.finish()
        port.state='closed'
        return result
    except BaseException:
        port.state='rejected'
        port.ledger.next=None
        raise


class Coordinator:
    """持有者必须保持原进程对象并在返回后核对两层等待。此处不将收到 final 视为退出。"""
    def __init__(self,ctx,owner):
        self.ctx=ctx
        self.owner=owner
        self.state='new'
        self.reviews=Reviews(ctx)
        self.ledger=Ledger(ctx.audit,ctx.target,ctx.runtime,owner.runtime['pid'],
                           owner.children_pid('provider'),owner.children_pid('sidecar'))
        self.issued={}
        self.xy=self.transfer=None
        self.events=Stream(ctx.slot/'events.jsonl',1024*1024)
        self.pulses=Stream(ctx.slot/'pulse.jsonl',48*1024*1024)
        self.handles={}
        self.times={}
        self.ids={}
        self.last=None
        self.admitted=False

    @staticmethod
    def now():
        return tick()

    def begin(self):
        c,o=self.ctx,self.owner
        # 本地 manifest 或 entry-consumed 均非启动授权，必须由原持有者另传批准。
        require(APPROVED_PLAN_SHA is not None and c.plan_hash==APPROVED_PLAN_SHA,'没有独立核准的正式现场计划')
        o.check_owner()
        check_runtime(o.record.get('binding'))
        check_package(o.data)
        entry=read(regular(c.slot/'entry-consumed.json'))
        check_binding(c,read(regular(BASE/(c.slot.name+'.plan.json'))),entry,o.approval,self.now())
        require(read(regular(c.slot/'provider-used.sha256'))==sha(entry).encode() and o.slot==c.slot and
                o.root==c.root and o.audit is c.audit and o.api.inspect(o.proc)==o.ident and
                c.target==dict(o.ident,sha256=IMAGE) and o.ready['runtimeId']==c.runtime and o.hz==HZ,
                '持有者、运行时或提供方消费记录不符')
        trace=c.root/'trace'
        def get(name):
            return parse(read(regular(trace/name)))
        cli=parse(read(regular(c.slot/'hello.raw')))
        confirm_caps(c.audit,cli,get('response-1.raw'),c.runtime)
        self.ledger.accept(1,get('request-1.raw'),{},get('rpc-1.json'),get('sent-1.json'),get('received-1.json'),cli)
        require(c.start<=self.ledger.last<=self.now()<c.deadline(1),'握手不在准备期内')
        self.admitted=True

    def prepare(self,n):
        from h2_port import Stage
        require(self.admitted and self.state=='running' and self.ledger.next==n and n in READS,'未获准的阶段')
        return Stage(self,n)

    def wait_ready(self,n):
        c=self.ctx
        limit=min(c.deadline(n),self.now()+(8 if n in (2,16,24) else 2)*HZ)
        expected=next(i for i,(label,_) in enumerate(ORDER,1) if label==LAST[n])
        while self.now()<limit:
            self.owner.check_owner()
            events=self.events.update()
            require(len(events)<=expected and [(e['event'],e['phase']) for e in events]==ORDER[:len(events)],
                    '宿主跳过当前阶段或报告失败')
            samples=self.pulses.update()
            if len(events)==expected and samples and samples[-1]['kind']=='sample':
                q=samples[-1]
                if number(q['begin'])>=number(events[-1]['qpc']) and q['keys']==2*sum(n>k for k in (5,7,11)) and q['mouse']==(0 if n==2 else 2):
                    return
            time.sleep(.01)
        raise ValueError('等待本次产品状态超时：'+LAST[n])

    def state_for(self,n):
        c=self.ctx
        events=self.events.update()
        samples=self.pulses.update()
        now=self.now()
        handles,times=prefix(events,n,c.slot,c.target,c.thread,c.start,now,self.issued,self.reviews.token,self.reviews.publication)
        require(self.handles.items()<=handles.items() and self.times.items()<=times.items() and samples and
                number(samples[-1]['begin'])>=times[LAST[n]],'窗口或事件换代、样本早于业务变化')
        self.handles,self.times=handles,times
        check_prefix_input(samples,n,target=c.target,thread=c.thread,handles=handles,issued=self.issued,
                           xy=self.xy,latest=samples[-1],now=now)
        return observe(c.audit,n,self.owner.native,c.target,c.thread,self.owner.stamp,samples[-1],handles)

    def handover(self):
        c=self.ctx
        self.wait_ready(21)
        events=self.events.rows
        destroyed=next(number(e['qpc']) for e in events if e['event']=='business-destroyed')
        sample=original_focus(self.owner.native,c.thread)
        require(sample['ok'] and number(events[-1]['qpc'])<=sample['start']<=sample['end']<destroyed+15_000_000
                and all(sample[k]==number(events[-1]['control']) for k in ('active','focus','front','after'))
                and input_stamp()==self.owner.stamp,'原线程控制窗未在 1500 ms 内自然聚焦')
        self.transfer=sample

    def finish(self):
        c=self.ctx
        require(self.ledger.next==27 and len(self.reviews.history)==4 and self.reviews.pending is None
                and self.reviews.publication and self.transfer,'缺末帧、续行、实读或自然转焦')
        limit=min(self.now()+8*HZ,c.deadline(26))
        while self.now()<limit:
            events=self.events.update()
            require([(r['event'],r['phase']) for r in events]==ORDER[:len(events)],'退场阶段拒绝或重复关闭')
            if len(events)==len(ORDER):
                break
            time.sleep(.02)
        else:
            raise ValueError('等待完整关闭观察超时')
        handles=check_events(self.events.update(final=True),target=c.target,slot=c.slot,start=c.start,
            thread=c.thread,declaration=self.reviews.token,issued=self.issued,publication=self.reviews.publication,
            transfer=self.transfer)
        check_input(self.pulses.update(final=True),c.target,c.thread,handles,self.issued,self.xy)
        self.ledger.finish(handles)
        from h2_reviews import declaration
        declaration(c.slot,c.target,self.reviews.token,consumed=True)
        require(self.now()<c.deadline(26) and not self.owner.native.enumerate(c.target['pid']) and
                input_stamp()==self.owner.stamp,'结束超时、窗口残留或额外输入')
        return dict(issued=self.issued,transfer=self.transfer,publication=self.reviews.publication,
                    windows=handles,waits_pending=True,dispatch_allowed=False)
