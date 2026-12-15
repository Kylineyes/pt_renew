"""合成 A 双框：独立原图与读图回执不提供索引，另起完整双读再发布一次续行。"""
import base64
from pathlib import Path
import re
import struct
import time

from continuation_review import IMAGE_MODES,IMAGES,accept_image,check_ack,journal_path
from guest_runtime import digest,need
from p1_plan import save
from p2_discard import PROMPT,button,check_guard,check_link,check_view,discard_binding,native_tree
from p2_port import Step,budget,stable
from read_main import input_stamp
from read_route import tick


# 第三帧只给发布续行用，不经过任何输入动作。每张图都需要本会话一次独立实读。
ROUTE = [('discard-original','business',5),('discard-exit','exit',8)]


def regular(path):
    need(path.is_absolute() and path.resolve(strict=True)==path and path.is_file() and
         path.stat().st_nlink==1 and not (path.stat().st_file_attributes & 0x400),'文件重定向或非独占副本')
    return path


def declaration(audit,slot,target,mode='continuation'):
    need(mode in ('continuation','transition'),'非续行模式')
    if mode=='transition':
        from transition_build import LATE_SHA
        if target['sha256']==LATE_SHA:
            mode = 'late'
    raw = audit.file_bytes(regular(slot/'expected-continuation.json'))
    obj = audit.decode(raw)
    need(len(raw)<=4096 and isinstance(obj['nonce'],str) and re.fullmatch('[0-9a-f]{32}',obj['nonce']) and
         audit.eq(obj,dict(nonce=obj['nonce'],pid=target['pid'],birth=str(target['birth']),scenario='p2-'+mode)),
         '续行声明不是本槽目标、出生时刻或指定场景')
    return raw


def consumed(audit,slot,token):
    need(not (slot/'continue.json').exists() and not (slot/'continuation-pending').exists() and
         audit.file_bytes(regular(slot/'continuation-consumed.json'))==token,'续行未消费、重复或字节改变')


def original_png(audit,root,cli,native,hwnd):
    result = cli['result']
    status,shot = result['screenshotStatus'],result['screenshot']
    need(status['state']=='captured' and audit.eq(status['metadata']['windowId'],hwnd) and
         shot['format']==native['screenshotFormat']=='png' and shot['dataOmitted'] is True and 'data' not in shot and
         native['screenshotError'] is None and type(shot['scale']) in (float,int) and
         type(native['screenshotScale']) in (float,int) and shot['scale']==native['screenshotScale']==1 and
         re.fullmatch('[a-zA-Z0-9_-]+',cli['id']),'不是同窗未缩放 PNG')
    path = root/'tmp/orca-computer-use'/(cli['id']+'-screenshot.png')
    need(Path(shot['path'])==path,'不是隔离运行时的原图')
    data = audit.file_bytes(regular(path))
    need(data==base64.b64decode(native['screenshotBase64'],validate=True) and data[:8]==b'\x89PNG\r\n\x1a\n'
         and data[12:16]==b'IHDR' and data[-12:]==b'\0\0\0\0IEND\xaeB\x60\x82','原生载荷、CLI 文件或 PNG 边界变化')
    for key,size in zip(('width','height'),struct.unpack('>II',data[16:24])):
        need(audit.integer(shot[key]) and 0<size<=1280 and size==shot[key]==native['screenshot'+key.title()]
             ==native['windowBounds'][key]==result['snapshot']['window'][key],'原图与窗口尺寸不符')
    return data


def image_binding(audit,root,target,before,view,req,reply,cli,n):
    from continuation_build import EXE,SHA
    phase = 'exit' if n==7 else 'business'
    h = before['hwnd']
    audit.identity(target,str(EXE),SHA)
    check_guard(audit,phase,before,target,waiting=n==2)
    check_view(audit,view,target,h,phase)
    need(n in IMAGES,'非续行取图帧')
    return check_image(audit,root,target,h,view,req,reply,cli,n,PROMPT,button)


