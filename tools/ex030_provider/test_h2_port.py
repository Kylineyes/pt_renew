"""以隔离临时槽实走第 8→9 帧协调代码。没有子进程、桌面 API 或可用的现场凭据。"""
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from h2_candidate import parse, read
from h2_channel import FRAMES
from h2_dual import BUNDLE, HZ
from h2_entry_check import compact, reader_cmd
from h2_port import Stage
from h2_receipt import Ledger
from p2_plan import BASE
from read_main import load_checks
from test_h2_channel import MOVE
import test_h2_entry


class PortTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audit=load_checks()[0]
        cls.fixture=test_h2_entry.Entry()
        cls.fixture.audit=cls.audit
        cls.fixture.build={'artifacts':{'ex030-host.exe':[781312,'a'*64]}}

    def run_pair(self,path,*,bad=None):
        stage,d=self.fixture.model(8)
        root=path/'runtime'
        trace=root/'trace'
        trace.mkdir(parents=True)
        (trace/'provider.stderr').write_bytes(b'')
        old=BASE/MOVE.parent.name
        (path/'A.PCB').write_bytes(read(old/'A.PCB'))
        m=stage['marks']
        target=d['target']
        rpc,sent=[parse(read(MOVE/f'{name}-8.json')) for name in ('rpc','sent')]
        ledger=Ledger(self.audit,target,d['runtime'],rpc['runtimePid'],sent['providerPid'],sent['sidecarPid'])
        h=stage['before']['hwnd']
        main=int(stage['before']['qt']['main'])
        for n in range(1,8):
            req=parse(read(MOVE/f'request-{n}.raw'))
            sid=None if n==1 else parse(read(MOVE/f'response-{n}.raw'))['snapshot']['snapshotId']
            guard={} if n==1 else dict(parse(read(MOVE/(FRAMES[n-1].label+'.sent'))),birth=str(target['birth']),main=main,control=0)
            cli=dict(id=parse(read(MOVE/f'rpc-{n}.json'))['cliId'],ok=True,_meta=dict(runtimeId=d['runtime']),
                     result=dict(snapshot=dict(id=sid)))
            extra={k:req[k] for k in ('x','y','key') if k in req}
            ledger.accept(n,req,guard,*[parse(read(MOVE/f'{key}-{n}.json')) for key in ('rpc','sent','received')],
                          cli,snapshot=sid,extra=extra or None)
        stage['post']['qt'].update(modal=str(h),popup='0')
        before=stage['before']
        q=before['qt']
        procs=stage['processes']
        for k in ('cli','reader','action'):
            argv=list(map(str,reader_cmd('x'))) if k=='reader' else [str(root/'bin/orca.exe'),'--p2-once']
            procs[k].update(argv=argv,image=argv[0])
        for i,(key,at) in enumerate([('before',m['guard']),('after',m['joined']+1),('final',m['checked']+1)]):
            row=stage[key]
            row.update(observed=at,visible=sorted([main,h]),dpi=[96,96],front=h,focus=h,active=h,after_front=h)
            row['qt']=dict(q,seq=i+1,kind='sample',begin=str(at-2),qpc=str(at-1),control='0',local=str(h),
                           front=str(h),popup='0',modal=str(h),enabled=True,dpi=1,mouse=2,keys=4,changes=2,revision=2,
                           matches=True,pending=0,focus='x',button='',dialog='moveTrackDialog',defaultCancel=False,
                           empty=False,overlap=1)
        if bad=='focus':
            stage['final']['qt']['focus']='other'
        ctx=SimpleNamespace(audit=self.audit,target=target,slot=path,root=root,start=m['start']-HZ,thread=q['thread'],
                            deadline=lambda n:m['start']+100*HZ,runtime=d['runtime'],build=d['build'])
        owner=SimpleNamespace(audit=self.audit,slot=path,root=root,stamp=before['stamp'],server=SimpleNamespace(stderr=None),
            api=SimpleNamespace(inspect=lambda obj:{k:v for k,v in procs[obj].items() if k!='argv'}),
            native=SimpleNamespace(foreground=lambda:h,focus=lambda _:h),observer=SimpleNamespace(failure=False))
        flow=SimpleNamespace(ctx=ctx,owner=owner,ledger=ledger,issued={},state='running',admitted=True,
            handles=dict(main=str(main),move=str(h)),times={},ids={},last=None,reviews=SimpleNamespace(pending=None),
            wait_ready=lambda n:self.assertEqual(n,10),state_for=lambda n:stage['post'])
        step=Stage(flow,8)
        step.data['processes']=procs
        def warm(k):
            step.files[k+'.ready']=read(old/('x.'+k+'.ready'))
            step.marks[k+'_ready']=m[k+'_ready']
            return k
        def mark(k):
            step.marks[k]=m[k]
            return m[k]
        calls=[]
        def send(k,blob):
            calls.append(k)
            self.assertEqual(blob,read(old/('x.'+k+'.args')))
            if k=='reader':
                return
            n=8 if k=='cli' else 9
            label=FRAMES[n-1].label
            (trace/(label+'.sent')).write_bytes(read(trace/(label+'.guard')))
            for name in ('rpc','sent','received'):
                key=f'{name}-{n}.json'
                (trace/key).write_bytes(read(MOVE/key))
            (trace/f'request-{n}.raw').write_bytes(read(MOVE/f'request-{n}.raw'))
            if n==8:
                reply=d['reply']
            else:
                proof=read(root/'set-x-key.once')
                self.assertEqual(proof,read(MOVE.parent/'set-x-key.used'))
                (root/'set-x-key.once').rename(root/'set-x-key.used')
                at=stage['issued'] if bad!='late' else m['start']+HZ//2
                (trace/'set-x-key.qpc').write_bytes(str(at).encode())
                reply=parse(read(MOVE/'response-9.raw'))
                reply['snapshot']['app'].update(name=BUNDLE,bundleId=BUNDLE,bundleIdentifier=BUNDLE)
            (trace/f'response-{n}.raw').write_bytes(compact(reply))
        def receive(proc,key):
            self.assertEqual(proc,key)
            raw=read(old/('x.'+key+'.raw'))
            if key=='cli':
                raw=compact(d['cli'])
            if key=='action':
                raw=parse(raw)
                tree=raw['result']['snapshot']
                tree['app'].update(name=BUNDLE,bundleId=BUNDLE)
                tree['treeText']=tree['treeText'].replace('App=keys ', 'App='+BUNDLE+' ').replace('App: keys.','App: '+BUNDLE+'.')
                raw=compact(raw)
            step.files[key+'.raw']=raw
            step.files[key+'.stderr']=b'bad' if key==bad else b''
            for suffix in ('first','stdout_eof','stderr_eof','waited','complete'):
                mark(key+'_'+suffix)
        guards=iter([before,stage['after'],stage['final'],stage['final']])
        with patch.object(step,'warm_one',warm),patch.object(step,'mark',mark),patch.object(step,'receive',receive),\
             patch.object(step,'snapshot',lambda:next(guards)),patch('h2_port.tick',return_value=m['checked']),\
             patch('h2_port.publish',send),patch('h2_port.pending',return_value=b''),\
             patch('h2_port.input_stamp',return_value=owner.stamp),patch('h2_port.sp.Popen',side_effect=AssertionError):
            try:
                with step:
                    result=step.sample()
                    step.recheck()
                    step.dispatch(result)
                    with self.assertRaises(ValueError):
                        step.dispatch(result)
            finally:
                self.assertEqual(calls,['cli','reader']+([] if bad in ('reader','focus') else ['action']))
        self.assertEqual(ledger.next,10)
        self.assertEqual(flow.issued,{9:stage['issued']})
        self.assertEqual(read(path/'x.action.args'),read(old/'x.action.args'))

    def test_pair_and_send(self):
        with TemporaryDirectory(dir=BASE) as tmp:
            self.run_pair(Path(tmp))

    def test_faults(self):
        for case in ('reader','focus','late','action'):
            with self.subTest(case=case),TemporaryDirectory(dir=BASE) as tmp:
                reason={'reader':'原等待','action':'原等待','focus':'最后守卫','late':'500 ms'}[case]
                with self.assertRaisesRegex(ValueError,reason):
                    self.run_pair(Path(tmp),bad=case)
                self.assertTrue((Path(tmp)/'x.json').is_file())
