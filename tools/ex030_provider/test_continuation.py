"""续行反例：只在临时槽合成回执，原实测树只读，绝不向运行时发送请求。"""
import base64
from copy import deepcopy
import json
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest
from types import SimpleNamespace
from unittest.mock import patch
import zlib

from continuation_review import IMAGES,JUDGMENT,accept_image,check_ack,proof
from p2_continuation import Observation,ROUTE,check_review,consumed,declaration,image_binding,observations,same_box
from p2_discard import check_guard,discard_binding
from p2_plan import BASE,ROOT,load_checks
from p2_port import arguments

OLD = 'ex030-5777ed996c484da2bc34d61ffb4ccd9a'
LIVE = 'ex030-000294b37a7c4db48dd83069c97a8fd2'


def png(w,h):
    def chunk(name,data):
        return struct.pack('>I',len(data))+name+data+struct.pack('>I',zlib.crc32(name+data))
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+
            chunk(b'IDAT',zlib.compress(bytes((3*w+1)*h)))+chunk(b'IEND',b''))


class Continuation(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audit = load_checks()[0]

    def setUp(self):
        folder = TemporaryDirectory(dir=BASE)
        self.addCleanup(folder.cleanup)
        self.slot = Path(folder.name)
        self.image = png(383,158)
        self.path = self.slot/'before-image.png'
        self.path.write_bytes(self.image)
        self.target = self.audit.read(BASE/OLD/'route.json')['target']
        self.request = dict(phase='before-image',path=self.path.as_posix(),session='offline',
                            sha256=self.audit.digest(self.image),qpc=1,deadline=20001,wall=1_000_000_000)
        self.journal = self.slot/'journal.jsonl'
        image = dict(type='image',mimeType='image/png',data=base64.b64encode(self.image).decode())
        call = dict(type='toolCall',id='call',name='read',arguments=dict(path=self.path.as_posix()))
        self.rows = [dict(type='session',id='offline'),dict(type='model_change',provider='cyxbmw',modelId='gpt-6.2-sol'),
                     dict(type='thinking_level_change',thinkingLevel='high'),
                     dict(type='message',id='a',timestamp='1970-01-01T00:00:01Z',message=dict(role='assistant',provider='cyxbmw',
                          model='gpt-6.2-sol',thinkingLevel='high',content=[call])),
                     dict(type='message',id='r',timestamp='1970-01-01T00:00:01.001Z',message=dict(role='toolResult',
                          toolCallId='call',toolName='read',isError=False,content=[image]))]

    def journal_bytes(self,rows):
        return b''.join(json.dumps(row).encode()+b'\n' for row in rows)

    def test_identical_images_distinct_reads(self):
        slot = BASE/LIVE
        history = []
        for phase in IMAGES.values():
            ack = self.audit.read(slot/(phase+'.ack.json'))
            req = self.audit.read(slot/(phase+'.request.json'))
            item = self.audit.read(slot/(phase+'.json'))
            check_ack(self.audit,req,ack,Path(req['journal']),item['marks']['received'])
            accept_image(history,ack)
        self.assertEqual(len({a['request']['sha256'] for a in history}),1)
        # 同一 PNG 摘要不能替代本阶段实际读图；把首图回执移给后两张必须拒绝。
        for current in history[1:]:
            req = current['request']
            with self.assertRaises(ValueError):
                check_ack(self.audit,req,dict(history[0],request=req),Path(req['journal']),current['qpc'])

    def test_reused_image_identity(self):
        first,second,last = [self.audit.read(BASE/LIVE/(p+'.ack.json')) for p in IMAGES.values()]
        for group,fields in [('request',('rpc','snapshot','path','hwnd')),('evidence',('call_id','result_id'))]:
            for field in fields:
                wrong = deepcopy(last)
                wrong[group][field] = first[group][field]
                with self.subTest(field=field),self.assertRaises(ValueError):
                    accept_image([first,second],wrong)
        for wrong in (dict(last,length=second['length']),dict(last,request=dict(last['request'],qpc=second['qpc'])),
                      dict(last,request=dict(last['request'],run='old')),second):
            with self.assertRaises(ValueError):
                accept_image([first,second],wrong)
        with self.assertRaises(ValueError):
            accept_image([first,second,last],last)

    def test_approval(self):
        data = self.journal_bytes(self.rows)
        self.journal.write_bytes(data+b'{"type":"custom"}\n')
        evidence = proof(self.request,self.journal,data)
        ack = dict(request=self.request,evidence=evidence,length=len(data),qpc=10002,wall=1001000100,judgment=JUDGMENT)
        def check(value):
            check_ack(self.audit,self.request,value,self.journal,20000)
        check(ack)
        for bad in [dict(judgment=''),dict(wall=9000000000),dict(qpc=20001),dict(length=len(data)-1),
                    dict(request=dict(self.request,phase='after-image')),dict(evidence=dict(evidence,result_id='x'))]:
            with self.assertRaises(ValueError):
                check(dict(ack,**bad))
        self.path.write_bytes(b'')
        with self.assertRaises(ValueError):
            check(ack)

    def test_read_errors(self):
        for change in (lambda r:r[0].update(id='other'),lambda r:r[1].update(modelId='other'),
                       lambda r:r[2].update(thinkingLevel='low'),lambda r:r[3]['message'].update(model='other'),
                       lambda r:r[3]['message']['content'][0].update(name='codemode'),
                       lambda r:r[3]['message']['content'][0]['arguments'].update(path='old.png'),
                       lambda r:r[4]['message'].update(isError=True),lambda r:r[4]['message']['content'][0].update(data=''),
                       lambda r:r.append(r[-1]),lambda r:r.pop(),lambda r:r.reverse()):
            rows = deepcopy(self.rows)
            change(rows)
            with self.assertRaises(ValueError):
                proof(self.request,self.journal,self.journal_bytes(rows))

    def test_declaration(self):
        path = self.slot/'expected-continuation.json'
        obj = dict(pid=self.target['pid'],birth=str(self.target['birth']),scenario='p2-continuation',nonce='1'*32)
        token = json.dumps(obj).encode()
        path.write_bytes(token)
        self.assertEqual(declaration(self.audit,self.slot,self.target),token)
        for bad in [dict(pid=True),dict(birth=self.target['birth']),dict(scenario='H2'),dict(nonce=''),dict(extra=1)]:
            path.write_bytes(json.dumps(dict(obj,**bad)).encode())
            with self.assertRaises(ValueError):
                declaration(self.audit,self.slot,self.target)
        receipt = self.slot/'continuation-consumed.json'
        receipt.write_bytes(token)
        consumed(self.audit,self.slot,token)
        with self.assertRaises(ValueError):
            consumed(self.audit,self.slot,token+b' ')
        (self.slot/'continue.json').write_bytes(token)
        with self.assertRaises(ValueError):
            consumed(self.audit,self.slot,token)

    def test_route(self):
        self.assertEqual([k for _,k,_ in observations(ROUTE)],
                         ['before-image','authorize','after-image','business','exit-image','exit'])
        self.assertNotIn(b'--no-screenshot',arguments(None,12,34,image=True))
        with self.assertRaises(ValueError):
            arguments('discard-original',12,34,(1,2),image=True)

    def test_review_expires(self):
        owner = SimpleNamespace(mode='continuation',review=(self.request,{self.path:self.request['sha256']}))
        with patch('p2_continuation.tick',return_value=self.request['deadline']-1):
            check_review(owner,3)
            for frame in (5,8):
                with self.assertRaises(ValueError):
                    check_review(owner,frame)
            self.path.write_bytes(b'changed')
            with self.assertRaises(ValueError):
                check_review(owner,3)
        self.path.write_bytes(self.image)
        with patch('p2_continuation.tick',return_value=self.request['deadline']),self.assertRaises(ValueError):
            check_review(owner,3)

    def test_no_retry_even_when_renamed(self):
        a = self.audit
        state = a.read(BASE/OLD/'business.json')['before']
        stamp = state['stamp']
        owner = SimpleNamespace(mode='continuation',slot=self.slot,root=self.slot,audit=a,hz=10000000,stamp=stamp,record={'target':self.target},
                                review=(dict(self.request,deadline=10**18),{self.path:self.request['sha256']}))
        obj = dict(pid=self.target['pid'],birth=str(self.target['birth']),scenario='p2-continuation',nonce='1'*32)
        token = json.dumps(obj).encode()
        (self.slot/'expected-continuation.json').write_bytes(token)
        obs = Observation(owner,3)
        obs.data.update(final=state,before=state)
        def publish():
            obs.authorize(token,1)
        with patch.object(obs,'guard',return_value=state),patch('p2_continuation.input_stamp',return_value=stamp), \
             patch('p2_port.tick',side_effect=[4999999,5000001]):
            with self.assertRaisesRegex(ValueError,'500 ms'):
                publish()
            self.assertEqual((self.slot/'continue.json').read_bytes(),token)
            # 改名后超时必须留为未知；同代再次发布必拒绝。
            with self.assertRaisesRegex(ValueError,'禁止重发'):
                publish()
        (self.slot/'continue.json').unlink()
        obs = Observation(owner,3)
        obs.data.update(final=state,before=state)
        with patch.object(obs,'guard',return_value=state),patch('p2_continuation.input_stamp',return_value=stamp), \
             patch('p2_port.tick',return_value=5000001):
            with self.assertRaisesRegex(ValueError,'500 ms'):
                publish()
        self.assertFalse((self.slot/'continue.json').exists())

    def test_event_order(self):
        from p2_discard import check_step
        a = self.audit
        old = BASE/OLD
        item = dict(a.read(old/'business.json'),frame=5)
        logs = a.marks((old/'qt.jsonl').read_bytes())
        shown = next(r for r in logs if r['event']=='shown')
        start = logs.index(shown)+1
        waiting = dict(shown,event='await-continuation')
        used = dict(shown,event='continuation-consumed')
        def check(*rows):
            check_step(a,logs[:start]+list(rows)+logs[start:],item,ROOT/OLD/'trace')
        check(waiting,waiting,used)
        for bad in [(),(used,),(waiting,),(used,waiting),(waiting,used,used),
                    (waiting,dict(used,innerCalls=1)),(waiting,dict(used,focus='discard')),
                    (dict(waiting,ready=True),used),(waiting,dict(used,other='9'))]:
            with self.assertRaises(ValueError):
                check(*bad)

    def test_image_and_authorize(self):
        import continuation_build as bridge
        a = self.audit
        old = BASE/OLD
        trace = ROOT/OLD/'trace'
        cli = a.read(old/'business.cli.raw')
        view = a.read(old/'business.reader.raw')
        state = a.read(old/'business.json')['before']
        waiting = dict(state,qt=dict(state['qt'],event='await-continuation',ready=False,innerCalls=0,innerResult=None))
        same_box(a,waiting,state)
        with self.assertRaises(ValueError):
            same_box(a,waiting,dict(state,hwnd=1))
        with self.assertRaises(ValueError):
            check_guard(a,'business',state,self.target,waiting=True)
        request = a.read(trace/'request-2.raw')
        reply = a.read(trace/'response-2.raw')
        target = dict(self.target,image=str(bridge.EXE),sha256=bridge.SHA)
        discard_binding(a,waiting,target,old/'A.PCB',view,dict(request,requestId=3),dict(reply,requestId=3),cli,3,continuation=True)
        request.update(noScreenshot=False)
        file = self.slot/'tmp/orca-computer-use'/(cli['id']+'-screenshot.png')
        file.parent.mkdir(parents=True)
        file.write_bytes(self.image)
        shot = dict(path=str(file),dataOmitted=True,width=383,height=158,format='png',scale=1)
        cli['result'].update(screenshot=shot,screenshotStatus=dict(state='captured',metadata=dict(windowId=state['hwnd'])))
        reply['snapshot'].update(screenshotWidth=383,screenshotHeight=158,screenshotScale=1.0,screenshotFormat='png',
                                 screenshotBase64=base64.b64encode(self.image).decode())
        def check():
            self.assertEqual(image_binding(a,self.slot,target,waiting,view,request,reply,cli,2),self.image)
        check()
        for obj,key,bad in [(request,'noScreenshot',True),(request,'requestId',3),(shot,'format','jpeg'),
                            (shot,'path',str(self.path)),(shot,'scale',True),(shot,'height',159),
                            (cli['result']['screenshotStatus']['metadata'],'windowId',42),
                            (cli['result'],'action',{}),(reply['snapshot'],'screenshotBase64',''),
                            (reply['snapshot'],'screenshotError','失败'),(waiting['qt'],'innerCalls',1),
                            (view,'end','0'),(view['rows'][6],'30005',''),(reply['snapshot'],'snapshotId','old')]:
            with patch.dict(obj,{key:bad}),self.assertRaises(ValueError):
                check()
        file.write_bytes(self.image[:-1])
        with self.assertRaises(ValueError):
            check()