def check_image(audit,root,target,h,view,req,reply,cli,n,title,check_button):
    from audit_h2_batch import visible_text
    need(audit.eq(req,dict(tool='get_app_state',requestId=n,app='pid:'+str(target['pid']),
                                         windowId=h,noScreenshot=False,restoreWindow=False)), '非独立原图请求')
    result = cli['result']
    snap = result['snapshot']
    need(cli['ok'] is True and cli.get('error') is None and result.get('error') is None and 'action' not in result
         and snap['app']['pid']==target['pid'] and snap['app']['bundleId']=='discard' and audit.eq(snap['window']['id'],h)
         and snap['coordinateSpace']=='window' and snap['focusedElementId'] is None and 'treeDiff' not in snap
         and 'root' not in snap and audit.check_tree_coverage(snap)==len(view['rows']) and
         snap['treeText'].splitlines()[3:]==['\t'*r['depth']+f'{i} '+visible_text(r) for i,r in enumerate(view['rows'])],
         '原图回执附带动作、目标或整树不符')
    native = native_tree(audit,reply,req,snap,view,image=True,title=title)
    need(audit.text(snap['id']) and snap['id']==native['snapshotId'],'截图快照代次不符')
    check_button(audit,native)
    return original_png(audit,root,cli,native,h)


def image_request(audit,report,slot,item,cli,token,data):
    finish = report['mode']=='finish'
    phase = IMAGE_MODES[report['mode']][item['frame']]
    limit = 600_000_000 if not finish and item['frame']==2 else 350_000_000
    return dict(run=report['run'],plan=report['plan_hash'],session=report['session'],journal=report['journal'],
                phase=phase,frame=item['frame'],pid=report['target']['pid'],birth=report['target']['birth'],
                hwnd=item['before']['hwnd'],rpc=cli['id'],snapshot=cli['result']['snapshot']['id'],
                expected=None if finish else audit.digest(token),path=(slot/(phase+'.png')).as_posix(),sha256=audit.digest(data),
                wall=item['wall'],qpc=item['marks']['request'],deadline=item['marks']['request']+limit)


def check_review(owner,frame):
    # 读图意见只供紧随其后的一个阶段；先核原图与意见，再预热，绝不拿旧菜单树发动作。
    phase = IMAGE_MODES[owner.mode][frame-1]
    request,files = owner.review
    need(request['phase']==phase and tick()<request['deadline'] and
         all(digest(path)==sha for path,sha in files.items()),'读图意见过期、错帧或原文件变化')


