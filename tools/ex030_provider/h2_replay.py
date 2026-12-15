"""H2 父级独立复算。只消费落盘原件，不调用持有者回调、不等待新证据、不补发请求。"""
from continuation_review import check_ack
from h2_candidate import parse, read, require
from h2_channel import FRAMES, IMAGES, cli_args
from h2_coordinator import stable
from h2_dual import ACTIONS, HZ, READS, budget
from h2_observe import LAST, NAMES, check_prefix_input, prefix
from h2_ownership import positive, same
from h2_receipt import Ledger, receipt
from h2_reviews import distinct, request_for
from h2_runtime import confirm_caps
from h2_sample import guard, pair
from h2_timeline import check_events, check_input, number
from p2_continuation import regular
from p2_port import grant
from p2_values import check_continuity

BUTTONS=(15,20,23,26)
SYNTHETIC=(3,5,7,11)
STREAMS=('ready','args','raw','stderr')
CATALOG={'worktrees':'worktree.list','folderWorkspaces':'folderWorkspace.list'}


def blob(path):
    return read(regular(path))


def obj(path):
    return parse(blob(path))


def order(*times):
    require(all(positive(v) for v in times) and list(times)==sorted(times),'原始时钟缺失、类型不符或倒序')


def raw_clock(path,count):
    values=[number(item) for item in blob(path).decode('ascii').split(',')]
    require(len(values)==count,'时钟项数异常：'+path.name)
    order(*values)
    return values


def channels(n):
    return ('cli','reader','action') if n+1 in ACTIONS else ('cli','reader')


def stage_shape(n,row):
    name=FRAMES[n-1].label
    action=FRAMES[n].label.removesuffix('-key') if n+1 in ACTIONS else None
    keys={'action','phase','frame','processes','marks','before','after','final','rpc','sent','received'}
    marks={'start','guard','joined','checked'}
    if n in IMAGES:
        keys.add('approved')
        marks.update(('request','image_published','image_ready','received'))
    else:
        keys.add('preflight')
        if n==17:
            marks.update(('publish','published'))
        else:
            keys.add('issued')
            marks.update(('armed','post'))
            if n<14:
                keys.add('post')
            if n==19:
                keys.add('transfer')
    for kind in channels(n):
        marks.update(kind+'_'+k for k in ('launch','ready','publish','first','stdout_eof','stderr_eof','waited','complete'))
    require(set(row)==keys and set(row['marks'])==marks and set(row['processes'])==set(channels(n)) and
            same([row['frame'],row['phase'],row['action']],[n,name,action]),'阶段、动作或证据字段变化：'+name)


def processes(n,row,begin):
    m=row['marks']
    for k in channels(n):
        t=lambda key:m[k+'_'+key]
        order(begin,t('launch'),t('ready'),m['start'],t('publish'),t('first'),t('stdout_eof'),t('complete'))
        for key in ('stderr_eof','waited'):
            order(t('publish'),t(key),t('complete'))
        begin=t('ready')
    order(m['start'],row['before']['observed'],m['guard'],m['cli_publish'],m['reader_publish'],
          min(m['cli_complete'],m['reader_complete']),max(m['cli_complete'],m['reader_complete']),
          m['joined'],row['after']['observed'],m['checked'])


def wire(trace,n,server,marks=None,kind=None):
    data={key:obj(trace/f'{key}-{n}.json') for key in ('rpc','sent','received')}
    data.update(request=blob(trace/f'request-{n}.raw'),response=blob(trace/f'response-{n}.raw'))
    if n!=1:
        label=FRAMES[n-1].label
        data['sent_guard']=blob(trace/(label+'.sent'))
        require(same(parse(data['sent_guard']),obj(trace/(label+'.guard'))),'侧车发出与父级守卫不同')
        for key,method in CATALOG.items():
            item=obj(trace/f'catalog-{n-1}-{key}.json')
            require(same(item,dict(runtimePid=server,received=item['received'],method=method,empty=True)),
                    '目录查询非空或来自其他运行时')
            order(marks[kind+'_publish'],item['received'],data['rpc']['runtime_received'])
        order(data['received']['provider_received'],marks[kind+'_first'])
    if n==16:
        order(data['sent']['provider_sent'],*raw_clock(trace/'first-read.qpc',7),data['received']['provider_received'])
    return data


