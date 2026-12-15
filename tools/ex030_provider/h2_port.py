"""H2 单步端口。仅供已核准原持有者的协调循环使用；不创建目标、运行时或计划。"""
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
import subprocess as sp
import time

from h2_candidate import parse, read, require
from h2_channel import FRAMES, cli_args
from h2_coordinator import stable
from h2_dual import ACTIONS, HZ, budget, phase
from h2_entry_check import reader_cmd
from h2_late_build import save
from h2_receipt import receipt
from h2_sample import pair
from p1_port import pending, witness_member
from p2_commit import check_pair
from p2_continuation import regular
from p2_port import Step, grant, publish, stop
from p2_values import check_continuity
from read_main import input_stamp, preload
from read_route import tick


class Stage(Step):
    def __init__(self,coordinator,n):
        self.flow=coordinator
        self.ctx=coordinator.ctx
        action=FRAMES[n].label.removesuffix('-key') if n+1 in ACTIONS else None
        super().__init__(coordinator.owner,action,FRAMES[n-1].label,n)
        self.reader_phase=phase(n)
        self.stack=ExitStack()
        self.limit=self.ctx.deadline(n)
        self.forwarded=False

    def __enter__(self):
        require(self.flow.admitted and self.flow.state=='running' and self.flow.ledger.next==self.frame and not self.used,
                '阶段已消费或未核准')
        self.used=True
        try:
            self.cli=self.warm_one('cli')
            self.reader=self.warm_one('reader')
            self.sender=self.warm_one('action') if self.action else None
            require(not (self.trace/f'rpc-{self.frame}.json').exists(),'预热期间已有查询')
        except BaseException:
            self.close()
            raise
        return self

    def __exit__(self,*unused):
        self.close()

    def close(self):
        try:
            self.stack.close()
        finally:
            for key,blob in self.files.items():
                save(self.ctx.slot/(self.phase+'.'+key),blob)
            save(self.ctx.slot/(self.phase+'.json'),self.data)

    def warm_one(self,key):
        helper=key=='reader'
        o=self.o
        args=reader_cmd(self.reader_phase) if helper else [self.ctx.root/'bin/orca.exe','--p2-once']
        env=o.reader_env if helper else dict(o.cli_env,EX030_H2_FRAME=str(self.frame+int(key=='action')))
        self.mark(key+'_launch')
        p=self.stack.enter_context(sp.Popen(args,cwd=o.slot if helper else o.root,env=env,
            stdin=sp.PIPE,stdout=sp.PIPE,stderr=sp.PIPE,bufsize=0,creationflags=sp.CREATE_NO_WINDOW))
        self.stack.callback(stop,p)
        if helper:
            answer=preload(p,self.reader_phase)
        else:
            until=min(tick()+4*HZ,self.limit)
            while not (answer:=pending(p.stdout)):
                require(p.poll() is None and tick()<until,'CLI 预热超时或提前退出')
                time.sleep(.005)
            require(answer==b'p2-ready:no-query\n','CLI 预热没有空查询确认')
        self.files[key+'.ready']=answer
        info=o.api.inspect(p)
        require(info['image']==str(args[0]),'预热映像变化')
        witness_member(o.record,o.observer.job,self.phase+'.'+key,info)
        self.data['processes'][key]=dict(info,argv=list(map(str,args)))
        self.mark(key+'_ready')
        return p

    def alive(self):
        self.o.check_owner()
        self.live()
        require(input_stamp()==self.o.stamp and tick()<self.limit,'输入标记或阶段截止改变')

    def left(self):
        now=tick()
        start=self.marks['start']
        remaining=min(self.limit,start+HZ//2)-now
        require(start<=now and remaining>0,'双读或投递已到截止')
        return remaining*100

    def snapshot(self):
        self.alive()
        return self.flow.state_for(self.frame)

    def wire(self,n):
        def file(name):
            return read(regular(self.trace/name))
        return dict(request=file(f'request-{n}.raw'),response=file(f'response-{n}.raw'),
                    sent_guard=file(FRAMES[n-1].label+'.sent'),
                    **{k:parse(file(f'{k}-{n}.json')) for k in ('rpc','sent','received')})

    def sidecar(self,n,hwnd,extra):
        ledger=self.flow.ledger
        label=FRAMES[n-1].label
        g=dict(ledger.common,frame=n,phase=label,hwnd=hwnd,main=int(self.flow.handles['main']),
               control=int(self.flow.handles.get('panel',0)),**extra)
        save(self.trace/(label+'.guard'),g)
        return g

    def sample(self):
        c,n=self.ctx,self.frame
        self.mark('start')
        before=self.data['before']=self.snapshot()
        self.mark('guard')
        if self.flow.last is not None:
            stable(c.audit,self.flow.last,before)
        self.hwnd=h=before['hwnd']
        self.modal=self.flow.times.get('await-continuation')
        if n in (16,17):
            self.limit=min(self.limit,self.modal+120*HZ)
        if self.flow.reviews.pending:
            self.limit=min(self.limit,self.flow.reviews.pending[1])
        self.sidecar(n,h,{})
        self.files['cli.args']=cli_args(n,c.target['pid'],h)
        self.files['reader.args']=f"{self.reader_phase}:{c.target['pid']}:{c.target['birth']}:{h}\n".encode()
        with ThreadPoolExecutor(2) as pool:
            tasks=[]
            for key,proc in [('cli',self.cli),('reader',self.reader)]:
                self.left()
                self.mark(key+'_publish')
                publish(proc,self.files[key+'.args'])
                tasks.append(pool.submit(self.receive,proc,key))
            for task in tasks:
                task.result(self.left()/1e9)
        self.mark('joined')
        self.left()
        self.data['after']=self.snapshot()
        wire=self.wire(n)
        for k in ('rpc','sent','received'):
            self.data[k]=wire.pop(k)
        require(not pending(self.o.server.stderr) and not read(regular(self.trace/'provider.stderr')),'运行时或提供方报告异常')
        result=pair(audit=c.audit,build=c.build,root=c.root,board=c.slot/'A.PCB',target=c.target,runtime=c.runtime,
                    thread=c.thread,stamp=self.o.stamp,record=self.data,files=self.files,ledger=self.flow.ledger,**wire)
        self.native=parse(wire['response'])['snapshot']
        self.raw=parse(self.files['cli.raw'])
        root_id=self.native['elements'][0]['runtimeId']
        role=FRAMES[n-1].role
        require(self.flow.ids.setdefault(role,root_id)==root_id,'跨读阶段根运行标识改变')
        if 8<=n<=14:
            qt=dict(before['qt'],phase=self.reader_phase,other=str(h))
            self.flow.ids['axes']=check_continuity(self.flow.ids.get('axes'),self.native,qt)
        self.mark('checked')
        self.left()
        return result

    def recheck(self):
        if 'final' in self.data:
            require('preflight' not in self.data,'最终守卫重复')
            self.data['preflight']=self.data['final']
        final=self.data['final']=self.snapshot()
        stable(self.audit,self.data['after'],final)
        self.left()
        return final

    def image(self,png):
        self.flow.reviews.ask(self.frame,self.marks,self.hwnd,self.raw,png,self.limit,self.modal,self.alive)
        last=self.data['approved']=self.snapshot()
        stable(self.audit,self.data['final'],last)
        self.flow.last=last

    def authorize(self):
        self.flow.reviews.publish(self.marks,self.modal,self.recheck)
        self.flow.last=self.data['final']

    def dispatch(self,result):
        n,c=self.frame+1,self.ctx
        label=FRAMES[n-1].label
        require(not self.forwarded and self.sender and self.flow.ledger.next==n,'动作阶段已结束')
        self.forwarded=True
        if n>=20:
            self.limit=min(self.limit,self.flow.reviews.take(self.frame,tick()))
        args=self.files['action.args']=cli_args(n,c.target['pid'],self.hwnd,result['xy'])
        proof=grant(self.action,self.native['snapshotId'],c.target,self.hwnd,result['xy'],c.thread,
                    self.marks['start'],self.o.stamp)
        self.sidecar(n,self.hwnd,result['extra'])
        info=self.data['processes']['action']
        require(self.o.api.inspect(self.sender)=={k:v for k,v in info.items() if k!='argv'},'动作 CLI 身份改变')
        self.recheck()
        self.mark('armed')
        save(c.root/(label+'.once'),proof)
        require(input_stamp()==self.o.stamp and self.o.native.foreground()==self.hwnd and
                self.o.native.focus(self.hwnd)==self.hwnd and not self.o.observer.failure,'许可后输入或前景变化')
        self.left()
        self.mark('action_publish')
        publish(self.sender,args)
        self.receive(self.sender,'action')
        self.audit.positive_wait(info,self.files['action.stderr'])
        self.left_after_send(n,proof)
        wire=self.wire(n)
        req,reply,cli=map(parse,(wire.pop('request'),wire.pop('response'),self.files['action.raw']))
        sent=parse(wire.pop('sent_guard'))
        require(self.marks['action_publish']<=wire['rpc']['runtime_received'] and
                wire['sent']['provider_sent']<=self.data['issued']<=wire['received']['provider_received']<=self.marks['action_first']
                and not pending(self.o.server.stderr) and not read(regular(self.trace/'provider.stderr')),'实际发出、原回执时序或错误流异常')
        self.flow.ledger.accept(n,req,sent,cli=cli,snapshot=reply['snapshot']['snapshotId'],extra=result['extra'],**wire)
        if n in (15,20,23,26):
            check_pair(self.audit,self.trace,self.native,req,reply,self.data['issued'],label=label)
        if n==3:
            q=self.data['before']['qt']
            self.flow.xy=q['px'],q['py']
        if n in (3,5,7,11):
            self.o.stamp=input_stamp()
        self.flow.last=None
        qt={}
        if n<15:
            self.flow.wait_ready(n+1)
            state=self.data['post']=self.flow.state_for(n+1)
            self.flow.last=state
            q=state['qt']
            qt=dict(q,other=q['popup'] if n==5 else q['modal'])
        receipt(self.audit,n,self.native,result,req,reply,cli,c.runtime,qt)
        if n==20:
            self.flow.handover()
            self.data['transfer']=self.flow.transfer
        self.mark('post')

    def left_after_send(self,n,proof):
        label=FRAMES[n-1].label
        issued=int(read(regular(self.trace/(label+'.qpc'))))
        budget(self.frame,self.marks,self.ctx.start,issued)
        require(issued<self.limit and read(regular(self.ctx.root/(label+'.used')))==proof and
                not (self.ctx.root/(label+'.once')).exists(),'许可未原样消费或超过本次意见截止')
        self.data['issued']=self.flow.issued[n]=issued