class Observation(Step):
    def __init__(self,o,n):
        self.finish = o.mode=='finish'
        self.transition = o.mode=='transition'
        images = IMAGE_MODES[o.mode]
        self.image = n in images
        need(self.image or (not self.finish and n==3),'未定义的取证帧')
        phase = images.get(n,'authorize')
        action = {'exit-image':'discard-exit','control-image':'finish'}.get(phase,'discard-original')
        super().__init__(o,action,phase,n)
        self.reader_phase = image_stage(o.mode,phase)

    def once(self,stack):
        o,a = self.o,self.audit
        if not self.image:
            check_review(o,self.frame)
        cli,reader = [self.warm(stack,k) for k in ('cli','reader')]
        need(not (self.trace/f'rpc-{self.frame}.json').exists(),'预热时已有请求')
        start,before,after,_,view,req,res,out = self.sample(cli,reader,image=self.image)
        if self.transition:
            from p2_transition import check_previous,transition_binding,transition_image
            check_previous(a,o.previous,before)
        elif self.finish:
            from p2_finish import check_previous,finish_image
            check_previous(a,o.previous,before)
        else:
            check_link(o.previous,before)
        o.fresh_snapshot(res['snapshot'])
        target = o.record['target']
        need(digest(o.slot/'A.PCB')==a.BOARD_SHA,'原图阶段输入变化')
        if self.transition:
            if self.image:
                data = transition_image(a,o.root,target,before,view,req,res,out,self.frame)
            else:
                transition_binding(a,before,target,o.slot/'A.PCB',view,req,res,out,3)
        elif self.finish:
            data = finish_image(a,o.root,target,before,view,req,res,out,self.frame)
        elif self.image:
            data = image_binding(a,o.root,target,before,view,req,res,out,self.frame)
        else:
            discard_binding(a,before,target,o.slot/'A.PCB',view,req,res,out,3,continuation=True)
        self.mark('checked')
        final = self.data['final'] = self.guard(self.reader_phase)
        stable(a,before,after,final)
        if self.finish:
            self.left()
            self.ask(data,out,None)
            self.mark('post')
            return
        token = declaration(a,o.slot,target,o.mode)
        if self.frame==2:
            o.token = token
        need(o.token==token,'读图后声明改变')
        if self.frame in (2,3):
            need(not any((o.slot/name).exists() for name in ('continue.json','continuation-consumed.json')),'提前发布或已消费')
        else:
            consumed(a,o.slot,token)
        if self.image:
            self.left()
            self.ask(data,out,token)
        else:
            stable(a,o.last_read,before)
            self.authorize(token,start)
        self.mark('post')

    def ask(self,data,cli,token):
        o,a = self.o,self.audit
        phase = self.phase
        path = o.slot/(phase+'.png')
        request_file = o.slot/(phase+'.request.json')
        ack_file = o.slot/(phase+'.ack.json')
        need(not ack_file.exists(),'图像意见已存在')
        save(path,data)
        self.data['wall'] = time.time_ns()
        self.mark('request')
        request = image_request(a,o.record,o.slot,self.data,cli,token,data)
        if self.transition:
            # 图片落盘也计入首次守卫预算。必须核过完整写入时刻才通知读图者。
            self.left()
        save(request_file,request)
        if self.transition:
            published = self.mark('image_published')
            budget(self.marks['start'],published,o.hz)
            save(o.slot/(phase+'.request.ready'),str(published).encode('ascii'))
        print('请直接 read 并据图判断：',request['path'],flush=True)
        while not ack_file.exists():
            need(tick()<request['deadline'] and input_stamp()==o.stamp and o.proc.poll() is None and
                 not o.observer.failure,'读图超时、进程退出或输入改变')
            time.sleep(.05)
        files = {f:digest(f) for f in (path,request_file,ack_file)}
        if self.transition:
            marker = regular(o.slot/(phase+'.request.ready'))
            need(marker.read_bytes()==str(published).encode('ascii'),'原图发布回执变化')
            files[marker] = digest(marker)
        ack = a.read(regular(ack_file))
        need(a.eq(a.read(regular(request_file)),request) and a.file_bytes(regular(path))==data,'原图或请求被改写')
        check_ack(a,request,ack,journal_path(),self.mark('received'))
        accept_image(o.image_history,ack,finish=self.finish,transition=self.transition)
        o.last_read = self.data['approved'] = self.guard(self.reader_phase)
        stable(a,self.data['before'],o.last_read)
        need(tick()<request['deadline'] and (self.finish or token==declaration(a,o.slot,o.record['target'],o.mode)),
             '审核过期或声明改变')
        o.review = request,files

    def authorize(self,token,start):
        o,a = self.o,self.audit
        pending = o.slot/'continuation-pending'
        need('publish' not in self.marks and not (o.slot/'continue.json').exists(),'续行已尝试，禁止重发')
        save(pending,token)
        check_review(o,self.frame)
        stable(a,self.data['final'],self.guard('business'))
        need(declaration(a,o.slot,o.record['target'],o.mode)==token and not (o.slot/'continuation-consumed.json').exists()
             and a.file_bytes(regular(pending))==token and input_stamp()==o.stamp,'发布前声明、输入或文件变化')
        budget(start,self.mark('publish'),o.hz)
        need(self.marks['publish']<o.review[0]['deadline'],'实读意见已到期')
        pending.rename(o.slot/'continue.json')  # Windows 同卷无覆盖发布，失败绝不重发
        budget(start,self.mark('published'),o.hz)
        o.await_state('business')
        consumed(a,o.slot,token)
        state = self.data['accepted'] = self.guard('business',post=False,waiting=False)
        same_box(a,self.data['before'],state)


def same_box(audit,before,after):
    need(audit.eq({k:v for k,v in before.items() if k!='qt'},{k:v for k,v in after.items() if k!='qt'}) and
         all(audit.eq(before['qt'][k],after['qt'][k]) for k in ('pid','thread','main','other','lifetime','tracks','revision')),
         '续行跨框、线程、输入或文档变化')


def image_stage(mode,phase):
    if phase=='control-image' and mode=='transition':
        return 'control'
    return 'exit' if phase=='exit-image' else 'business'


def observe(o,frame):
    if o.mode=='finish':
        need(frame in (3,6),'未知收尾阶段')
        if frame==3:
            o.image_history = []
        o.await_state('business' if frame==3 else 'exit')
        Observation(o,frame-1).run()
    elif o.mode=='transition' and frame in (8,11):
        o.await_state('control' if frame==8 else 'exit')
        Observation(o,frame-1).run()
    elif frame==5:
        o.image_history = []
        o.await_state('await-continuation')
        Observation(o,2).run()
        Observation(o,3).run()
        Observation(o,4).run()
    else:
        need(frame==8,'未知续行阶段')
        o.await_state('exit')
        Observation(o,7).run()


def observations(steps):
    need(steps==ROUTE,'双框阶段表不符')
    first,last = steps
    return [(first[0],IMAGES[2],2),(first[0],'authorize',3),(first[0],IMAGES[4],4),first,
            (last[0],IMAGES[7],7),last]


