"""连续转场反例。只借用旧状态的字段形状，所有时序均为合成数据，不调用桌面。"""
from copy import deepcopy
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from continuation_review import TRANSITION_IMAGES,accept_image
from p2_continuation import Observation,declaration,observe
from p2_live import Owner,frame_count,phases
from p2_plan import BASE,ROOT,load_checks
from p2_port import following
from p2_transition import (MODE,ROUTE,check_change,check_guard,check_log,check_previous,
                           transition_binding,transition_frame,transition_image,transition_sequence)
from test_finish import LIVE,OLD


class Transition(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audit = load_checks()[0]
        cls.target = cls.audit.read(BASE/LIVE/'route.json')['target']

    def setUp(self):
        self.temp = TemporaryDirectory(dir=BASE)
        self.addCleanup(self.temp.cleanup)
        self.slot = Path(self.temp.name)
        self.control = self.audit.read(BASE/LIVE/'business.json')['before']
        old = self.audit.read(BASE/LIVE/'exit.json')
        self.exit,self.closed = old['before'],old['post']
        for s in (self.control,self.exit,self.closed):
            s['first_exists'] = False
            s['qt'].update(mode=MODE,firstOther='31337',outerCalls=1,innerCalls=1,innerResult=False,outerResult=False)
            if s is not self.control:
                s['qt']['lifetime'] = 2
        self.business = deepcopy(self.exit)
        self.business['windows'][-1]['hwnd'] = 31337
        self.business.update(first_exists=True,hwnd=31337,visible=sorted(w['hwnd'] for w in self.business['windows']))
        self.business['qt'].update(phase='business',state='business',other='31337',secondOther='0',lifetime=1,
                                   outerResult=None,closeCalls=0,finishPressed=0,finishReleased=0,finishClicked=0,drained=False)
        self.wait = deepcopy(self.business)
        self.wait['qt'].update(event='await-continuation',innerCalls=0,innerResult=None,ready=False)

    def test_route(self):
        self.assertEqual(frame_count('transition'),12)
        seq = transition_sequence(phases('transition'))
        self.assertEqual([n for _,_,n in seq],[2,3,4,5,7,8,10,11])
        self.assertEqual([following('transition',action) for action,_,_ in ROUTE],['control','exit','closed'])
        with self.assertRaises(ValueError):
            transition_sequence(phases('finish'))
        owner = SimpleNamespace(mode='transition',slot=self.slot,root=self.slot,audit=self.audit,
                                await_state=lambda phase:None)
        calls = []
        def run(step):
            calls.append((step.action,step.phase,step.frame,step.reader_phase))
        with patch.object(Observation,'run',run):
            for _,_,n in ROUTE:
                observe(owner,n)
        self.assertEqual([r[:3] for r in calls],[row for row in seq if row not in ROUTE])
        self.assertEqual([r[-1] for r in calls],['business']*3+['control','exit'])
        for n in TRANSITION_IMAGES:
            with self.assertRaises(ValueError):
                transition_binding(*([None]*8),n)

    def test_token(self):
        data = dict(scenario='p2-transition',pid=self.target['pid'],birth=str(self.target['birth']),nonce='a'*32)
        path = self.slot/'expected-continuation.json'
        path.write_bytes(json.dumps(data).encode())
        self.assertEqual(declaration(self.audit,self.slot,self.target,'transition'),path.read_bytes())
        with self.assertRaises(ValueError):
            declaration(self.audit,self.slot,self.target)
        for wrong in ('p2-continuation','H2'):
            path.write_bytes(json.dumps(dict(data,scenario=wrong)).encode())
            with self.assertRaises(ValueError):
                declaration(self.audit,self.slot,self.target,'transition')

    def test_image_reuse(self):
        history = []
        for (frame,phase),state in zip(TRANSITION_IMAGES.items(),[self.wait,self.business,self.control,self.exit]):
            r = dict(frame=frame,phase=phase,run='offline',plan='fixed',expected='token',session='pi',journal='one',
                     pid=9,birth=10,hwnd=state['hwnd'],qpc=frame,path=phase,rpc=phase,snapshot=phase)
            ack = dict(request=r,evidence=dict(call_id=phase,result_id=phase),qpc=frame+1,length=frame)
            if history:
                for k in ('rpc','path','snapshot','expected'):
                    with patch.dict(r,{k:'other' if k=='expected' else history[0]['request'][k]}),self.assertRaises(ValueError):
                        accept_image(history,ack,transition=True)
                with patch.dict(r,hwnd=self.control['hwnd'] if frame==4 else 31337),self.assertRaises(ValueError):
                    accept_image(history,ack,transition=True)
            accept_image(history,ack,transition=True)
        with self.assertRaises(ValueError):
            accept_image(history,ack,transition=True)

    def test_wrong_windows(self):
        for s in (self.wait,self.business,self.control,self.exit,self.closed):
            def guard():
                check_guard(self.audit,s['qt']['phase'],s,self.target,waiting=s is self.wait)
            guard()
            with patch.dict(s,first_exists=not s['first_exists']),self.assertRaises(ValueError):
                guard()
            for k,v in [('mode','external-finish'),('firstOther',s['qt']['main']),('secondOther','31337'),
                        ('revision',2),('innerCalls',2),('outerResult',True),('focus','canvas'),('finishClicked',2)]:
                with self.subTest(stage=s['qt']['phase'],field=k),patch.dict(s['qt'],{k:v}),self.assertRaises(ValueError):
                    guard()
        for k,v in [('front','main'),('local','main'),('state','preparing')]:
            with patch.dict(self.control['qt'],{k:v}),self.assertRaises(ValueError):
                check_guard(self.audit,'control',self.control,self.target)
        with patch.dict(self.exit['windows'][-1],owner=self.control['hwnd']),self.assertRaises(ValueError):
            check_guard(self.audit,'exit',self.exit,self.target)
        with self.assertRaises(ValueError):
            check_previous(self.audit,None,self.control)
        with self.assertRaises(ValueError):
            check_change(self.audit,'discard-original',self.business,self.exit)

    def model(self):
        rows = []
        b,c,e,h = self.business,self.control,self.exit,self.closed
        def add(state,event,**extra):
            stamp = (len(rows)+1)*100000
            row = dict(state['qt'],event=event,qpc=stamp,ms=stamp//10000,ready=event in ('ready','verified','end'))
            row.update(extra)
            rows.append(row)
            return row
        def step(i,start,end,pressed):
            action,phase,frame = ROUTE[i]
            q = pressed['qpc']
            data = dict(action=action,phase=phase,frame=frame,before=start,after=start,final=start,post=end,
                        issued=q-50,marks=dict(post=end['qt']['qpc']+100),
                        action_qpc=dict(provider_sent=q-60,provider_received=q+90))
            if i==0:
                at = end['qt']['qpc']
                handle = end['hwnd']
                data['transfer'] = [dict(qt=at,start=at+1,end=at+2,thread=end['qt']['thread'],ok=True,
                                         front=handle,active=handle,focus=handle,after=handle)]
            (self.slot/(phase+'.json')).write_text(json.dumps(data))
            (self.slot/(action+'.observe')).write_text(f'{q+10},{q+40}')
        add(c,'control-shown',main='0',phase='business',mainVisible=False)
        for name in ('main-shown','prepared','background','outer-read-start'):
            add(c,name,phase='business',innerCalls=0,outerCalls=int(name=='outer-read-start'),
                front='main',local='main',focus='canvas')
        add(self.wait,'shown')
        add(self.wait,'await-continuation')
        add(self.wait,'continuation-consumed')
        add(self.wait,'inner-read-start')
        add(b,'inner-read-result')
        b['qt'] = add(b,'ready')
        first = add(b,'pressed',down=True)
        add(b,'released')
        add(b,'finished',choice='discard')
        add(b,'clicked')
        add(b,'destroyed',destroyed=1,gone=True)
        add(b,'outer-read-result',outerResult=False)
        add(b,'verified',phase='retained',gone=True,pressed=1,released=1,clicked=1,finished=1,destroyed=1,
            choice='discard',outerResult=False,modal=False,front='control',local='control',focus='finish')
        c['qt'] = add(c,'ready')
        stop = add(c,'finish-pressed',finishPressed=1)
        add(c,'finish-released',finishPressed=1,finishReleased=1)
        add(c,'finish-clicked',finishPressed=1,finishReleased=1,finishClicked=1)
        add(c,'stop',finishPressed=1,finishReleased=1,finishClicked=1,reason='user-stop')
        add(e,'close-start',other='0',modal=False)
        add(e,'shown')
        e['qt'] = add(e,'ready')
        last = add(e,'pressed',down=True)
        add(e,'released')
        add(e,'finished',choice='discard')
        add(e,'clicked')
        add(e,'destroyed',destroyed=1,gone=True)
        add(e,'close-result',closeResult=True,mainVisible=False)
        add(e,'control-close-start',mainVisible=False)
        add(e,'control-close-result',mainVisible=False,controlVisible=False)
        h['qt'] = add(h,'verified')
        add(h,'end',phase='end',ms=h['qt']['ms']+4100,qpc=h['qt']['qpc']+41000000)
        step(0,b,c,first)
        step(1,c,e,stop)
        step(2,e,h,last)
        return rows

    def test_frame_contracts_separately(self):
        # 分别验证旧单窗结构，不把两份旧结果拼作成功记录，也不修改旧映像或证据。
        from p2_finish import TITLE
        a = self.audit
        business = a.read(BASE/OLD/'business.json')['before']
        panel = 31337
        business['qt'].update(mode=MODE,control=str(panel),controlVisible=True,controlCurrent=str(panel),
            controlGone=False,state='business',reason='',drained=False,finishPressed=0,finishReleased=0,finishClicked=0)
        business.update(control_exists=True,visible=sorted([panel]+[w['hwnd'] for w in business['windows']]))
        business['threads'].append(business['qt']['thread'])
        business['windows'].insert(1,dict(business['windows'][0],hwnd=panel,title=TITLE))
        waiting = deepcopy(business)
        waiting['qt'].update(event='await-continuation',ready=False,innerCalls=0,innerResult=None)
        cases = [(OLD,waiting,2,2,'before-image'),(OLD,waiting,3,3,'authorize'),(OLD,business,4,4,'after-image'),
                 (OLD,business,5,5,'business'),(LIVE,self.control,2,7,'control-image'),(LIVE,self.control,3,8,'business'),
                 (LIVE,self.exit,5,10,'exit-image'),(LIVE,self.exit,6,11,'exit')]
        for run,before,old,n,phase in cases:
            slot,root = BASE/run,ROOT/run
            trace = root/'trace'
            target = a.read(slot/'route.json')['target']
            view,cli = [a.read(slot/(phase+'.'+k+'.raw')) for k in ('reader','cli')]
            if before is self.control:
                view['stage'] = 'control'
            def frame(index,number):
                return [dict(a.read(trace/f'{k}-{index}.raw'),requestId=number) for k in ('request','response')]
            req,reply = frame(old,n)
            dummy = SimpleNamespace(EXE=Path(target['image']),SHA=target['sha256'])
            with self.subTest(frame=n),patch.dict('sys.modules',transition_build=dummy):
                if n in TRANSITION_IMAGES:
                    data = transition_image(a,root,target,before,view,req,reply,cli,n)
                    self.assertEqual(data,(slot/(phase+'.png')).read_bytes())
                    continue
                xy,extra = transition_binding(a,before,target,slot/'A.PCB',view,req,reply,cli,n)
                self.assertEqual(xy,(extra['element']['index'],int(before['qt']['main'])))
                if n==3:
                    continue
                label = {5:'discard-original',8:'finish',11:'discard-exit'}[n]
                pair = dict(a.read(trace/(label+'-pair.json')),request=n+1)
                (self.slot/(label+'-pair.json')).write_text(json.dumps(pair))
                (self.slot/(label+'.observe')).write_bytes((trace/(label+'.observe')).read_bytes())
                action = a.read(slot/(phase+'.action.raw'))
                click,res = frame(old+1,n+1)
                def check():
                    transition_frame(a,reply['snapshot'],click,res,action,action['_meta']['runtimeId'],n+1,
                                     self.slot,pair['issued'])
                check()
                with patch.dict(res['snapshot'],windowId=int(before['qt']['main'])),self.assertRaises(ValueError):
                    check()

    def test_timeout_preserves_observations(self):
        # 模拟前景留在主窗：只收集读数，不应触发控制窗读图或动作。
        from unittest.mock import Mock
        owner = Mock(mode='transition',stamp=42,audit=self.audit)
        q = self.business['qt']
        owner.proc.pid = q['pid']
        owner.proc.poll.return_value = None
        owner.observer.failure = None
        owner.latest.side_effect = [dict(q,phase='retained',ready=False,event='sample'),
                                    dict(q,phase='retained',ready=False,event='failed',valid=False)]
        user = owner.native.load.return_value
        user.GetForegroundWindow.return_value = int(q['main'])
        def sample(thread,buf):
            self.assertEqual(thread,q['thread'])
            buf._obj.active = buf._obj.focus = int(q['main'])
            return True
        user.GetGUIThreadInfo.side_effect = sample
        samples = []
        with (patch('read_main.input_stamp',return_value=42),patch('p2_live.time.sleep'),
              patch('p2_port.publish') as send,self.assertRaisesRegex(ValueError,'探针已拒绝')):
            Owner.await_state(owner,'control',transfer=samples)
        send.assert_not_called()
        self.assertEqual([s['focus'] for s in samples],[int(q['main'])]*2)

    def test_late_live_replay_only(self):
        from p2_plan import fresh,load
        from review_p2 import review
        name = 'ex030-05e22c47a13f4d549cc55381b48fc61a'
        sha = '59577438cd6430bfc95892246ee50694044881877b1c70a0bd0ff915d1f00fbb'
        permit = load('transition',name,sha,review=True)
        with self.assertRaises(ValueError):
            fresh(permit)
        result = review('transition',name,sha)
        self.assertFalse(result['dispatch_allowed'])
        self.assertEqual((result['children'],result['remaining']),(74,0))
        stages = result['stages']
        self.assertEqual([s.get('phase') or s.get('action') for s in stages],permit['actions'])
        self.assertEqual([s['read'] for s in stages if 'read' in s],
                         ['0a4511ca','587e9e5b','d15acaed','343795cf'])
        self.assertEqual(max(s.get('published_ms',0) for s in stages),496.6734)
        self.assertEqual([s['issue_ms'] for s in stages if 'issue_ms' in s],[223.0344,175.8355,172.3559])

    def test_live_rejection_is_not_a_pass(self):
        from review_transition_rejection import review_rejection
        result = review_rejection()
        self.assertFalse(result['passed'])
        self.assertFalse(result['dispatch_allowed'])
        self.assertEqual(result['focus']['win32_samples'],73)
        self.assertEqual(result['focus']['qt_samples'],38)
        self.assertEqual(len(result['stages']),4)

    def test_live_rejection_requires_both_observers(self):
        from review_transition_rejection import focus_rejection,RUN
        slot = BASE/RUN
        records = self.audit.marks((slot/'qt.jsonl').read_bytes())
        item = self.audit.read(slot/'business.json')
        def check():
            focus_rejection(self.audit,records,item,ROOT/RUN/'trace')
        main = int(records[-1]['main'])
        panel = int(records[-1]['control'])
        self.assertNotEqual(main,panel)
        for row,change in [(records[-1],dict(error='其他拒绝')),(records[-2],dict(focus='finish')),
                           (records[-4],dict(undo=False)),(records[-2],dict(closeCalls=1)),
                           (item['transfer'][5],dict(active=panel)),(item['transfer'][10],dict(ok=False)),
                           (item,dict(post=self.control)),(item,dict(transfer=item['transfer'][:-1]))]:
            with self.subTest(change=next(iter(change))),patch.dict(row,change),self.assertRaises(ValueError):
                check()

    def test_system_focus_witness(self):
        from p2_transition import check_transfer
        rows = self.model()
        item = self.audit.read(self.slot/'business.json')
        check_transfer(item,rows)
        for key in ('front','active','focus','after','thread','qt','start','ok'):
            with self.subTest(key=key),patch.dict(item['transfer'][0],{key:0}),self.assertRaises(ValueError):
                check_transfer(item,rows)

    def test_late_image_publication_deadline(self):
        for delta in (4999999,5000000):
            slot = self.slot/str(delta)
            slot.mkdir()
            owner = SimpleNamespace(mode='transition',slot=slot,root=slot,audit=self.audit,record={},hz=10000000)
            step = Observation(owner,2)
            step.marks['start'] = 100
            request = dict(path='模拟',deadline=10000000)
            with (patch('p2_continuation.image_request',return_value=request),
                  patch('p2_port.tick',side_effect=[200,300,100+delta]),
                  patch('p2_continuation.tick',return_value=request['deadline']),
                  patch('builtins.print'),self.assertRaisesRegex(ValueError,'500 ms' if delta==5000000 else '读图超时')):
                step.ask(b'test',{},b'')
            self.assertTrue((slot/'before-image.request.json').is_file())
            self.assertEqual((slot/'before-image.request.ready').exists(),delta<5000000)
            self.assertFalse((slot/'before-image.ack.json').exists())

    def test_late_plan_and_token(self):
        from p2_plan import plan
        from transition_build import LATE_EXE,LATE_SHA
        from p2_build import LATE
        permit = plan('transition','ex030-'+'1'*32,'test',1)
        self.assertEqual(permit['layout'],'late-control')
        self.assertEqual(permit['argv'],[str(LATE_EXE),'--external-late'])
        self.assertEqual(permit['reader'],str(LATE/'keys-read.exe'))
        target = dict(self.target,sha256=LATE_SHA,image=str(LATE_EXE))
        data = dict(scenario='p2-late',pid=target['pid'],birth=str(target['birth']),nonce='b'*32)
        path = self.slot/'expected-continuation.json'
        path.write_bytes(json.dumps(data).encode())
        self.assertEqual(declaration(self.audit,self.slot,target,'transition'),path.read_bytes())
        with self.assertRaises(ValueError):
            declaration(self.audit,self.slot,self.target,'transition')
        path.write_bytes(json.dumps(dict(data,scenario='p2-transition')).encode())
        with self.assertRaises(ValueError):
            declaration(self.audit,self.slot,target,'transition')

    def test_late_model(self):
        # 仅构造协议模型，验证每次实时检查及完整复核；不作为现场证据。
        from p2_transition import LATE_MODE,check_step
        for state in (self.control,self.exit,self.closed,self.business,self.wait):
            q = state['qt']
            q.update(mode=LATE_MODE,controlShows=1)
            if q['phase']=='business':
                state['visible'].remove(int(q['control']))
                state['windows'].pop(1)
                state['threads'].pop(1)
                state['control_exists'] = False
                q.update(controlShows=0,control='0',controlCurrent='0',controlVisible=False)
        rows = self.model()[1:]
        for q in rows:
            if q['phase']=='business':
                q.update(controlShows=0,control='0',controlCurrent='0',controlVisible=False)
                if q['event']=='background':
                    q['event']='main-only'
        idx = next(i for i,r in enumerate(rows) if r['phase']=='retained')
        rows[idx-1]['gone'] = True
        ready = rows[idx]
        ready.update(controlShows=1,control=self.control['qt']['control'],controlCurrent=self.control['qt']['control'],
                     controlVisible=True)
        def milestone(event,delay,**extra):
            stamp = ready['qpc']-delay
            return dict(ready,event=event,qpc=stamp,ms=stamp//10000,front='main',local='main',focus='canvas',**extra)
        checked = milestone('business-verified',40000,controlShows=0,control='0',controlCurrent='0',controlVisible=False)
        shown = milestone('control-shown',20000)
        rows[idx:idx] = [checked,shown]
        for _,stage,_ in ROUTE:
            item = self.audit.read(self.slot/(stage+'.json'))
            check_step(self.audit,rows[:rows.index(item['post']['qt'])+1],item,self.slot)
        def check():
            check_log(self.audit,rows,self.slot,self.slot)
        check()
        from p2_transition import check_transfer
        item = self.audit.read(self.slot/'business.json')
        deadline = next(q['qpc'] for q in rows if q['event']=='destroyed')+15_000_000
        with patch.dict(item['marks'],post=deadline),patch.dict(item['transfer'][0],end=deadline),self.assertRaisesRegex(ValueError,'1500 ms'):
            check_transfer(item,rows)
        for row,change in [(rows[0],dict(controlCurrent='7')),(checked,dict(controlVisible=True)),
                           (checked,dict(undo=False)),(checked,dict(controlShows=1)),(checked,dict(event='sample')),
                           (shown,dict(control='7')),(shown,dict(controlShows=2)),(shown,dict(event='sample')),
                           (ready,dict(focus='canvas')),(rows[-1],dict(controlShows=0))]:
            with self.subTest(change=change),patch.dict(row,change),self.assertRaises(ValueError):
                check()
        for state,change in [(self.business,dict(control_exists=True)),(self.wait['qt'],dict(control='7')),
                             (self.business['qt'],dict(controlShows=1)),(self.business,dict(visible=[7]))]:
            with self.subTest(change=change),patch.dict(state,change),self.assertRaises(ValueError):
                check_guard(self.audit,'business',self.wait if state is self.wait['qt'] else self.business,
                            self.target,waiting=state is self.wait['qt'])

    def test_full_model(self):
        rows = self.model()
        def check():
            check_log(self.audit,rows,self.slot,self.slot)
        check()
        for name,bad in [('background',dict(front='control')),('verified',dict(local='main')),
                         ('inner-read-result',dict(innerResult=True)),('outer-read-result',dict(outerResult=True)),
                         ('stop',dict(reason='timeout')),('close-start',dict(drained=False)),
                         ('control-close-result',dict(controlVisible=True)),('end',dict(lifetime=1))]:
            row = next(r for r in rows if r['event']==name)
            with self.subTest(event=name),patch.dict(row,bad),self.assertRaises(ValueError):
                check()
        for name in ('control-shown','background','continuation-consumed','verified','stop','finish-pressed','destroyed'):
            i = next(i for i,r in enumerate(rows) if r['event']==name)
            with self.subTest(event=name),self.assertRaises(ValueError):
                check_log(self.audit,rows[:i]+rows[i+1:],self.slot,self.slot)
        from p2_transition import check_handover
        first = next(r for r in rows if r['event']=='destroyed')
        found = next(r for r in rows if r['phase']=='retained')
        with (patch.dict(first,qpc=1),patch.dict(found,qpc=15000001),patch.dict(self.control['qt'],qpc=16000000),
              self.assertRaisesRegex(ValueError,'1500 ms')):
            check_handover(self.audit,rows,self.control)
        (self.slot/'discard-original.observe').write_text('1,2')
        with self.assertRaises(ValueError):
            check()


if __name__=='__main__':
    unittest.main()
