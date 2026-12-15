"""只读复核入口及独立读数；树结构测试用内存变体，不是一次实际 H2 运行。"""
import unittest
from copy import deepcopy

from h2_candidate import QT, identity, parse, pinned, read, sha
from h2_timeline import ORDER, check_events, check_input
from h2_receipt import Ledger, receipt
from h2_sample import pair, check_windows
from h2_late_offline import EVIDENCE, EXPECTED, rows
from h2_channel import FRAMES, IMAGES
from h2_dual import BUNDLE, HZ, READS, budget, check_pulse, compare, phase
from h2_entry_build import CHECK, LIVE, ROUTE, verify
from h2_entry_check import BASE, CASES, OUT, PIN, VERSION, compact, reader_cmd, review
from p2_check import point
from read_main import load_checks
from test_h2_channel import BASE as P2, MOVE, LATE, BIRTH, samples


class Entry(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.build=verify(VERSION,PIN)
        cls.audit=load_checks()[0]

    def test_frozen(self):
        files=sorted([p for p in BASE.glob('check-*/*') if p.parent.name in CHECKS]+[BASE/'readers.json'])
        self.assertEqual(len(files),76)
        self.assertEqual(sha(compact({p.relative_to(BASE).as_posix():identity(read(p)) for p in files})),
                         '380e94db831332087f19ea100d5b2f1b042ff84102be297cfc6a3b749bb93710')
        self.assertNotEqual(self.build['artifacts'][LIVE],self.build['artifacts'][CHECK])
        self.assertIs(self.build['dispatch_allowed'],False)
        results=[review(name,self.build) for name in CHECKS]
        self.assertEqual({r['case']:r['waits'] for r in results},{k:[v,v] for k,v in CASES.items()})

    def test_measured_pulse(self):
        root=BASE/'pulse1'
        link=parse(pinned(root/'binding.json','c5541b969059e88cbcf8f740740e20b4ff867d1d2bf03ab9ab7fee676b979ed7'))
        self.assertEqual(link['observer'],self.build['artifacts']['H2EntryWindows.obj'])
        self.assertEqual(link['exe'],identity(read(OUT.parent/'pulse1/pulse.exe')))
        self.assertEqual(link['source'],identity(read(OUT.parents[2]/'tools/ex030_provider/H2EntryPulseTest.cpp')))
        self.assertEqual(read(root/'exit.json'),b'0')
        raw=pinned(root/'pulse.jsonl','79781bc004609d2ce6b459d51628b86a8757debd8668f8f97309fc80b7732704')
        records=list(map(parse,raw.splitlines()))
        changes=[r for r in records if r['kind']=='selection']
        self.assertEqual([(r['changes'],r['empty'],r['selected']) for r in changes],
                         [(1,True,False),(2,False,True),(3,True,False)])
        initial=next(r for r in records if r['kind']=='sample')
        final=records[-1]
        self.assertEqual((initial['revision'],initial['changes'],initial['unique'],initial['focus']),(2,1,True,'canvas'))
        self.assertEqual((final['revision'],final['changes'],final['dirty'],final['undo']),(3,3,True,True))
        ks=[r for r in records if r['kind']=='key']
        self.assertEqual([r['vk'] for r in ks],[0]*6)
        mouse=next(r for r in records if r['kind']=='mouse')
        issued={3:int(mouse['qpc']),5:int(ks[0]['qpc']),7:int(ks[2]['qpc']),9:int(ks[3]['qpc'])+1,
                11:int(ks[4]['qpc']),13:int(ks[5]['qpc'])+1,15:int(changes[2]['qpc']),20:int(final['qpc'])}
        args=initial,initial['thread'],dict(main=initial['main']),issued,(initial['px'],initial['py'])
        with self.assertRaisesRegex(ValueError,'按键'):
            check_input(records,*args)
        # 以下只是路由谓词的正反样例，离屏 QTest 没有 Windows 虚拟键码。
        for r,v in zip(ks,(77,77,84,84,9,9),strict=True):
            r['vk']=v
        check_input(records,*args)
        ks[2]['route']='dialog'
        with self.assertRaisesRegex(ValueError,'按键'):
            check_input(records,*args)

    def timeline_model(self):
        # 借 v3 的数据形状测试 44 个事件，使用虚构时钟和焦点，不能充作现场或授权。
        slot=EVIDENCE/'offline-be08cc01a89343f9b80dde0762a9b154'
        old=iter(rows(slot))
        model=[]
        for i,(name,stage) in enumerate(ORDER):
            if name.startswith('move-'):
                row=dict(main='1',control='0',box='0',control_shows=0,control_visible=False,lifetime=0,destroyed=0,hwnd='2')
                if name=='move-command':
                    row['command']='move.track'
                if name in ('move-x','move-y'):
                    row['value']='20' if name=='move-x' else '15'
            else:
                row=next(old)
                self.assertEqual(row['event'],name)
            delta=i*100_000+(41_000_000 if name=='final' else 0)
            row.update(event=name,phase=stage,thread=777,qpc=str(HZ+delta),ns=str(100*delta))
            model.append(row)
        model[0].update(case='external',platform='windows',offscreen_driver=False)
        model[4]['path']=str(QT/'plugins/platforms/qwindows.dll')
        t={r['event']:int(r['qpc']) for r in model}
        issued={3:t['before-move']+1,5:t['before-move']+2,7:t['before-move']+3,9:t['move-shown']+1,
                11:t['move-x']+1,13:t['move-x']+2,15:t['move-y']+1,20:t['nested-inspect-return']+1,
                23:t['control-ready']+10,26:t['exit-active']+1}
        return dict(events=model,target=parse(read(slot/'target-created.json'))['child'],slot=slot,start=HZ-1,
                    thread=777,declaration=read(slot/EXPECTED),issued=issued,
                    publication=(t['await-continuation']+1,t['await-continuation']+2),
                    transfer=dict(thread=777,ok=True,front=4,focus=4,active=4,after=4,
                                  start=t['control-ready']+1,end=t['control-ready']+2))

    def test_timeline(self):
        d=self.timeline_model()
        self.assertEqual(check_events(**d),dict(main='1',move='2',business='3',panel='4',exit='5'))
        for name,key,value in [('move-y','value','20'),('move-released','hwnd','3'),('request','with_net',True),
                               ('nested-inspect-return','returned',True),('watcher-destroyed','watcher','0'),
                               ('control-shown','status','P2'),('exit-active','hwnd','3'),('final','ns','4409999999')]:
            variant=deepcopy(d)
            next(r for r in variant['events'] if r['event']==name)[key]=value
            with self.subTest(event=name),self.assertRaises(ValueError):
                check_events(**variant)
        for bad in [dict(focus=1),dict(thread=999),dict(ok=False)]:
            with self.assertRaises(ValueError):
                check_events(**dict(d,transfer=dict(d['transfer'],**bad)))
        d['transfer']['end']=int(next(r for r in d['events'] if r['event']=='business-destroyed')['qpc'])+15_000_000
        with self.assertRaises(ValueError):
            check_events(**d)

    def test_query_free(self):
        records=parse(read(BASE/'readers.json'))
        self.assertEqual([r['phase'] for r in records],[p for _,p,_ in ROUTE]+['business','control','exit'])
        for r in records:
            stage=r['phase']
            self.assertEqual(r['argv'],list(map(str,reader_cmd(stage))))
            self.assertEqual(r['original_wait'],24)
            self.assertIs(r['child']['original_handle'],True)
            self.assertEqual(r['ready'],f"{stage}-batch:{r['child']['pid']}:query=false\r\n")

    def model(self,n):
        # 每一帧独立建模。刻意保留异源 PID、运行时、路径和时间，以便验证禁止跨槽连用。
        folder,index=(MOVE,n) if n<16 else (LATE,n-14)
        slot=P2/folder.parent.name
        label=FRAMES[n-1].label
        stage=parse(read(slot/(label+'.json')))
        req=parse(read(folder/f'request-{index}.raw'))
        reply=parse(read(folder/f'response-{index}.raw'))
        view=parse(read(slot/(label+'.reader.raw')))
        cli=parse(read(slot/(label+'.cli.raw')))
        req['requestId']=reply['requestId']=n
        raw=reply['snapshot']
        snap=cli['result']['snapshot']
        old=raw['app']['name']
        snap['treeText']=snap['treeText'].replace('App='+old+' ', 'App='+BUNDLE+' ').replace('App: '+old+'.','App: '+BUNDLE+'.')
        snap['app'].update(name=BUNDLE,bundleId=BUNDLE)
        raw['app'].update(name=BUNDLE,bundleId=BUNDLE,bundleIdentifier=BUNDLE)
        if n in (21,22):
            for obj,key in ((snap,'treeText'),(raw['elements'][8],'name'),(view['rows'][8],'30005')):
                obj[key]=obj[key].replace('场景：P2','场景：H2')
            raw['treeLines'][8]=raw['treeLines'][8].replace('场景：P2','场景：H2')
        guard=stage['before']
        q=guard['qt']
        if n in (2,4):
            sel=q['selection']
            dx,dy=point(sel['w'],sel['h'])
            q.update(left=sel['x'],top=sel['y'],width=sel['w'],height=sel['h'],selection=sel['panel'],
                     px=sel['x']+dx,py=sel['y']+dy)
        target=dict(pid=view['pid'],birth=view['birth'],image=str(OUT/LIVE),sha256=self.build['artifacts'][LIVE][1],
                    original_handle=True,handle=1)
        return stage,dict(audit=self.audit,build=self.build,root=folder.parent,board=slot/'A.PCB',target=target,
                          runtime=cli['_meta']['runtimeId'],n=n,guard=guard,view=view,req=req,reply=reply,cli=cli)

    def test_dual(self):
        total=0
        for n in READS:
            with self.subTest(n=n):
                stage,data=self.model(n)
                result=compare(**data)
                if n in IMAGES:
                    self.assertEqual(set(result),{'png'})
                elif n==17:
                    self.assertEqual(result,dict(declaration_required=True))
                else:
                    self.assertEqual(set(result),{'extra','xy'})
                    folder,index=(MOVE,n+1) if n<16 else (LATE,n+1-14)
                    nxt=parse(read(folder/f'request-{index}.raw'))
                    self.assertTrue(all(nxt[k]==v for k,v in result['extra'].items()))
                total+=len(data['view']['rows'])
        self.assertEqual(total,461)

    def test_ledger(self):
        stream=[]
        for n,sample in enumerate(samples(),1):
            cli=dict(id='call-'+str(n),_meta=dict(runtimeId='model'),ok=True)
            snap=None if n==1 else 'snapshot-'+str(n)
            cli['result']=dict(snapshot=dict(id=snap))
            extra={k:sample['op'][k] for k in ('x','y','key','element','value') if k in sample['op']}
            stream.append(dict(n=n,request=sample['op'],guard=sample['guard'],cli=cli,snapshot=snap,extra=extra or None,
                          rpc=dict(runtime_received=n*10,runtimePid=97,cliId=cli['id'],method=FRAMES[n-1].method),
                          sent=dict(provider_sent=n*10+1,providerPid=99,sidecarPid=98),
                          received=dict(provider_received=n*10+2,providerPid=99,sidecarPid=98)))
        def new():
            return Ledger(self.audit,dict(pid=12,birth=int(BIRTH)),'model',97,99,98)
        ledger=new()
        for row in stream:
            ledger.accept(**row)
        ledger.finish(dict(main='22',move='33',business='44',panel='55',exit='66'))
        with self.assertRaises(ValueError):
            ledger.accept(**stream[0])
        for n,key,field in [(16,'rpc','runtimePid'),(21,'guard','main'),(24,'sent','sidecarPid'),
                            (15,'request','requestId'),(17,'guard','birth'),(26,'received','providerPid')]:
            ledger=new()
            for row in stream[:n-1]:
                ledger.accept(**row)
            bad=deepcopy(stream[n-1])
            bad[key][field]=0
            with self.subTest(n=n),self.assertRaises(ValueError):
                ledger.accept(**bad)
            with self.assertRaises(ValueError):
                ledger.accept(**stream[n-1])

    def test_pair(self):
        stage,d=self.model(2)
        path=P2/MOVE.parent.name
        rpc,sent,received=[parse(read(MOVE/(key+'-2.json'))) for key in ('rpc','sent','received')]
        stage.update(rpc=rpc,sent=sent,received=received)
        m=stage['marks']
        p=stage['processes']['reader']
        p['argv']=list(map(str,reader_cmd('initial')))
        p['image']=p['argv'][0]
        files={name:read(path/('initial.'+name)) for name in ('cli.ready','reader.ready','cli.args','reader.args',
                                                          'reader.stderr','cli.stderr','reader.raw')}
        files['cli.raw']=compact(d['cli'])
        h=stage['before']['hwnd']
        sent_guard=dict(parse(read(MOVE/'initial.sent')),main=h,control=0,birth=str(d['target']['birth']))
        q=d['guard']['qt']
        for i,(k,at) in enumerate([('before',m['guard']),('after',m['joined']+1)]):
            row=stage[k]
            row.update(observed=at,visible=[h],dpi=[96],front=h,focus=h,active=h,after_front=h)
            row['qt']=dict(q,seq=i+1,kind='sample',begin=str(at-2),qpc=str(at-1),control='0',local=str(h),
                           front=str(h),popup='0',modal='0',enabled=True,dpi=1,mouse=0,keys=0,changes=1,revision=2,
                           matches=True,pending=0,focus='canvas',button='',dialog='',defaultCancel=False,empty=True,unique=True)
        def new():
            l=Ledger(self.audit,d['target'],d['runtime'],rpc['runtimePid'],sent['providerPid'],sent['sidecarPid'])
            l.accept(1,dict(requestId=1,tool='handshake'),{},
                     *[parse(read(MOVE/(key+'-1.json'))) for key in ('rpc','sent','received')],
                     dict(id=parse(read(MOVE/'rpc-1.json'))['cliId'],ok=True,_meta=dict(runtimeId=d['runtime'])))
            return l
        args={key:d[key] for key in ('audit','build','board','root','target','runtime')}
        args.update(thread=q['thread'],stamp=stage['before']['stamp'],record=stage,files=files,request=compact(d['req']),
                    response=compact(d['reply']),sent_guard=compact(sent_guard))
        self.assertEqual(pair(ledger=new(),**args)['xy'],(parse(read(MOVE/'request-3.raw'))['x'],parse(read(MOVE/'request-3.raw'))['y']))
        for row,k,value in [(p,'wait',1),(p,'timeout',True),(files,'reader.stderr',b'bad'),(files,'cli.ready',b''),
                            (stage['before'],'front',0),(stage['after'],'stamp',0),(stage['after'],'visible',[]),
                            (m,'reader_waited',m['joined']+1),(sent,'sidecarPid',0)]:
            l=new()
            old=row[k]
            row[k]=value
            with self.subTest(k=k),self.assertRaises(ValueError):
                pair(ledger=l,**args)
            row[k]=old
            with self.assertRaises(ValueError):
                pair(ledger=l,**args)

    def test_actions(self):
        for n in (3,5,7,9,11,13,15,20,23,26):
            with self.subTest(n=n):
                stage,d=self.model(n-1)
                binding=compare(**d)
                folder,index=(MOVE,n) if n<=15 else (LATE,n-14)
                req=parse(read(folder/f'request-{index}.raw'))
                reply=parse(read(folder/f'response-{index}.raw'))
                cli=parse(read(P2/folder.parent.name/(FRAMES[n-2].label+'.action.raw')))
                req['requestId']=reply['requestId']=n
                tree=cli['result']['snapshot']
                native=reply['snapshot']
                old=native['app']['name']
                tree['app'].update(name=BUNDLE,bundleId=BUNDLE)
                native['app'].update(name=BUNDLE,bundleId=BUNDLE,bundleIdentifier=BUNDLE)
                tree['treeText']=tree['treeText'].replace('App='+old+' ', 'App='+BUNDLE+' ').replace('App: '+old+'.','App: '+BUNDLE+'.')
                if n==23:
                    tree['treeText']=tree['treeText'].replace('场景：P2','场景：H2')
                    native['elements'][8]['name']=native['elements'][8]['name'].replace('场景：P2','场景：H2')
                    native['treeLines'][8]=native['treeLines'][8].replace('场景：P2','场景：H2')
                args=self.audit,n,d['reply']['snapshot'],binding,req,reply,cli,d['runtime'],stage['post']['qt']
                receipt(*args)
                reply['action']['delivery']='background'
                with self.assertRaises(ValueError):
                    receipt(*args)

    def test_mismatch(self):
        for n in READS:
            with self.subTest(n=n):
                _,d=self.model(n)
                for row,key in [(d['req'],'requestId'),(d['target'],'birth'),(d['reply']['snapshot']['app'],'bundleId'),
                                (d['view'],'start'),(d['cli']['_meta'],'runtimeId'),(d['view']['rows'][-1],'30005')]:
                    old=row[key]
                    row[key]='错位'
                    with self.assertRaises(ValueError):
                        compare(**d)
                    row[key]=old
        _,d=self.model(22)
        d['view']['rows'][8]['30005']='场景：P2 / 阶段：verified\nA.PCB 已修改，可撤销'
        with self.assertRaises(ValueError):
            compare(**d)

    def test_budgets(self):
        for n in READS:
            with self.subTest(n=n):
                stage,_=self.model(n)
                m=stage['marks']
                kwargs=dict(slot_start=m['start']-HZ,issued=stage.get('issued'),modal_start=m['start']-HZ)
                end=budget(n,m,**kwargs)
                self.assertLess(end-m['start'],HZ//2)
                for delta in (HZ//2-1,HZ//2):
                    mt=deepcopy(m)
                    opt=kwargs.copy()
                    if n in IMAGES or n==17:
                        mt['published' if n==17 else 'image_published']=m['start']+delta
                    else:
                        opt['issued']=m['start']+delta
                    if delta<HZ//2:
                        self.assertEqual(budget(n,mt,**opt),m['start']+delta)
                    else:
                        with self.assertRaises(ValueError):
                            budget(n,mt,**opt)
                for k in ['reader_stdout_eof','reader_stderr_eof','cli_stdout_eof','cli_stderr_eof','reader_waited','cli_waited']:
                    with self.assertRaises(ValueError):
                        budget(n,dict(m,**{k:m['joined']+1}),**kwargs)
                kwargs['slot_start']=end-(1080 if n<21 else 1500)*HZ
                with self.assertRaises(ValueError):
                    budget(n,m,**kwargs)

    def test_qt(self):
        for n in READS:
            with self.subTest(n=n):
                stage,d=self.model(n)
                q=d['guard']['qt']
                h=d['guard']['hwnd']
                role=FRAMES[n-1].role
                modal=role in ('business','move','exit')
                now=stage['marks']['start']
                r=dict(kind='sample',seq=1,thread=q['thread'],pid=d['target']['pid'],main=q['main'],
                       control=q.get('control','0'),local=str(h),front=str(h),modal=str(h) if modal else '0',
                       popup=q['other'] if n==6 else '0',enabled=True,dpi=1,begin=str(now-200),qpc=str(now-100),
                       mouse=0 if n==2 else 2,keys=q.get('keyCount',6),changes=q['changes']+1 if n<16 else 3,
                       revision=int(q['revision']),dirty=q['dirty'],undo=q['undo'],redo=q['redo'],matches=True,
                       selected=q['selected'],empty=not q['selected'],pending=int(role=='business'),menu=n==6,
                       focus=q['focus'] if n<16 else 'other',defaultCancel=role in ('business','exit'),
                       dialog=('moveTrackDialog' if role=='move' else 'discardChangesDialog') if modal else '',
                       button={'cancel':'取消','finish':'正常收尾'}.get(q['focus'],''),x=q.get('x',''),y=q.get('y',''),
                       selection=q.get('selection',''),unique=True,move=q['selected'],overlap=1)
                args=d['target'],r['thread'],h,now
                self.assertEqual(check_pulse(n,r,*args)['phase'],phase(n))
                state=dict(stage['before'],qt=r,front=h,active=h,focus=h,after_front=h)
                windows=state['windows']
                if n==6:
                    windows[1]['title']=BUNDLE
                state.update(dpi=[96]*len(windows),visible=sorted(w['hwnd'] for w in windows))
                check_windows(self.audit,n,state,d['target'],r['thread'])
                windows[-1]['owner']=123
                with self.assertRaises(ValueError):
                    check_windows(self.audit,n,state,d['target'],r['thread'])
                for bad in [dict(thread=0),dict(front='0'),dict(local='0'),dict(begin=str(now-HZ//5)),
                            dict(changes=5),dict(keys=7),dict(pending=2),dict(redo=True),dict(control='0' if n>=21 else '1')]:
                    with self.assertRaises(ValueError):
                        check_pulse(n,dict(r,**bad),*args)


CHECKS = ['check-'+s for s in (
    '8fd6d8299ddd409d8b6c1881e682bed4','db2617771ca644e0b1b3423bf4b99320',
    '19b9fe850dbb41508da4835d8f8faa5f','1dbbe0dddaba432cbdcda5a0dea22681',
    'e83e9307def84538ad67c48c00d44ba4','a9abecdf5885471a8cc6a32f86e7cc03',
    'f5b47b47a10848aab352287e9537e6b1','30ca6eede33243b28c3537682ec453bb')]