def review_observation(audit,root,slot,report,item,view,req,reply,cli,records,snapshots,image_history):
    from review_p2 import order
    from p2_port import arguments
    target = report['target']
    n,phase,before,m = (item[k] for k in ('frame','phase','before','marks'))
    finish = report['mode']=='finish'
    transition = report['mode']=='transition'
    images = IMAGE_MODES[report['mode']]
    stage = image_stage(report['mode'],phase)
    h = before['hwnd']
    snap = reply['snapshot']['snapshotId']
    need(audit.text(snap) and snap not in snapshots,'复用了取证或动作快照')
    snapshots.add(snap)
    need((slot/(phase+'.reader.args')).read_bytes()==f"{stage}:{target['pid']}:{target['birth']}:{h}\n".encode() and
         (slot/(phase+'.cli.args')).read_bytes()==arguments(None,target['pid'],h,image=n in images),
         '原图或授权帧非本代读取参数')
    for key in ('reader','cli'):
        order([m[key+'_launch'],m[key+'_ready'],m['start'],m['guard'],m[key+'_publish'],m[key+'_first'],
               m[key+'_stdout_eof'],m[key+'_complete'],m['joined'],m['checked'],m['post']])
        for suffix in ('waited','stderr_eof'):
            order([m[key+'_publish'],m[key+'_'+suffix],m[key+'_complete']])
    order([m['cli_publish'],m['reader_publish'],min(m['reader_complete'],m['cli_complete'])])
    if not finish:
        token = declaration(audit,slot,target,report['mode'])
        consumed(audit,slot,token)
    budget(m['start'],m['checked'],report['qpc_hz'])
    result = dict(phase=phase,nodes=len(view['rows']),checked_ms=(m['checked']-m['start'])/10000)
    if not finish and n==3:
        if transition:
            from p2_transition import transition_binding
            transition_binding(audit,before,target,slot/'A.PCB',view,req,reply,cli,n)
        else:
            discard_binding(audit,before,target,slot/'A.PCB',view,req,reply,cli,n,continuation=True)
        accepted = item['accepted']
        same_box(audit,before,accepted)
        Step.check_state(audit,item['action'],stage,accepted,target,mode=report['mode'])
        events = [q for q in records if q['event'] in ('continuation-consumed','inner-read-start','inner-read-result')]
        need(accepted['qt'] in records and [q['event'] for q in events]==[
             'continuation-consumed','inner-read-start','inner-read-result'],'消费或嵌套读取不唯一')
        order([m['checked'],m['publish'],m['published'],m['post']])
        order([m['publish'],*(q['qpc'] for q in events),accepted['qt']['qpc'],m['post']])
        budget(m['start'],m['published'],report['qpc_hz'])
        result.update(publish_ms=(m['published']-m['start'])/10000)
        return accepted,result
    if transition:
        from p2_transition import transition_image
        data = transition_image(audit,root,target,before,view,req,reply,cli,n)
    elif finish:
        from p2_finish import finish_image
        token = None
        data = finish_image(audit,root,target,before,view,req,reply,cli,n)
    else:
        data = image_binding(audit,root,target,before,view,req,reply,cli,n)
    need(audit.file_bytes(regular(slot/(phase+'.png')))==data,'原图副本不符')
    if transition and before['qt']['mode']=='external-late':
        order([m['request'],m['image_published'],m['received']])
        budget(m['start'],m['image_published'],report['qpc_hz'])
        need(regular(slot/(phase+'.request.ready')).read_bytes()==str(m['image_published']).encode('ascii'),
             '缺限时原图发布回执')
        result['published_ms'] = (m['image_published']-m['start'])/10000
    request = image_request(audit,report,slot,item,cli,token,data)
    need(audit.eq(audit.read(regular(slot/(phase+'.request.json'))),request),'原图请求漂移')
    ack = audit.read(regular(slot/(phase+'.ack.json')))
    check_ack(audit,request,ack,regular(Path(report['journal'])),m['received'])
    accept_image(image_history,ack,finish=finish,transition=transition)
    order([m['checked'],m['request'],m['received'],m['post'],request['deadline']])
    following = 'authorize' if phase=='before-image' else stage
    next_item = audit.read(slot/(following+'.json'))
    issued = next_item['marks']['publish'] if following=='authorize' else next_item['issued']
    need(m['post']<next_item['marks']['start']<=issued<request['deadline'],'续行或点击没有使用本次有效意见')
    approved = item['approved']
    stable(audit,before,approved)
    need(approved['qt'] in records and approved['qt']['qpc']<=m['post'],'实读后缺本框 Qt 证据')
    result.update(sha256=request['sha256'],read=ack['evidence']['result_id'])
    return approved,result
