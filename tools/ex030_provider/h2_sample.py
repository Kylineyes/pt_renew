"""H2 一次独立双读的原始回执接口。部署端另行负责进程持有、授权、实读和发出。"""
from h2_candidate import parse, require
from h2_channel import FRAMES, cli_args
from h2_dual import BUNDLE, CONTROL_TITLE, HZ, PROMPT, TITLE, check_pulse, compare, phase
from h2_entry_check import reader_cmd
from p2_discard import DIRTY


def check_windows(audit, n, state, target, thread):
    role=FRAMES[n-1].role
    q=state['qt']
    h=state['hwnd']
    modal=role in ('move','business','exit')
    main=int(q['main'])
    def window(hwnd,title,enabled,owner=0,*,popup=False):
        cls='Qt6120QWindowPopupDropShadowSaveBits' if popup else 'Qt6120QWindowIcon'
        return dict(hwnd=hwnd,pid=target['pid'],title=title,cls=cls,owner=owner,enabled=enabled,visible=True)
    expected=[window(main,TITLE if n<16 else DIRTY,not modal)]
    if n==6:
        expected.append(window(int(q['popup']),BUNDLE,True,popup=True))
    if n>=21:
        expected.append(window(int(q['control']),CONTROL_TITLE,not modal))
    if modal:
        expected.append(window(h,'移动所选自由走线' if role=='move' else PROMPT,True,main))
    visible=sorted(x['hwnd'] for x in expected)
    require(len(set(visible))==len(visible) and audit.eq(state['windows'],expected) and
            audit.eq(state['threads'],[thread]*len(expected)) and audit.eq(state['visible'],visible) and
            audit.eq(state['dpi'],[96]*len(expected)) and audit.integer(h) and
            all(audit.eq(state[k],h) for k in ('front','active','focus','after_front')),
            '独立原线程焦点、可见窗口、归属或 DPI 变化')


def guard(audit,n,state,target,thread,stamp,earliest,latest):
    require(audit.eq(state['stamp'],stamp) and type(state['observed']) is int and
            earliest<=state['observed']<=latest,'守卫在本步之外或输入变化')
    qt=check_pulse(n,state['qt'],target,thread,state['hwnd'],state['observed'])
    check_windows(audit,n,state,target,thread)
    return dict(state,qt=qt)


def pair(*,ledger,**data):
    try:
        return _pair(ledger=ledger,**data)
    except BaseException:
        ledger.next=None
        raise


def _pair(*,audit,build,root,board,target,runtime,thread,stamp,record,files,request,response,sent_guard,ledger):
    """只能喂入原帧及原 stdout/stderr；调用方在收到结果后还须再次守卫并检查最终时限。"""
    n=record['frame']
    stage=phase(n)
    marks=record['marks']
    require(record['phase']==FRAMES[n-1].label and marks['start']<=marks['guard']<=marks['cli_publish']
            <=marks['reader_publish']<=marks['joined']<marks['start']+HZ//2,'双读发出或汇合超时')
    for key in ('cli','reader'):
        proc=record['processes'][key]
        audit.positive_wait(proc,files[key+'.stderr'])
        require(proc['original_handle'] is True and not proc.get('forced') and
                all(audit.integer(proc[k]) for k in ('handle','pid','birth')) and
                proc['image']==proc['argv'][0] and marks[key+'_ready']<=marks['start'] and
                marks[key+'_publish']<=marks[key+'_first']<=marks[key+'_stdout_eof']<=marks[key+'_complete']<=marks['joined']
                and all(marks[key+'_publish']<=marks[key+'_'+k]<=marks[key+'_complete'] for k in ('stderr_eof','waited')),
                '不是原创建者持有的完整双路返回')
    helper,cli=(record['processes'][k] for k in ('reader','cli'))
    before=guard(audit,n,record['before'],target,thread,stamp,marks['start'],marks['guard'])
    after=guard(audit,n,record['after'],target,thread,stamp,marks['joined'],marks['start']+HZ//2-1)
    require(before['hwnd']==after['hwnd'] and before['windows']==after['windows'] and
            int(before['qt']['qpc'])<=int(after['qt']['qpc']) and
            audit.eq({k:v for k,v in before['qt'].items() if k not in ('begin','seq','qpc')},
                     {k:v for k,v in after['qt'].items() if k not in ('begin','seq','qpc')}),'双读期间窗口或样本业务状态变化')
    h=before['hwnd']
    require(len({helper['pid'],cli['pid'],target['pid'],ledger.server,ledger.members['providerPid'],ledger.members['sidecarPid']})==6
            and helper['argv']==list(map(str,reader_cmd(stage))) and cli['argv']==[str(root/'bin/orca.exe'),'--p2-once']
            and files['reader.ready']==f"{stage}-batch:{helper['pid']}:query=false\r\n".encode()
            and files['cli.ready']==b'p2-ready:no-query\n' and files['reader.args']==f"{stage}:{target['pid']}:{target['birth']}:{h}\n".encode()
            and files['cli.args']==cli_args(n,target['pid'],h),'混用读取器、CLI、参数或进程')
    view,raw,req,reply=map(parse,(files['reader.raw'],files['cli.raw'],request,response))
    result=compare(audit,build,root,board,target,runtime,n,before,view,req,reply,raw)
    require(marks['cli_publish']<=record['rpc']['runtime_received'] and
            record['received']['provider_received']<=marks['cli_first'],'原始 RPC 时钟不在 CLI 发送与首字节之间')
    ledger.accept(n,req,parse(sent_guard),record['rpc'],record['sent'],record['received'],raw,
                  snapshot=reply['snapshot']['snapshotId'])
    return result
