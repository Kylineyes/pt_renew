"""H2 四图逐次实读与单次续行的文件协议。没有创建计划、启动进程或自动批准的入口。"""
import os
import time

from continuation_review import check_ack, judgment_for
from h2_candidate import parse, read, require, sha
from h2_channel import IMAGES
from h2_entry_check import compact as compact_request
from h2_dual import HZ, budget
from h2_late_build import save
from h2_late_offline import EXPECTED, PERMIT, CONSUMED, check_token
from p2_continuation import regular
from read_route import tick


def declaration(slot,target,token,*,consumed):
    path=regular(slot/EXPECTED)
    require(path.stat().st_size<=4096,'H2 声明过大')
    current=read(path)
    check_token(current,target)
    require((token is None or token==current) and not (slot/PERMIT).exists(),'声明变化、提前发布或重复续行')
    if consumed:
        require(read(regular(slot/CONSUMED))==token and not (slot/'continuation-pending').exists(),'H2 消费字节变化')
    else:
        require(not (slot/CONSUMED).exists(),'提前消费续行')
    return current


def request_for(context,n,hwnd,cli,token,png,at,wall,limit):
    require(n in IMAGES and at<limit and token,'无效图像阶段或缺原框声明')
    phase=IMAGES[n]
    return dict(run=context.slot.name,plan=context.plan_hash,session=context.session,journal=str(context.journal),
                phase=phase,frame=n,pid=context.target['pid'],birth=context.target['birth'],hwnd=hwnd,
                rpc=cli['id'],snapshot=cli['result']['snapshot']['id'],expected=sha(token),
                path=(context.slot/(phase+'.png')).as_posix(),sha256=sha(png),wall=wall,qpc=at,
                deadline=min(at+(60 if n==16 else 35)*HZ,limit))


def distinct(history,ack):
    i=len(history)
    req=ack['request']
    require(i<len(IMAGES) and req['frame']==tuple(IMAGES)[i] and req['phase']==IMAGES[req['frame']]
            and ack['judgment']==judgment_for(req['phase']),'原图错序或意见不符')
    for old in history:
        before=old['request']
        require(all(req[k]==before[k] for k in ('session','journal','run','plan','pid','birth','expected')) and
                (req['hwnd']==before['hwnd'])==(i==1) and all(req[k]!=before[k] for k in ('rpc','snapshot','path')) and
                all(ack['evidence'][k]!=old['evidence'][k] for k in ('call_id','result_id')) and
                req['qpc']>old['qpc'] and ack['length']>old['length'],'跨槽、错窗、旧图或复用审核回执')


def offer_for(item,qpc,wall):
    return dict(frame=item['frame'],request=sha(compact_request(item)),session=item['session'],qpc=qpc,wall=wall)


def check_delivery(work,item,ack):
    """实际直接 read 必须在原图交给操作者之后、提交尝试之前。Pi 时间戳精度为毫秒。"""
    a,b=[parse(read(regular(work/(item['phase']+ext)))) for ext in ('.offered','.attempt')]
    for point in (a,b):
        qpc,wall=point['qpc'],point['wall']
        require(type(qpc) is int and type(wall) is int and
                compact_request(point)==compact_request(offer_for(item,qpc,wall)) and
                abs(wall-item['wall']-(qpc-item['qpc'])*100)<=1_000_000_000,'图像交接身份或时钟不符')
    evidence=ack['evidence']
    require(item['qpc']<=a['qpc']<=b['qpc']<=ack['qpc']<item['deadline'] and
            item['wall']<=a['wall']<=b['wall']<=ack['wall'] and
            a['wall']//1_000_000<=evidence['start_wall_ns']//1_000_000 and
            evidence['start_wall_ns']<=evidence['end_wall_ns']<=b['wall'] and
            not (work/'declined.json').exists(),'实际读图不在本次交接与提交之间或已经拒绝')
    return a['qpc']


def submit_opinion(ctx,n,judgment,*,expected=None):
    """仅由原读图者在直接 read 原 PNG 后调用。不判断图片、不发动作、不代发续行。"""
    from h2_coordinator import APPROVED_PLAN_SHA
    from continuation_review import journal_path, proof
    require(APPROVED_PLAN_SHA is not None and ctx.plan_hash==APPROVED_PLAN_SHA and n in IMAGES,
            '没有对应现场批准或读图帧')
    phase=IMAGES[n]
    require(judgment==judgment_for(phase) and os.environ['PI_SESSION_ID']==ctx.session and
            journal_path()==ctx.journal,'意见、操作者或会话文件不符')
    path=ctx.slot/(phase+'.png')
    marker=regular(ctx.slot/(phase+'.request.ready'))
    item=parse(read(regular(ctx.slot/(phase+'.request.json'))))
    require(expected is not None and ctx.audit.eq(item,expected),'不是原操作者已独占的意见请求')
    published=int(read(marker))
    token=declaration(ctx.slot,ctx.target,read(regular(ctx.slot/EXPECTED)),consumed=n>=18)
    require(item['run']==ctx.slot.name and item['plan']==ctx.plan_hash and item['frame']==n and
            item['phase']==phase and item['session']==ctx.session and item['journal']==str(ctx.journal) and
            item['pid']==ctx.target['pid'] and item['birth']==ctx.target['birth'] and item['expected']==sha(token)
            and item['path']==path.as_posix() and item['sha256']==sha(read(regular(path))) and
            ctx.start<=item['qpc']<=published<=tick()<item['deadline']<=ctx.deadline(n),'非当前帧的完整限时原图')
    require(ctx.journal.stat().st_size<=64*1024*1024,'本次原会话超过核验上限')
    raw=ctx.journal.read_bytes()
    evidence=proof(item,ctx.journal,raw)
    ack=dict(request=item,evidence=evidence,judgment=judgment,length=len(raw),qpc=tick(),wall=time.time_ns())
    check_ack(ctx.audit,item,ack,ctx.journal,tick())
    from h2_operator_chain import folder
    check_delivery(folder(ctx.slot.name),item,ack)
    staging=ctx.slot/(phase+'.ack-pending')
    final=ctx.slot/(phase+'.ack.json')
    require(not final.exists(),'禁止重复提交意见')
    save(staging,ack)
    require(tick()<item['deadline'] and sha(read(regular(path)))==item['sha256'],'审核期间图像变化或已过期')
    staging.rename(final)
    return evidence['result_id']


