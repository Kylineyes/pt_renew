"""虚构时间、身份和日志的内存模型。只借既有回执结构，不落盘，不创建真实实读意见。"""
from copy import deepcopy
from pathlib import Path

import test_h2_entry
from test_h2_channel import MOVE, LATE, BASE
from h2_candidate import read, parse, sha
from h2_channel import FRAMES, IMAGES, cli_args
from h2_coordinator import Context
from h2_dual import ACTIONS, BUNDLE, HZ, READS, compare, phase
from h2_entry_check import compact, reader_cmd
from h2_replay import BUTTONS, CATALOG, SYNTHETIC, channels
from h2_reviews import request_for, judgment_for
from h2_runtime import ROOT
from h2_warm import HELLO
from p2_port import grant


def at(n):
    return 2*HZ+n*(HZ//5)


class Fixture:
    def __init__(self):
        test_h2_entry.Entry.setUpClass()
        model=test_h2_entry.Entry()
        self.parts={n:model.model(n) for n in READS}
        self.data={}
        self.pulses=[]
        d=self.parts[2][1]
        self.slot=BASE/MOVE.parent.name
        self.root=LATE.parent
        self.trace=LATE
        self.ctx=Context(d['audit'],self.slot,self.root,'model','model',Path('no-journal'),HZ,d['target'],777,'model',d['build'])
        self.pid,self.birth=d['target']['pid'],d['target']['birth']
        self.handles={FRAMES[n-1].role:str(v['view']['hwnd']) for n,(_,v) in self.parts.items()}
        self.token=compact(dict(scenario='H2',pid=str(self.pid),birth=str(self.birth),nonce='00000000-0000-0000-0000-000000000001'))
        self.issued={}
        self.stamp=123
        self.record=dict(input_stamp=self.stamp,identities=dict(runtime=dict(pid=101),provider=dict(pid=102),sidecar=dict(pid=103)))
        self.timeline(model.timeline_model())
        self.hello()
        self.counts=dict(mouse=0,keys=0,changes=0)
        self.input('selection',at(2)-100,selected=False,empty=True)
        for n in READS:
            self.step(n)
        self.record.update(post_input=self.stamp,cycle=dict(issued=self.issued,transfer=self.transfer,publication=self.publication,
                           windows=self.handles,waits_pending=True,dispatch_allowed=False))
        self.record=parse(compact(self.record))

    def timeline(self,d):
        self.events=d['events']
        mapping={str(i):self.handles[k] for i,k in enumerate(('main','move','business','panel','exit'),1)}
        causes={'start':0,'move-command':7,'move-x':9,'move-y':13,'move-pressed':15,'continuation-consumed':17,
                'outer-choice-observed':20,'finish-pressed':23,'exit-choice':26}
        for row in self.events:
            event=row['event']
            if event in causes:
                time=at(causes[event])+1700
            if event=='final-geometry':
                time+=42_000_000
            time+=10
            sample=at(causes[event])+225 if event in ('move-pressed','finish-pressed') else time
            row.update(qpc=str(sample),ns=str((sample-HZ)*100),pid=str(self.pid),birth=str(self.birth))
            for key in ('main','control','hwnd','box'):
                if row.get(key) in mapping:
                    row[key]=mapping[row[key]]
            if event=='continuation-consumed':
                row['sha256']=sha(self.token)
            for obj in (row,row.get('state',{})):
                if 'path' in obj:
                    obj['path']=obj['path'].replace(d['slot'].as_posix(),self.slot.as_posix())
        panel=int(self.handles['panel'])
        self.transfer=dict(thread=777,ok=True,front=panel,after=panel,active=panel,focus=panel,start=at(20)+2000,end=at(20)+2010)

    def wire(self,n,request,reply,cli,extra=None):
        label=FRAMES[n-1].label
        t=at(n)
        cli['_meta']['runtimeId']='model'
        self.data[self.trace/f'request-{n}.raw']=compact(request)
        self.data[self.trace/f'response-{n}.raw']=compact(reply)
        meta=dict(rpc=dict(method=FRAMES[n-1].method,cliId=cli['id'],runtimePid=101,runtime_received=t+100),
                  sent=dict(providerPid=102,sidecarPid=103,provider_sent=t+110),
                  received=dict(providerPid=102,sidecarPid=103,provider_received=t+1300))
        for key,item in meta.items():
            self.data[self.trace/f'{key}-{n}.json']=compact(item)
        if n==1:
            return
        for key,method in CATALOG.items():
            self.data[self.trace/f'catalog-{n-1}-{key}.json']=compact(dict(method=method,runtimePid=101,empty=True,received=t+90))
        g=dict(phase=label,frame=n,target=str(self.pid),birth=str(self.birth),hwnd=request['windowId'],
               main=int(self.handles['main']),control=int(self.handles['panel']) if n>=21 else 0,provider=102,sidecar=103)
        g.update(extra or {})
        for suffix in ('sent','guard'):
            self.data[self.trace/(label+'.'+suffix)]=compact(g)
        return meta

    def hello(self):
        reply=parse(read(ROOT/HELLO/'trace/response-1.raw'))
        support=reply['capabilities']['supports']
        support['actions'].update(click=True,pressKey=True,setValue=True)
        support['observation']['screenshot']=True
        cli=dict(id='hello',_meta={},ok=True,result=deepcopy(reply['capabilities']))
        cli['result']['supports']['observation']['treeDiff']=True
        self.wire(1,dict(tool='handshake',requestId=1),reply,cli)
        self.data[self.slot/'hello.raw']=compact(cli)
        self.record['handshake_qpc']=dict(runtime_received=at(1)+100,provider_sent=at(1)+110,provider_received=at(1)+1300)

    def input(self,kind,t,**kw):
        self.counts[dict(mouse='mouse',key='keys',selection='changes')[kind]]+=1
        self.pulses.append(dict(kind=kind,thread=777,pid=self.pid,seq=len(self.pulses)+1,main=self.handles['main'],
                                modal='0',popup='0',qpc=str(t),**self.counts,**kw))

    def sample(self,n,t):
        stage,d=self.parts[n]
        old=d['guard']['qt']
        h=d['view']['hwnd']
        role=FRAMES[n-1].role
        move=role=='move'
        prompt=role in ('exit','business')
        q=dict(kind='sample',thread=777,pid=self.pid,seq=len(self.pulses)+1,begin=str(t-2),qpc=str(t-1),
               main=self.handles['main'],control=self.handles['panel'] if n>=21 else '0',local=str(h),front=str(h),
               modal=str(h) if move or prompt else '0',popup=str(old['other']) if n==6 else '0',**self.counts,
               enabled=True,dpi=1,selected=2<n<16,empty=not 2<n<16,revision=2 if n<16 else 3,dirty=n>=16,undo=n>=16,
               redo=False,matches=True,pending=int(role=='business'),menu=n==6,focus=old['focus'] if n<16 else 'other',
               defaultCancel=prompt,button='取消' if prompt else '正常收尾' if role=='panel' else '',move=2<n<16,
               dialog='moveTrackDialog' if move else 'discardChangesDialog' if prompt else '',overlap=1,unique=True,
               x=old['x'] if move else '',y=old['y'] if move else '')
        if n in (2,4):
            q.update({k:old[k] for k in ('px','py','left','top','width','height','selection')})
        self.pulses.append(q)
        windows=deepcopy(stage['before']['windows'])
        for w in windows:
            w['pid']=self.pid
            if w['title']=='keys':
                w['title']=BUNDLE
            for k in ('owner','hwnd'):
                if w[k]==6029992:
                    w[k]=int(self.handles['main'])
        return dict(qt=q,stamp=self.stamp,hwnd=h,windows=windows,dpi=[96]*len(windows),threads=[777]*len(windows),
                    visible=sorted(w['hwnd'] for w in windows),observed=t,active=h,focus=h,front=h,after_front=h)

    def adapt(self,n,req,reply,cli):
        a,b=reply['snapshot'],cli['result']['snapshot']
        req.update(app='pid:'+str(self.pid),requestId=n)
        reply['requestId']=n
        title=a['app']['name']
        old=a['app']['pid']
        b['treeText']=b['treeText'].replace(f'App={title} (pid {old})',f'App={BUNDLE} (pid {self.pid})').replace('App: '+title+'.','App: '+BUNDLE+'.')
        a['app'].update(name=BUNDLE,bundleIdentifier=BUNDLE,bundleId=BUNDLE,pid=self.pid)
        b['app'].update(name=BUNDLE,bundleId=BUNDLE,pid=self.pid)
        cli['_meta']['runtimeId']='model'
        if n==23:
            for obj,key in ((b,'treeText'),(a['elements'][8],'name'),(a['treeLines'],8)):
                obj[key]=obj[key].replace('场景：P2','场景：H2')

    def step(self,n):
        _,d=self.parts[n]
        name=FRAMES[n-1].label
        t=at(n)
        r=dict(phase=name,frame=n,marks=dict(start=t,guard=t+10,cli_publish=t+20,reader_publish=t+30,
               joined=t+1400,checked=t+1500),action=None,processes={})
        marks=r['marks']
        r['before']=self.sample(n,t+5)
        r['after']=self.sample(n,t+1450)
        if n not in IMAGES:
            r['preflight']=self.sample(n,t+1520)
        r['final']=self.sample(n,t+1540)
        for j,k in enumerate(channels(n)):
            h=at(n+1) if k=='action' else t
            for field,delta in [('launch',-70+j*10),('ready',-65+j*10),('first',1310),('stderr_eof',1320),
                                ('stdout_eof',1321),('waited',1322),('complete',1323)]:
                marks[k+'_'+field]=(t if delta<0 else h)+delta
            argv=list(map(str,reader_cmd(phase(n)))) if k=='reader' else [str(self.root/'bin/orca.exe'),'--p2-once']
            pid=1000+n*10+j
            r['processes'][k]=dict(argv=argv,image=argv[0],pid=pid,handle=pid,birth=pid,original_handle=True,wait=0,timeout=False)
            self.data[self.slot/(name+'.'+k+'.ready')]=f'{phase(n)}-batch:{pid}:query=false\r\n'.encode() if k=='reader' else b'p2-ready:no-query\n'
            self.data[self.slot/(name+'.'+k+'.stderr')]=b''
        view=d['view']
        view.update(pid=self.pid,birth=self.birth)
        for item in view['rows']:
            item['30002']=self.pid
        d.update(target=self.ctx.target,runtime=self.ctx.runtime,root=self.root,board=self.slot/'A.PCB')
        self.adapt(n,d['req'],d['reply'],d['cli'])
        d['guard']['qt']['main']=self.handles['main']
        result=compare(**d)
        h=view['hwnd']
        self.data[self.slot/(name+'.reader.args')]=f'{phase(n)}:{self.pid}:{self.birth}:{h}\n'.encode()
        self.data[self.slot/(name+'.reader.raw')]=compact(view)
        self.data[self.slot/(name+'.cli.args')]=cli_args(n,self.pid,h)
        self.data[self.slot/(name+'.cli.raw')]=compact(d['cli'])
        r.update(self.wire(n,d['req'],d['reply'],d['cli']))
        if n in IMAGES:
            marks.update(request=t+1550,image_published=t+1560,image_ready=t+1570,received=t+1600)
            req=request_for(self.ctx,n,h,d['cli'],self.token,result['png'],t+1550,t*100,self.ctx.deadline(n))
            # 结构占位符不是 Pi 日志，正式核验函数必须拒绝。
            ack=dict(request=req,evidence=dict(call_id='model'+str(n),result_id='model-result'+str(n)),length=n,
                     judgment=judgment_for(name),qpc=t+1580,wall=t*100+158000)
            for suffix,raw in [('png',result['png']),('request.ready',str(t+1560).encode()),
                               ('request.json',compact(req)),('ack.json',compact(ack))]:
                self.data[self.slot/(name+'.'+suffix)]=raw
            r['approved']=self.sample(n,t+1650)
            if n==16:
                self.data[self.trace/'first-read.qpc']=','.join(str(t+200+i) for i in range(7)).encode()
        elif n==17:
            marks.update(publish=t+1550,published=t+1560)
            self.publication=(t+1550,t+1560)
        else:
            self.action(n+1,r,d['reply']['snapshot'],result)
        self.data[self.slot/(name+'.json')]=compact(r)

    def action(self,n,r,before,result):
        folder,index=(MOVE,n) if n<=15 else (LATE,n-14)
        name=r['phase']
        label=FRAMES[n-1].label
        t=at(n)
        req=parse(read(folder/f'request-{index}.raw'))
        reply=parse(read(folder/f'response-{index}.raw'))
        cli=parse(read(BASE/folder.parent.name/(name+'.action.raw')))
        self.adapt(n,req,reply,cli)
        self.wire(n,req,reply,cli,result['extra'])
        r['action']=label.removesuffix('-key')
        r['marks'].update(armed=t+10,action_publish=t+20,post=t+3000)
        self.issued[n]=r['issued']=t+200
        self.data[self.trace/(label+'.qpc')]=str(t+200).encode()
        h=before['windowId']
        self.data[self.slot/(name+'.action.args')]=cli_args(n,self.pid,h,result['xy'])
        self.data[self.slot/(name+'.action.raw')]=compact(cli)
        self.data[self.root/(label+'.used')]=grant(r['action'],before['snapshotId'],self.ctx.target,h,result['xy'],777,
                                                  r['marks']['start'],self.stamp)
        if n in BUTTONS:
            self.data[self.trace/(label+'.observe')]=f'{t+250},{t+300}'.encode()
            self.data[self.trace/(label+'-pair.json')]=compact(dict(pid=self.pid,window=h,before=before['snapshotId'],
                after=reply['snapshot']['snapshotId'],request=n,index=req['element']['index'],issued=t+200,returned=t+250,observed=t+300))
        if n in SYNTHETIC:
            self.stamp+=1
        if n==3:
            q=r['before']['qt']
            for k in (0,1):
                self.input('mouse',t+300+100*k,down=k==0,button=1,buttons=1-k,modifiers=0,source=0,
                           spontaneous=True,exact=True,px=q['px'],py=q['py'])
                if not k:
                    self.input('selection',t+350,selected=True,empty=False)
        if n in (5,7,11):
            vk,route={5:(77,'main'),7:(84,'menu'),11:(9,'dialog')}[n]
            for k in (0,1):
                self.input('key',t+300+k,key=vk if n!=11 else 0x01000001,vk=vk,route=route,down=k==0,
                           repeat=False,modifiers=0,spontaneous=True)
        if n<15:
            r['post']=self.sample(n+1,t+2400)
        if n==15:
            self.input('selection',t+1800,selected=False,empty=True)
        if n==20:
            r['transfer']=self.transfer
