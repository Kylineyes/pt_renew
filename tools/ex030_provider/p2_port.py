"""一次性双读与同通道输入。只接受预定校准阶段，消费后没有重试分支。"""
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
import ctypes as ct
from ctypes import wintypes as w
import json
import subprocess as sp
import time

from guest_probe import check_pipe
from guest_runtime import need
from p1_plan import save
from p1_port import drain,pending,witness_member
from p2_values import NEXT,WRITES,binding,check_continuity,check_transition
from p2_check import TITLE,initial,qt_state,receipt
from read_main import input_stamp,preload
from read_route import tick,trace


DISCARDS = ('discard-original','discard-exit')


def budget(start,now,hz):
    need(type(start) is type(now) is type(hz) is int and 0<start<=now and (now-start)*2<hz,
         '起点无效或达到 500 ms，停止本槽')
    return ((hz-2*(now-start))*500_000_000)//hz


def following(mode,action):
    if mode=='transition':
        return {'discard-original':'control','finish':'exit','discard-exit':'closed'}[action]
    if mode=='finish':
        return {'finish':'exit','discard-exit':'closed'}[action]
    if mode in ('discard','continuation'):
        return {'discard-original':'retained','discard-exit':'closed'}[action]
    if mode=='chain' and action=='select':
        return 'main'
    if mode in ('chain','values') and action in NEXT:
        return NEXT[action]
    return {'select':'selected','m':'menu','t':'x','tab':'y','commit':'moved'}[action]


def arguments(action,pid,hwnd,xy=None,*,image=False):
    cmd = 'get-app-state' if action is None else 'click' if action in ('select','commit','finish',*DISCARDS) else 'press-key'
    if action in WRITES:
        cmd = 'set-value'
    args = ['computer',cmd,'--environment','local','--app','pid:'+str(pid),'--window-id',str(hwnd),'--no-screenshot','--json']
    if image:
        need(action is None,'仅独立读取可以带图')
        args.remove('--no-screenshot')
    if action=='select':
        args.extend(['--full-tree','--x',str(xy[0]),'--y',str(xy[1]),'--mouse-button','left','--click-count','1'])
    elif action in ('commit','finish',*DISCARDS):
        need(xy and len(xy)==2 and all(type(v) is int and v>0 for v in xy),'提交索引或主窗非法')
        args.extend(['--full-tree','--element-index',str(xy[0]),'--mouse-button','left','--click-count','1'])
    elif action in WRITES:
        need(xy and type(xy[0]) is int and xy[0]>0 and xy[1]==WRITES[action][1],'字段索引或值不符')
        args.extend(['--full-tree','--element-index',str(xy[0]),'--value',xy[1]])
    elif action is not None:
        need(action in ('m','t','tab'),'非指定按键')
        args.extend(['--full-tree','--key',action])
    return json.dumps(args,separators=(',',':')).encode('ascii')


def grant(name,snapshot,target,hwnd,xy,thread,start,stamp):
    fields = ['select-ft-once' if name=='select' else name,snapshot,target['pid'],target['birth'],hwnd]
    if name in ('select','commit','finish',*DISCARDS) or name in WRITES:
        fields.extend(xy)
    return ':'.join(map(str,[*fields,thread,start,stamp])).encode('ascii')


def publish(process,data):
    need(not process.stdin.closed and process.poll() is None and process.stdin.write(data)==len(data),'原进程发布不完整')
    process.stdin.close()


def stop(process):
    # 仅清理本次预热的原进程。关闭未发布的管道，保留非零退出，绝不发送兜底参数。
    if process.poll() is None:
        if not process.stdin.closed:
            process.stdin.close()
        if not process.stdout.closed:
            process.stdin = None
            try:
                process.communicate(timeout=6)
            except sp.TimeoutExpired:
                process.kill()
                process.wait(3)
                raise