class Reviews:
    def __init__(self,context):
        self.ctx=context
        self.history=[]
        self.pending=None
        self.token=None
        self.publication=None

    def verify(self,n,now):
        if n<16:
            return
        require((n==16)==(self.token is None) and (n>=18)==(self.publication is not None),'首次声明或发布次序不符')
        self.token=declaration(self.ctx.slot,self.ctx.target,self.token,consumed=n>=18)
        if n not in IMAGES:
            require(self.pending and self.pending[0]==n and now<self.pending[1] and self.history and
                    self.history[-1]['request']['frame']==n-1 and len(self.pending[2])==4 and
                    all(sha(read(regular(p)))==h for p,h in self.pending[2].items()),'缺紧邻原图意见、意见过期或文件变化')
        else:
            require(self.pending is None,'前一意见尚未消费')

    def take(self,n,now):
        self.verify(n,now)
        require(self.pending and self.pending[0]==n,'不能复用原图意见')
        limit=self.pending[1]
        self.pending=None
        return limit

    def ask(self,n,marks,hwnd,cli,png,limit,modal_start,alive):
        ctx=self.ctx
        phase=IMAGES[n]
        image,request,marker,ack=[ctx.slot/(phase+s) for s in ('.png','.request.json','.request.ready','.ack.json')]
        require(self.pending is None and not any(p.exists() for p in (image,request,marker,ack)),'已有请求或审核意见')
        declaration(ctx.slot,ctx.target,self.token,consumed=n>=18)
        save(image,png)
        wall=time.time_ns()
        marks['request']=tick()
        item=request_for(ctx,n,hwnd,cli,self.token,png,marks['request'],wall,limit)
        save(request,item)
        marks['image_published']=tick()
        budget(n,marks,ctx.start,modal_start=modal_start)
        require(not ack.exists() and marks['image_published']<limit,'提前审核或原图发布越界')
        save(marker,str(marks['image_published']).encode('ascii'))
        marks['image_ready']=tick()
        require(marks['image_published']<=marks['image_ready']<min(limit,marks['start']+HZ//2),
                '原图就绪标记写完时已到截止，不接受后续意见')
        print('请直接 read 原图并据实判断：',item['path'],flush=True)
        from h2_operator_chain import folder
        declined=folder(ctx.slot.name)/'declined.json'
        while not ack.exists():
            require(not declined.exists() and tick()<item['deadline'],'操作者拒绝或等待原图意见超时')
            alive()
            time.sleep(.025)
        marks['received']=tick()
        require(marks['received']<item['deadline'] and regular(ack).stat().st_size<=65536,'审核回执过期或过大')
        raw={p:read(regular(p)) for p in (image,request,marker,ack)}
        result=parse(raw[ack])
        require(raw[image]==png and ctx.audit.eq(parse(raw[request]),item) and
                raw[marker]==str(marks['image_published']).encode('ascii') and result['qpc']>marks['image_ready'],
                '意见早于完整发布或原图、请求发生变化')
        check_ack(ctx.audit,item,result,ctx.journal,marks['received'])
        require(check_delivery(declined.parent,item,result)>=marks['image_ready'],'交接早于完整就绪')
        distinct(self.history,result)
        declaration(ctx.slot,ctx.target,self.token,consumed=n>=18)
        require(tick()<item['deadline'],'原日志核验超时')
        self.history.append(result)
        self.pending=(n+1,item['deadline'],{p:sha(blob) for p,blob in raw.items()})

    def publish(self,marks,modal_start,recheck):
        ctx=self.ctx
        require(self.publication is None and self.token,'续行只能发布一次')
        staging=ctx.slot/'continuation-pending'
        save(staging,self.token)
        require(read(regular(staging))==self.token,'待发声明改变')
        limit=self.take(17,tick())
        recheck()
        declaration(ctx.slot,ctx.target,self.token,consumed=False)
        marks['publish']=tick()
        require(marks['publish']<min(limit,marks['start']+HZ//2,modal_start+120*HZ,ctx.start+1080*HZ),'发布前越界')
        staging.rename(ctx.slot/PERMIT)  # Windows 同卷无覆盖；超时或失败均不可撤回、重发。
        marks['published']=tick()
        self.publication=(marks['publish'],marks['published'])
        budget(17,marks,ctx.start,modal_start=modal_start)
        require(marks['published']<limit,'续行发布晚于实读意见期限')