def check_button(trace,n,before,req,reply,issued,received):
    label=FRAMES[n-1].label
    returned,observed=raw_clock(trace/(label+'.observe'),2)
    order(issued,returned,observed,received)
    expected=dict(pid=before['app']['pid'],window=before['windowId'],request=n,index=req['element']['index'],
                  before=before['snapshotId'],after=reply['snapshot']['snapshotId'],issued=issued,
                  returned=returned,observed=observed)
    require(same(obj(trace/(label+'-pair.json')),expected),'不是原窗的独立点击回执')
    return observed


class Replay:
    def __init__(self,ctx,record,events,pulses,token):
        self.c=ctx
        self.trace=ctx.root/'trace'
        self.record=record
        ids=record['identities']
        self.ledger=Ledger(ctx.audit,ctx.target,ctx.runtime,ids['runtime']['pid'],ids['provider']['pid'],ids['sidecar']['pid'])
        self.events,self.pulses,self.token=events,pulses,token
        self.stamp=record['input_stamp']
        self.issued={}
        self.roots={}
        self.history=[]
        self.transfer=self.publication=self.xy=self.last=self.axes=None
        self.pending=None
        self.seq=0
        self.durations={}
        self.nodes=0

    def hello(self):
        c=self.c
        cli=obj(c.slot/'hello.raw')
        data=wire(self.trace,1,self.ledger.server)
        confirm_caps(c.audit,cli,parse(data.pop('response')),c.runtime)
        self.ledger.accept(1,parse(data.pop('request')),{},cli=cli,**data)
        times={k:data[k][field] for k,field in [('rpc','runtime_received'),('sent','provider_sent'),
                                               ('received','provider_received')]}
        require(same(self.record['handshake_qpc'],dict(runtime_received=times['rpc'],provider_sent=times['sent'],
                provider_received=times['received'])) and c.start<=times['rpc']<=self.ledger.last<c.deadline(1),
                '原握手不在准备期或摘要时钟不一致')
        self.end=self.ledger.last

    def state(self,n,state,lo,hi,prior=None):
        c=self.c
        after=guard(c.audit,n,state,c.target,c.thread,self.stamp,lo,hi)
        q=state['qt']
        seq=q['seq']
        require(positive(seq) and self.seq<=seq<=len(self.pulses) and same(self.pulses[seq-1],q),
                '守卫不是原输入流中的同一行')
        rows=self.events[:NAMES.index(LAST[n])+1]
        handles,times=prefix(rows,n,c.slot,c.target,c.thread,c.start,state['observed'],self.issued,self.token,self.publication)
        require(str(state['hwnd'])==handles[FRAMES[n-1].role] and number(q['begin'])>=times[LAST[n]],
                '窗口阶段或业务信号与守卫不一致')
        check_prefix_input(self.pulses[:seq],n,target=c.target,thread=c.thread,handles=handles,
                           issued=self.issued,xy=self.xy,latest=q,now=state['observed'])
        if prior is not None:
            stable(c.audit,prior,state)
            # 不能只比首尾，略过两者之间短暂出现的焦点或状态改变。
            for sample in self.pulses[prior['qt']['seq']:seq-1]:
                stable(c.audit,prior,dict(prior,qt=sample))
        self.seq=seq
        return after['qt']

    def picture(self,n,row,cli,png,modal):
        c=self.c
        label=IMAGES[n]
        m=row['marks']
        def get(ext):
            return blob(c.slot/(label+ext))
        request=parse(get('.request.json'))
        ack=parse(get('.ack.json'))
        limit=min(c.deadline(n),modal+120*HZ) if n==16 else c.deadline(n)
        expected=request_for(c,n,row['before']['hwnd'],cli,self.token,png,m['request'],request['wall'],limit)
        require(same(expected,request) and positive(request['wall']) and get('.png')==png and
                get('.request.ready')==str(m['image_published']).encode(),'原图、完整请求或就绪标记不符')
        order(row['final']['observed'],m['request'],m['image_published'],m['image_ready'],ack['qpc'],m['received'])
        require(m['image_ready']<min(limit,m['start']+HZ//2,ack['qpc']) and positive(ack['length']) and
                ack['length']<=64*1024*1024,'原图发布超时、意见提前或原日志超限')
        check_ack(c.audit,request,ack,c.journal,m['received'])
        distinct(self.history,ack)
        self.history.append(ack)
        self.pending=(n+1,expected['deadline'])
        self.last=row['approved']
        self.state(n,self.last,m['received'],expected['deadline']-1,row['final'])
        self.end=self.last['observed']
        return m['image_ready']

    def action(self,n,row,files,before,result):
        c=self.c
        m=row['marks']
        label=FRAMES[n-1].label
        h=row['before']['hwnd']
        p=row['processes']['action']
        argv=[str(c.root/'bin/orca.exe'),'--p2-once']
        c.audit.positive_wait(p,files['action.stderr'])
        require(p['original_handle'] is True and not p.get('forced') and p['image']==argv[0] and p['argv']==argv and
                files['action.ready']==b'p2-ready:no-query\n' and
                files['action.args']==cli_args(n,c.target['pid'],h,result['xy']),'动作进程或本代 CLI 参数变化')
        expected=grant(row['action'],before['snapshotId'],c.target,h,result['xy'],c.thread,m['start'],self.stamp)
        require(blob(c.root/(label+'.used'))==expected,'消费许可与本次双读不同')
        data=wire(self.trace,n,self.ledger.server,m,'action')
        req,reply=parse(data.pop('request')),parse(data.pop('response'))
        sent=parse(data.pop('sent_guard'))
        cli=parse(files['action.raw'])
        issued,=raw_clock(self.trace/(label+'.qpc'),1)
        require(same(issued,row['issued']),'实际发出与阶段记录不符')
        order(row['final']['observed'],m['armed'],m['action_publish'],data['rpc']['runtime_received'],
              data['sent']['provider_sent'],issued,data['received']['provider_received'],
              m['action_first'],m['action_complete'],m['post'])
        self.ledger.accept(n,req,sent,cli=cli,snapshot=reply['snapshot']['snapshotId'],extra=result['extra'],**data)
        if n in BUTTONS:
            observed=check_button(self.trace,n,before,req,reply,issued,data['received']['provider_received'])
            # 移动和正常收尾有成对的 Qt 信号；两次放弃只有选择结果，不能补造按下事件。
            stop={15:'move-released',20:'outer-choice-observed',23:'finish-released',26:'exit-choice'}[n]
            require(observed<number(self.events[NAMES.index(stop)]['qpc']),'原窗树晚于按钮释放或模态选择')
            if n in (15,23):
                pressed='move-pressed' if n==15 else 'finish-pressed'
                order(issued,number(self.events[NAMES.index(pressed)]['qpc']),observed)
        self.issued[n]=issued
        self.last=None
        qt={}
        if n==3:
            q=row['before']['qt']
            self.xy=q['px'],q['py']
        if n<15:
            self.last=row['post']
            if n in SYNTHETIC:
                stamp=self.last['stamp']
                require(type(stamp) is int and 0<=stamp<=0xffffffff and 0<((stamp-self.stamp)&0xffffffff)<0x80000000,
                        '实际按键或画布点击没有新输入标记')
                self.stamp=stamp
            qt=self.state(n+1,self.last,m['action_complete'],m['post'])
        receipt(c.audit,n,before,result,req,reply,cli,c.runtime,qt)
        if n==20:
            self.transfer=row['transfer']
            order(m['action_complete'],self.transfer['start'],self.transfer['end'],m['post'])
        self.end=m['post']
        return issued

    def step(self,n):
        c=self.c
        name=FRAMES[n-1].label
        row=obj(c.slot/(name+'.json'))
        stage_shape(n,row)
        m=row['marks']
        processes(n,row,self.end)
        files={k+'.'+suffix:blob(c.slot/(name+'.'+k+'.'+suffix)) for k in channels(n) for suffix in STREAMS}
        before,after,final=row['before'],row['after'],row['final']
        qt=self.state(n,before,m['start'],m['guard'],self.last)
        data=wire(self.trace,n,self.ledger.server,m,'cli')
        reply=parse(data['response'])['snapshot']
        for key in ('rpc','sent','received'):
            require(same(row[key],data.pop(key)),'阶段和独立通道时钟不一致')
        result=pair(ledger=self.ledger,audit=c.audit,build=c.build,root=c.root,board=c.slot/'A.PCB',target=c.target,
                    runtime=c.runtime,thread=c.thread,stamp=self.stamp,record=row,files=files,**data)
        self.nodes+=len(parse(files['reader.raw'])['rows'])
        role=FRAMES[n-1].role
        root=reply['elements'][0]['runtimeId']
        require(self.roots.setdefault(role,root)==root,'原窗口根元素换代')
        if 8<=n<=14:
            self.axes=check_continuity(self.axes,reply,qt)
        self.state(n,after,m['joined'],m['checked'],before)
        if 'preflight' in row:
            self.state(n,row['preflight'],m['checked'],final['observed'],after)
        self.state(n,final,m['checked'],m['start']+HZ//2-1,row.get('preflight',after))
        modal=number(self.events[NAMES.index('await-continuation')]['qpc'])
        limit=c.deadline(n)
        if n in (17,19,22,25):
            require(self.pending and self.pending[0]==n,'动作或续行缺紧邻实读')
            limit=min(limit,self.pending[1])
            self.pending=None
        else:
            require(self.pending is None,'前次意见未消费')
        if n in IMAGES:
            finish=self.picture(n,row,parse(files['cli.raw']),result['png'],modal)
        elif n==17:
            require(result=={'declaration_required':True} and self.publication is None,'续行许可重复或类型错误')
            order(final['observed'],m['publish'],m['published'])
            self.publication=m['publish'],m['published']
            self.last=final
            self.end=finish=m['published']
        else:
            finish=self.action(n+1,row,files,reply,result)
        budget(n,m,c.start,self.issued.get(n+1),modal_start=modal)
        require(finish<limit and self.end<c.deadline(26),'意见、操作或退出截止已到')
        self.durations[n]=finish-m['start']

    def run(self):
        c=self.c
        self.hello()
        for n in READS:
            self.step(n)
        require(self.stamp==self.record['post_input'] and len(self.history)==4 and self.pending is None and
                self.publication and self.transfer,'缺少实读、续行、焦点或出现多余输入')
        handles=check_events(self.events,target=c.target,slot=c.slot,start=c.start,thread=c.thread,
            declaration=self.token,issued=self.issued,publication=self.publication,transfer=self.transfer)
        check_input(self.pulses,c.target,c.thread,handles,self.issued,self.xy)
        self.ledger.finish(handles)
        # JSON 对象键落盘后为字符串；不能按内存整数序和文件中的字典序比较同一批发出点。
        issued={str(k):v for k,v in self.issued.items()}
        require(same(self.record['cycle'],dict(issued=issued,publication=self.publication,transfer=self.transfer,
                windows=handles,waits_pending=True,dispatch_allowed=False)),'原始复算与持有者结果不一致')
        return dict(nodes=self.nodes,actions=len(self.issued),events=len(self.events),frames=len(FRAMES),
                    opinions=[ack['evidence']['result_id'] for ack in self.history],
                    elapsed_ms={n:v/10000 for n,v in self.durations.items()},dispatch_allowed=False)
