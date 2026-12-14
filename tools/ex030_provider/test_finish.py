"""外部收尾离线反例。只在内存中构造控制窗，原放弃框记录只读，不消费许可。"""
from copy import deepcopy
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from continuation_review import CONTROL_JUDGMENT,JUDGMENT,accept_image,judgment_for
from p2_finish import (BUTTON,CONTROL,FINISH,LAYOUT,PROCEED,ROUTE,STATUS,TITLE,check_guard,
                       check_log,check_previous,check_transition,control_button,control_view,finish_binding,
                       finish_frame,finish_image,finish_sequence)
from p2_live import frame_count,phases
from p2_plan import BASE,ROOT,load_checks
from p2_port import arguments,following,grant

OLD = 'ex030-000294b37a7c4db48dd83069c97a8fd2'
LIVE = 'ex030-ac9bd416d3d64b1cb0e3988cabce76e9'


class Finish(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audit = load_checks()[0]
        cls.target = cls.audit.read(BASE/OLD/'route.json')['target']

    def setUp(self):
        item = self.audit.read(BASE/OLD/'exit.json')
        self.modal,self.closed = item['before'],item['post']
        control = dict(self.modal['windows'][0],title=TITLE,hwnd=99001)
        self.modal['windows'].insert(1,control)
        self.modal['threads'].append(self.modal['qt']['thread'])
        for s in (self.modal,self.closed):
            visible = s is self.modal
            s.update(control_exists=visible,visible=sorted(w['hwnd'] for w in s['windows']))
            q = s['qt']
            q.update(mode='external-finish',state=q['phase'],reason='',outerCalls=0,innerCalls=0,
                     innerResult=None,outerResult=None,firstOther='0',lifetime=1,control='99001',
                     controlCurrent='99001' if visible else '0',controlGone=not visible,controlVisible=visible,
                     finishPressed=1,finishReleased=1,finishClicked=1,drained=True)
        self.start = deepcopy(self.modal)
        s = self.start
        s.update(hwnd=99001,windows=s['windows'][:2],threads=s['threads'][:2],dialog_exists=False)
        for w in s['windows']:
            w['enabled'] = True
        s['visible'] = sorted(w['hwnd'] for w in s['windows'])
        q = s['qt']
        q.update(phase='control',state='verified',other='0',secondOther='0',modal=False,front='control',local='control',
                 lifetime=0,finishPressed=0,finishReleased=0,finishClicked=0,drained=False,closeCalls=0,title='',
                 default='none',escape='none',focus='finish',cancelDefault=False,qpc=q['qpc']-10000,ms=q['ms']-1)

    def test_operator_start_without_approval(self):
        import image_wait
        # 错摘要、旧计划、自批均不能启动外层，也不能污染旧槽。
        with patch.object(image_wait.sp,'Popen') as launch:
            with self.assertRaises(ValueError):
                image_wait.launch(OLD,'0'*64,'finish',worker=False)
            with patch.object(image_wait,'load',return_value=dict(owner='me',issued=1)), \
                 patch.object(image_wait,'fresh'),patch.dict(image_wait.os.environ,
                    PI_PROVIDER='cyxbmw',PI_SESSION_ID='me',PI_MODEL='gpt-6.2-sol',PI_REASONING_LEVEL='high'):
                for worker in (False,True):
                    with self.assertRaises(ValueError):
                        image_wait.launch('offline','0'*64,'finish',worker=worker)
            launch.assert_not_called()

    def test_route(self):
        self.assertEqual(ROUTE,phases('finish'))
        self.assertEqual(finish_sequence(ROUTE),[('finish','control-image',2),('finish','business',3),
                                                ('discard-exit','exit-image',5),('discard-exit','exit',6)])
        self.assertEqual(frame_count('finish'),7)
        self.assertEqual(following('finish','finish'),'exit')
        self.assertEqual(following('finish','discard-exit'),'closed')
        with self.assertRaises(KeyError):
            following('finish','discard-original')
        self.assertEqual(grant('finish','new',dict(pid=9,birth=5),45,(10,22),13,3,4),b'finish:new:9:5:45:10:22:13:3:4')
        self.assertEqual(json.loads(arguments('finish',9,45,(10,22)))[8:12],
                         ['--no-screenshot','--json','--full-tree','--element-index'])
        with self.assertRaises(ValueError):
            arguments('finish',9,45,(10,22),image=True)

    def test_guards(self):
        for name,state in [('business',self.start),('exit',self.modal),('closed',self.closed)]:
            check_guard(self.audit,name,state,self.target)
        for stage,state in [('business',self.start),('exit',self.modal),('closed',self.closed)]:
            for field,bad in [('innerCalls',1),('outerResult',False),('undo',False),('pending',True),('revision',4),
                              ('focus','canvas'),('control',state['qt']['main']),('finishClicked',2),('thread',0)]:
                with self.subTest(stage=stage,field=field),patch.dict(state['qt'],{field:bad}),self.assertRaises(ValueError):
                    check_guard(self.audit,stage,state,self.target)
        for stage,s in [('business',self.start),('exit',self.modal)]:
            for changes in [dict(owner=s['windows'][0]['hwnd']),dict(enabled=stage=='exit'),dict(visible=False)]:
                with patch.dict(s['windows'][1],changes),self.assertRaises(ValueError):
                    check_guard(self.audit,stage,s,self.target)
            with patch.dict(s,visible=s['visible']+[17]),self.assertRaises(ValueError):
                check_guard(self.audit,stage,s,self.target)
        with patch.dict(self.modal['windows'][2],owner=99001),self.assertRaises(ValueError):
            check_guard(self.audit,'exit',self.modal,self.target)

    def test_order(self):
        a = self.audit
        check_previous(a,None,self.start)
        check_transition(a,'finish',self.start,self.modal)
        check_previous(a,self.modal,self.modal)
        check_transition(a,'discard-exit',self.modal,self.closed)
        for wrong in [(None,self.modal),(self.modal,self.start),(self.start,self.modal)]:
            with self.assertRaises(ValueError):
                check_previous(a,*wrong)
        for key,bad in [('other','0'),('main','1'),('control','23'),('thread',34)]:
            with patch.dict(self.modal['qt'],{key:bad}),self.assertRaises(ValueError):
                check_transition(a,'finish',self.start,self.modal)
        with self.assertRaises(ValueError):
            check_transition(a,'finish',self.start,self.closed)

    def test_distinct_reads(self):
        self.assertEqual(judgment_for('control-image'),CONTROL_JUDGMENT)
        self.assertEqual(judgment_for('exit-image'),JUDGMENT)
        self.assertNotEqual(CONTROL_JUDGMENT,JUDGMENT)
        history = []
        for frame,phase,state in [(2,'control-image',self.start),(5,'exit-image',self.modal)]:
            r = dict(frame=frame,phase=phase,run='offline',plan='fixed',expected=None,session='pi',journal='one',
                     pid=9,birth=10,hwnd=state['hwnd'],qpc=frame,path=phase,rpc=phase,snapshot=phase)
            ack = dict(request=r,evidence=dict(call_id=phase,result_id=phase),qpc=frame+1,length=frame)
            if history:
                with patch.dict(r,hwnd=99001),self.assertRaises(ValueError):
                    accept_image(history,ack,finish=True)
            with self.assertRaises(ValueError):
                accept_image(history,ack)
            accept_image(history,ack,finish=True)
        with self.assertRaises(ValueError):
            accept_image(history,ack,finish=True)

    def test_causal_chain(self):
        # 显式构造时序模型，检验点击先于关窗、回执先于释放；此处不生成现场证据。
        with TemporaryDirectory(dir=BASE) as tmp:
            folder = Path(tmp)
            rows = []
            def event(s,label,**extra):
                qpc = 100000*(1+len(rows))
                row = dict(s['qt'],event=label,qpc=qpc,ms=qpc//10000,ready=label in ('ready','verified','end'))
                row.update(extra)
                rows.append(row)
                return row
            def item(i,a,b,pressed):
                action,stage,n = ROUTE[i]
                data = dict(action=action,phase=stage,frame=n,before=a,after=a,final=a,post=b,
                            issued=pressed-50,marks=dict(post=b['qt']['qpc']+100),
                            action_qpc=dict(provider_sent=pressed-60,provider_received=pressed+90))
                (folder/(stage+'.json')).write_text(json.dumps(data))
                (folder/(action+'.observe')).write_text(f'{pressed+10},{pressed+40}')
            s,e,c = self.start,self.modal,self.closed
            event(s,'prepared',state='preparing')
            s['qt'] = event(s,'ready')
            press = event(s,'finish-pressed',finishPressed=1)
            event(s,'finish-released',finishPressed=1,finishReleased=1)
            clicked = event(s,'finish-clicked',finishPressed=1,finishReleased=1,finishClicked=1)
            stop = event(s,'stop',finishPressed=1,finishReleased=1,finishClicked=1,reason='user-stop')
            close = event(e,'close-start',other='0',modal=False)
            shown = event(e,'shown')
            e['qt'] = event(e,'ready')
            second = event(e,'pressed',pressed=1,down=True)
            event(e,'released',pressed=1,released=1)
            event(e,'finished',choice='discard')
            event(e,'clicked',choice='discard')
            event(e,'destroyed',destroyed=1,gone=True)
            event(e,'close-result',closeResult=True,mainVisible=False)
            event(e,'control-close-start',mainVisible=False)
            done = event(e,'control-close-result',mainVisible=False,controlVisible=False)
            c['qt'] = event(c,'verified')
            event(c,'end',phase='end',qpc=c['qt']['qpc']+41000000,ms=c['qt']['ms']+4100)
            item(0,s,e,press['qpc'])
            item(1,e,c,second['qpc'])
            def check():
                check_log(self.audit,rows,folder,folder)
            check()
            for row,bad in [(stop,dict(reason='window-close')),(clicked,dict(finishClicked=2)),
                            (press,dict(state='preparing')),(close,dict(drained=False)),(shown,dict(other='9')),
                            (second,dict(down=False)),(done,dict(controlVisible=True))]:
                with patch.dict(row,bad),self.assertRaises(ValueError):
                    check()
            # 不接受切回主窗后或超出按钮释放时点才拿到的回执。
            (folder/'finish.observe').write_text(f"{press['qpc']+10},{press['qpc']+100000}")
            with self.assertRaises(ValueError):
                check()

    def test_live_close_order(self):
        # 只改内存中的事件，不接触原始记录和窗口。
        slot = BASE/LIVE
        rows = self.audit.marks((slot/'qt.jsonl').read_bytes())
        def check():
            check_log(self.audit,rows,slot,ROOT/LIVE/'trace')
        check()
        for event,change in [('stop',dict(reason='window-close')),('close-start',dict(drained=False)),
                             ('finish-pressed',dict(focus='canvas')),('shown',dict(other='0')),
                             ('close-result',dict(mainVisible=True)),('control-close-start',dict(controlVisible=False))]:
            row, = [r for r in rows if r['event']==event]
            with self.subTest(event=event),patch.dict(row,change),self.assertRaises(ValueError):
                check()
        rows.append(rows[-1])
        with self.assertRaisesRegex(ValueError,'退出事件重复'):
            check()
        rows.pop()
        del rows[-2:-1]
        at = rows[-2]['qpc']
        with patch.dict(rows[-1],qpc=at,ms=at//10000),self.assertRaisesRegex(ValueError,'4100'):
            check()

    def test_live_control_tree(self):
        slot = BASE/LIVE
        target = self.audit.read(slot/'route.json')['target']
        before = self.audit.read(slot/'business.json')['before']
        view = self.audit.read(slot/'business.reader.raw')
        def check():
            check_guard(self.audit,'business',before,target)
            control_view(self.audit,view,target,before['hwnd'])
        check()
        with patch.dict(view,end=view['rows'][-2]['30000']),self.assertRaises(ValueError):
            check()
        with patch.dict(before['windows'][1],owner=before['windows'][0]['hwnd']),self.assertRaises(ValueError):
            check()
        with patch.dict(view['rows'][-2],**{'30010':True}),self.assertRaises(ValueError):
            check()

    def test_control_view(self):
        view = self.audit.read(BASE/OLD/'exit.reader.raw')
        rows = view['rows']
        view.update(stage='business',hwnd=99001,rows=[])
        for i,(depth,kind,key) in enumerate(LAYOUT):
            row = dict(rows[0],depth=depth)
            row.update({'30003':kind,'30011':key,'30000':'42:'+str(i),'30020':99001 if i==0 else None,
                        '30010':i!=9,'30008':i==10,'30005':TITLE,'30012':'QWidget'})
            if i>=7:
                row['30005'] = [TITLE,STATUS,PROCEED,FINISH][i-7]
                row['30012'] = 'QLabel' if i<9 else 'QPushButton'
            view['rows'].append(row)
        view.update(start='42:10',end='42:10')
        def check():
            control_view(self.audit,view,self.target,99001)
        check()
        for index,key,value in [(0,'30020',17),(8,'30005',''),(9,'30010',True),(9,'30008',True),
                                (10,'30031',False),(10,'30011','Close'),(10,'30022',True)]:
            with patch.dict(view['rows'][index],{key:value}),self.assertRaises(ValueError):
                check()
        with patch.dict(view,end='42:9'),self.assertRaises(ValueError):
            check()

    def test_exit_contract_replay(self):
        # 在内存中改为新帧号，核旧原图、双路树和回执的兼容性；不改原始文件。
        import finish_build as bridge
        a = self.audit
        slot,root = BASE/OLD,ROOT/OLD
        trace = root/'trace'
        def frame(index,n):
            return [dict(a.read(trace/f'{kind}-{index}.raw'),requestId=n) for kind in ('request','response')]
        with patch.object(bridge,'EXE',Path(self.target['image'])),patch.object(bridge,'SHA',self.target['sha256']):
            read = a.read(slot/'exit-image.cli.raw')
            view = a.read(slot/'exit-image.reader.raw')
            data = finish_image(a,root,self.target,self.modal,view,*frame(7,5),read,5)
            self.assertEqual(data,(slot/'exit-image.png').read_bytes())
            req,res = frame(8,6)
            view,raw = (a.read(slot/('exit.'+key+'.raw')) for key in ('reader','cli'))
            xy,extra = finish_binding(a,self.modal,self.target,slot/'A.PCB',view,req,res,raw,6)
            self.assertEqual(xy,(extra['element']['index'],int(self.modal['qt']['main'])))
            with self.assertRaises(ValueError):
                finish_binding(a,self.modal,self.target,slot/'A.PCB',view,req,res,raw,3)
        cli = a.read(slot/'exit.action.raw')
        click,receipt = frame(9,7)
        pair = dict(a.read(trace/'discard-exit-pair.json'),request=7)
        with TemporaryDirectory(dir=BASE) as tmp:
            folder = Path(tmp)
            (folder/'discard-exit-pair.json').write_text(json.dumps(pair))
            (folder/'discard-exit.observe').write_bytes((trace/'discard-exit.observe').read_bytes())
            def check():
                finish_frame(a,res['snapshot'],click,receipt,cli,cli['_meta']['runtimeId'],7,folder,pair['issued'])
            check()
            for entry,bad in [(receipt['snapshot'],dict(windowId=99001)),(click,dict(requestId=4)),
                              (click,dict(element=dict(click['element'],name=FINISH))),
                              (receipt['snapshot'],dict(snapshotId=res['snapshot']['snapshotId']))]:
                with patch.dict(entry,bad),self.assertRaises(ValueError):
                    check()

    def test_button(self):
        snap = self.audit.read(ROOT/OLD/'trace/response-6.raw')['snapshot']
        elems = snap['elements']
        snap.update(windowTitle=TITLE,elements=elems[:8]+[deepcopy(elems[6])]+elems[8:])
        elems[0].update(className='QWidget',automationId=CONTROL)
        probe,stop = snap['elements'][-2:]
        probe.update(name=PROCEED,automationId=BUTTON,isDisabled=True,index=9)
        probe['frame']['y'] -= 35
        stop.update(name=FINISH,automationId=BUTTON,index=10)
        self.assertIs(control_button(self.audit,snap),stop)
        for e,changes in [(stop,dict(actions=[])),(stop,dict(name=PROCEED)),(probe,dict(name=FINISH)),
                          (probe,dict(isDisabled=False)),(stop,dict(frame=probe['frame'])),(snap,dict(windowTitle=''))]:
            with patch.dict(e,changes),self.assertRaises(ValueError):
                control_button(self.audit,snap)