class Step:
    def __init__(self,owner,action,phase,frame):
        self.o,self.action,self.phase,self.frame = owner,action,phase,frame
        self.reader_phase = phase
        self.audit = owner.audit
        self.trace = owner.root/'trace'
        self.files = {}
        self.data = dict(action=action,phase=phase,frame=frame,marks={},processes={})
        self.marks = self.data['marks']
        self.used = False

    def mark(self,key):
        now = tick()
        need(key not in self.marks,'阶段事件重复：'+key)
        self.marks[key] = now
        return now

    def left(self):
        return budget(self.marks['start'],tick(),self.o.hz)

    def warm(self,stack,key):
        o = self.o
        helper = key=='reader'
        args = [o.reader,self.phase,'batch'] if helper else [o.root/'bin/orca.exe','--p2-once']
        if helper and o.mode in ('discard','continuation','finish','transition'):
            from discard_sample import reader_args
            args = reader_args(o.reader,self.reader_phase,transition=o.mode=='transition')
        self.mark(key+'_launch')
        proc = stack.enter_context(sp.Popen(args,cwd=o.slot if helper else o.root,env=o.reader_env if helper else o.cli_env,
              stdin=sp.PIPE,stdout=sp.PIPE,stderr=sp.PIPE,bufsize=0,creationflags=sp.CREATE_NO_WINDOW))
        stack.callback(stop,proc)
        if helper:
            answer = preload(proc,self.reader_phase)
        else:
            deadline = time.monotonic()+4
            while not (answer:=pending(proc.stdout)):
                need(proc.poll() is None and time.monotonic()<deadline,'CLI 空参预热失败')
                time.sleep(.005)
            need(answer==b'p2-ready:no-query\n','CLI 未确认无查询预热')
        self.files[key+'.ready'] = answer
        info = o.api.inspect(proc)
        need(info['image']==str(args[0]),'预热映像不符')
        witness_member(o.record,o.observer.job,self.phase+'.'+key,info)
        self.data['processes'][key] = dict(info,argv=list(map(str,args)))
        self.mark(key+'_ready')
        return proc

    def live(self):
        o = self.o
        o.active(2)
        need(not o.observer.failure and o.api.inspect(o.proc)==o.ident and o.api.inspect(o.server)==o.runtime,
             '目标、运行时或观察器变化')
        check_pipe(o.ready,o.server)
        need(all(ct.windll.kernel32.WaitForSingleObject(h,0)==258 for h in o.children.values()),'常驻成员退出')

    def guard(self,stage,*,post=False,waiting=None):
        o = self.o
        self.live()
        qt = o.latest()
        stamp = input_stamp()
        need(post or stamp==o.stamp,'前置输入标记变化')
        if o.mode in ('finish','transition'):
            main,control,dialog = (int(qt[k]) for k in ('main','control','other'))
            modal = stage=='exit' or (o.mode=='transition' and stage=='business')
            hwnd = dialog if modal else main if stage=='closed' else control
            absent = stage=='business' and o.mode=='transition' and qt['mode']=='external-late'
            handles = [main]+([] if absent else [control])+([dialog] if modal else [])
        elif self.action=='select':
            hwnd = int(qt['main' if o.mode=='chain' else 'hwnd'])
            handles = [hwnd]
        elif self.action in ('commit',*DISCARDS):
            main,dialog = int(qt['main']),int(qt['other'])
            hwnd,handles = (main,[main]) if post else (dialog,[main,dialog])
        else:
            from p2_keys import windows
            hwnd,handles = windows(qt,stage,o.proc.pid)
        user = o.native.load()
        closed = o.mode in ('discard','continuation','finish','transition') and post and stage=='closed'
        if closed:
            handles = [h for h in handles if user.IsWindow(w.HWND(h))]
        else:
            need(o.native.foreground()==hwnd and o.native.focus(hwnd)==hwnd,'非自然前景或线程焦点')
        rows,threads = [],[]
        for h in handles:
            pid = w.DWORD()
            thread = user.GetWindowThreadProcessId(w.HWND(h),ct.byref(pid))
            need(thread and pid.value==o.proc.pid and user.GetAncestor(w.HWND(h),2)==h and
                 user.GetDpiForWindow(w.HWND(h))==96,'窗口根、进程或 DPI 不符')
            rows.append(o.native.window(h))
            threads.append(thread)
        if closed:
            need(not o.native.enumerate(o.proc.pid),'退场后仍有可见窗口')
        else:
            need(o.native.foreground()==hwnd and o.native.focus(hwnd)==hwnd,'守卫中窗口或焦点改变')
        need((len(set(threads))==1 or (closed and not handles)) and input_stamp()==stamp,'线程或输入改变')
        state = dict(hwnd=hwnd,threads=threads,windows=rows,qt=qt,stamp=stamp)
        if o.mode in ('finish','transition'):
            if o.mode=='transition':
                state['first_exists'] = bool(user.IsWindow(w.HWND(int(qt['firstOther']))))
            state['visible'] = sorted(o.native.enumerate(o.proc.pid))
            state['main_exists'] = bool(user.IsWindow(w.HWND(main)))
            state['control_exists'] = bool(user.IsWindow(w.HWND(control)))
            state['dialog_exists'] = bool(user.IsWindow(w.HWND(dialog)))
        elif o.mode in ('discard','continuation'):
            state['main_exists'] = bool(user.IsWindow(w.HWND(int(qt['main']))))
            state['first_exists'] = bool(user.IsWindow(w.HWND(int(qt['firstOther']))))
            if closed:
                state['visible'] = o.native.enumerate(o.proc.pid)
        if o.mode not in ('finish','transition') and (self.action in ('commit',*DISCARDS) or (o.mode=='chain' and stage=='values')):
            state['dialog_exists'] = bool(user.IsWindow(w.HWND(int(qt['other']))))
        if not post and (o.mode in ('chain','discard','continuation','finish','transition') or self.action=='commit'):
            need(0<=tick()-qt['qpc']<o.hz//5,'Qt 守卫过期')
        self.check_state(self.audit,self.action,stage,state,o.ident,post,mode=o.mode,
                         waiting=(self.frame in (2,3) and o.mode in ('continuation','transition') and not post) if waiting is None else waiting)
        return state

    @staticmethod
    def check_state(audit,action,stage,state,ident,post=False,*,mode,waiting=False):
        if mode=='transition':
            from p2_transition import check_guard
            return check_guard(audit,stage,state,ident,waiting=waiting)
        if mode=='finish':
            from p2_finish import check_guard
            return check_guard(audit,stage,state,ident)
        if mode in ('discard','continuation'):
            from p2_discard import check_guard
            return check_guard(audit,stage,state,ident,waiting=waiting)
        if mode=='chain':
            from p2_chain import check_guard
            return check_guard(audit,stage,state,ident)
        if mode=='commit':
            from p2_commit import check_state
            return check_state(audit,stage,state,ident,post)
        if action!='select':
            from p2_keys import check_key_state
            return check_key_state(audit,stage,state,ident,values=mode=='values')
        hwnd = state['hwnd']
        qt_state(audit,state['qt'],ident['pid'],hwnd,post)
        need(state['windows']==[dict(hwnd=hwnd,pid=ident['pid'],title=TITLE,cls='Qt6120QWindowIcon',owner=0,
                                     enabled=True,visible=True)] and len(state['threads'])==1 and
             audit.integer(state['threads'][0]),'不是独立选线主窗')

    def read_reply(self,key,n,method):
        o = self.o
        info = self.data['processes'][key]
        self.audit.positive_wait(info,self.files[key+'.stderr'])
        cli = self.audit.decode(self.files[key+'.raw'])
        need(cli['_meta']['runtimeId']==o.ready['runtimeId'] and cli['ok'] is True,'CLI 未在本槽完成')
        stamps,req,resp = trace(o.root,n,o.record,cli,method,self.marks[key+'_publish'],self.marks[key+'_first'])
        self.data[key+'_qpc'] = stamps
        need(not pending(o.server.stderr) and not (self.trace/'provider.stderr').read_bytes(),'运行时或提供方错误流非空')
        return self.audit.decode(req),self.audit.decode(resp),cli

    def receive(self,proc,key):
        drain(proc,key,self.mark,self.left if key!='action' else lambda: 5_000_000_000,
              self.files,self.data['processes'][key])

    def run(self):
        need(not self.used,'阶段已消费')
        self.used = True
        try:
            with ExitStack() as stack:
                self.once(stack)
        finally:
            for key,blob in self.files.items():
                save(self.o.slot/(self.phase+'.'+key),blob)
            save(self.o.slot/(self.phase+'.json'),self.data)

    def sample(self,cli,helper,*,image=False):
        o = self.o
        start = self.mark('start')
        before = self.data['before'] = self.guard(self.reader_phase)
        self.mark('guard')
        hwnd = before['hwnd']
        common = dict(target=str(o.proc.pid),hwnd=hwnd,provider=o.children_pid('provider'),sidecar=o.children_pid('sidecar'))
        if o.mode in ('finish','transition'):
            common['main'] = int(before['qt']['main'])
        if o.mode=='transition':
            common['control'] = int(before['qt']['control'])
        read_guard = dict(common,phase=self.phase,frame=self.frame)
        save(self.trace/(self.phase+'.guard'),read_guard)
        self.files['cli.args'] = arguments(None,o.proc.pid,hwnd,image=image)
        self.files['reader.args'] = f"{self.reader_phase}:{o.proc.pid}:{o.ident['birth']}:{hwnd}\n".encode()
        with ThreadPoolExecutor(2) as pool:
            self.left()
            self.mark('cli_publish')
            publish(cli,self.files['cli.args'])
            first = pool.submit(self.receive,cli,'cli')
            self.mark('reader_publish')
            publish(helper,self.files['reader.args'])
            second = pool.submit(self.receive,helper,'reader')
            first.result(self.left()/1e9)
            second.result(self.left()/1e9)
        self.mark('joined')
        self.left()
        after = self.data['after'] = self.guard(self.reader_phase)
        need(self.audit.read(self.trace/(self.phase+'.sent'))==read_guard,'读窗未由侧车确认')
        self.audit.positive_wait(self.data['processes']['reader'],self.files['reader.stderr'])
        view = self.audit.decode(self.files['reader.raw'])
        request,reply,raw = self.read_reply('cli',self.frame,'computer.getAppState')
        return start,before,after,common,view,request,reply,raw

    def once(self,stack):
        o = self.o
        if o.mode in ('continuation','finish','transition'):
            from p2_continuation import check_review
            check_review(o,self.frame)
        cli,helper,sender = [self.warm(stack,k) for k in ('cli','reader','action')]
        need(not (self.trace/f'rpc-{self.frame}.json').exists(),'预热阶段已有查询')
        start,before,after,common,view,request,reply,raw = self.sample(cli,helper)
        hwnd = before['hwnd']
        snap = reply['snapshot']
        board = o.slot/'A.PCB'
        chain = o.mode=='chain'
        if o.mode in ('finish','transition'):
            if o.mode=='transition':
                from p2_transition import check_previous,transition_binding as finish_binding
                from p2_continuation import declaration,consumed
                need(o.token==declaration(self.audit,o.slot,o.record['target'],o.mode),'连续收尾声明改变')
                consumed(self.audit,o.slot,o.token)
            else:
                from p2_finish import check_previous,finish_binding
            check_previous(self.audit,o.previous,before)
            stable(self.audit,o.last_read,before)
            o.fresh_snapshot(snap)
            xy,extra = finish_binding(self.audit,before,o.record['target'],board,view,request,reply,raw,self.frame)
            name,method = self.action,'computer.click'
        elif o.mode in ('discard','continuation'):
            from p2_discard import discard_binding,check_link
            check_link(o.previous,before)
            if o.mode=='continuation':
                from p2_continuation import declaration,consumed
                stable(self.audit,o.last_read,before)
                need(o.token==declaration(self.audit,o.slot,o.record['target']),'动作前续行声明变化')
                consumed(self.audit,o.slot,o.token)
            o.fresh_snapshot(snap)
            xy,extra = discard_binding(self.audit,before,o.record['target'],board,view,request,reply,raw,self.frame,
                                     continuation=o.mode=='continuation')
            name,method = self.action,'computer.click'
        elif self.action=='select':
            qt = before['qt']['selection'] if chain else before['qt']
            xy = initial(self.audit,o.record['target'],hwnd,board,qt,view,request,reply,raw,chain=chain)
            extra = dict(x=xy[0],y=xy[1])
            name,method = 'select','computer.click'
        elif self.action=='commit':
            from p2_commit import commit_binding
            xy,extra = commit_binding(self.audit,before,o.record['target'],board,view,request,reply,raw,chain=chain)
            name,method = 'commit','computer.click'
        else:
            from p2_keys import check_read
            check_read(self.audit,self.phase,before,o.record['target'],board,view,request,reply,raw,self.frame,
                       values=chain or o.mode=='values',chain=chain)
            xy,extra,method = binding(self.action,snap,before['qt'])
            name = self.action+'-key'
        if chain or o.mode=='values':
            o.fresh_snapshot(snap)
            o.field_ids = check_continuity(o.field_ids,snap,before['qt'])
            if o.previous:
                stable(self.audit,o.previous,before)
        self.mark('checked')
        thread = before['threads'][0]
        proof = grant(self.action,snap['snapshotId'],o.ident,hwnd,xy,thread,start,o.stamp)
        self.files['action.args'] = arguments(self.action,o.proc.pid,hwnd,xy)
        guard = dict(common,phase=name,frame=self.frame+1,**extra)
        save(self.trace/(name+'.guard'),guard)
        final = self.data['final'] = self.guard(self.phase)
        stable(self.audit,before,after,final)
        self.left()
        need(o.api.inspect(sender)=={k:v for k,v in self.data['processes']['action'].items() if k!='argv'},
             '动作 CLI 原进程变化')
        if o.mode in ('continuation','finish','transition'):
            check_review(o,self.frame)
            need(tick()+o.hz//2<o.review[0]['deadline'],'实读意见剩余不足一个动作预算')
        self.mark('armed')
        save(o.root/(name+'.once'),proof)
        need(input_stamp()==o.stamp and o.native.foreground()==hwnd and o.native.focus(hwnd)==hwnd
             and not o.observer.failure and o.proc.poll() is None,'发布前焦点、目标或输入变化')
        self.left()
        self.mark('action_publish')
        publish(sender,self.files['action.args'])
        self.receive(sender,'action')
        req,res,out = self.read_reply('action',self.frame+1,method)
        issued = int((self.trace/(name+'.qpc')).read_bytes())
        budget(start,issued,o.hz)
        need((o.root/(name+'.used')).read_bytes()==proof and self.audit.read(self.trace/(name+'.sent'))==guard,
             '许可或实际发送阶段变化')
        self.data['issued'] = issued
        if chain or o.mode in ('discard','continuation','finish','transition'):
            o.fresh_snapshot(res['snapshot'])
        if o.mode in ('finish','transition'):
            if o.mode=='transition':
                from p2_transition import transition_frame as finish_frame
            else:
                from p2_finish import finish_frame
            finish_frame(self.audit,snap,req,res,out,o.ready['runtimeId'],self.frame+1,self.trace,issued)
        elif o.mode in ('discard','continuation'):
            from p2_discard import check_frame
            check_frame(self.audit,snap,req,res,out,o.ready['runtimeId'],self.frame+1,self.trace,issued,
                        continuation=o.mode=='continuation')
        if self.action=='commit':
            from p2_commit import check_commit_frame,check_pair
            check_commit_frame(self.audit,snap,before['qt'],req,res,out,o.ready['runtimeId'],self.frame+1)
            check_pair(self.audit,self.trace,snap,req,res,issued)
        next_phase = following(o.mode,self.action)
        if o.mode=='transition' and self.action=='discard-original':
            # 即使转焦被拒绝也保留原始观察，不把任何样本当作下一动作许可。
            self.data['transfer'] = []
            o.await_state(next_phase,transfer=self.data['transfer'])
        else:
            o.await_state(next_phase)
        state = self.data['post'] = self.guard(next_phase,post=True)
        if o.mode=='transition':
            from p2_transition import check_change
            check_change(self.audit,self.action,before,state)
        elif o.mode=='finish':
            from p2_finish import check_transition as finish_transition
            finish_transition(self.audit,self.action,before,state)
        elif self.action in ('commit',*DISCARDS):
            need(state['stamp']==before['stamp'] and state['qt']['other']==before['qt']['other'] and
                 state['qt']['main']==before['qt']['main'],'提交后窗口身份或输入变化')
        elif self.action=='select':
            a,b = before['qt'],state['qt']
            receipt(self.audit,snap,xy,req,res,out,o.ready['runtimeId'],
                    a['selection'] if chain else a,b['selection'] if chain else b,chain=chain)
        elif chain or o.mode=='values':
            if not chain:
                o.fresh_snapshot(res['snapshot'])
            check_transition(self.audit,self.action,snap,req,res,out,o.ready['runtimeId'],before,state,self.frame+1,chain=chain)
        else:
            from p2_keys import check_key_receipt
            check_key_receipt(self.audit,self.action,snap,req,res,out,o.ready['runtimeId'],before,state,self.frame+1)
        if chain or o.mode in ('values','discard','continuation','finish','transition'):
            o.previous = state
        o.stamp = state['stamp']
        self.mark('post')
        if o.mode in ('discard','continuation','finish','transition'):
            if o.mode=='transition':
                from p2_transition import check_step
            elif o.mode=='finish':
                from p2_finish import check_step
            else:
                from p2_discard import check_step
            records = self.audit.marks(o.log.read_bytes().rsplit(b'\n',1)[0]+b'\n')
            check_step(self.audit,records,self.data,self.trace)
        if chain and self.action!='commit':
            from p2_chain import check_cause
            # 只取已写完的行；全量日志及完整尾行在退出后另核。
            records = self.audit.marks(o.log.read_bytes().rsplit(b'\n',1)[0]+b'\n')
            check_cause(self.data,records)
        print(self.phase,'双读核验毫秒',(self.marks['checked']-start)*1000/o.hz,'发出前毫秒',(issued-start)*1000/o.hz,flush=True)


def stable(audit,before,*others):
    def fixed(s):
        omit = ('ms','qpc') if s['qt'].get('mode') in ('external-commit','external-chain','external-discard','external-finish','external-transition','external-late') else ('ms',)
        qt = {k:v for k,v in s['qt'].items() if k not in omit}
        if qt.get('mode')=='external-chain' and 'selection' in qt:
            qt['selection'] = {k:v for k,v in qt['selection'].items() if k!='ms'}
        return dict(s,qt=qt)
    last = before['qt']['ms']
    for item in others:
        need(audit.eq(fixed(before),fixed(item)) and item['qt']['ms']>=last,'双读期间业务或守卫变化')
        last = item['qt']['ms']
