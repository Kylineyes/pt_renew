"""串联校准：核同一宿主、连续事件前缀和逐步外部投递时间，不拼接不同槽的证据。"""
from chain_build import ROUTE
from guest_runtime import need
from p2_check import TITLE,qt_state
from p2_commit import check_events,check_state
from p2_keys import check_key_state,events
from p2_values import check_write_log,check_writes


def check_guard(audit,phase,state,ident):
    q = state['qt']
    main = int(q['main'])
    selected = phase!='initial'
    need(q['mode']=='external-chain' and q['platform']=='windows' and q['valid'] is True and q['ready'] is True
         and q['selfTest'] is False and not q['error'] and q['phase']==phase and q['pid']==ident['pid'] and audit.integer(q['thread'])
         and q['ms']==q['qpc']//10000 and q['downs']==q['ups']==int(selected),'串联状态、计时或点击次数不符')
    need(q['changes']==(2 if phase=='moved' else int(selected)) and q['preset'] is False,
         '内部预选或选择计数异常')
    if phase in ('initial','main'):
        s = q['selection']
        qt_state(audit,s,q['pid'],main,selected)
        need(all(q[k]==s[k] for k in ('downs','ups','changes','selected','pid','ms')) and q['other']=='0',
             '画布事件或主窗身份与选线记录不符')
    if phase=='initial':
        need(q['revision']==2 and not any(q[k] for k in ('commands','keyCount','keys','writes','pending',
             'dirty','undo','redo','move','menu')) and q['focus']=='canvas' and q['loaded']==1 and
             state['hwnd']==main and state['threads']==[q['thread']] and
             state['windows']==[dict(hwnd=main,pid=q['pid'],title=TITLE,cls='Qt6120QWindowIcon',owner=0,
                                    enabled=True,visible=True)],'非同一未选主窗')
        return
    if phase!='moved':
        check_key_state(audit,phase,state,ident,values=True,chain=True)
    if phase in ('values','moved'):
        check_state(audit,phase,state,ident,phase=='moved',chain=True)
        need(len(q['keys'])==q['keyCount']==6,'缺按键历史')
        events(q['keys'],True)
        check_writes(q,2)


def check_cause(item,records):
    # 从原始事件流取首次发生，不用后续就绪行替代首次点击、键或写入。
    k,n = {'select':('downs',1),'m':('keyCount',1),'t':('keyCount',3),'tab':('keyCount',5),
           'set-x':('writes',1),'set-y':('writes',2)}[item['action']]
    row = next((r for r in records if (len(r[k]) if k=='writes' else r[k])>=n),None)
    need(row and item['issued']<=row['qpc']<=item['post']['qt']['qpc']<=item['marks']['post'],
         '事件早于外部发出或缺独立后验：'+item['action'])


def check_chain(audit,records,slot,folder):
    items = [audit.read(slot/(p+'.json')) for _,p,_ in ROUTE]
    first,last = items[0]['before']['qt'],records[-1]
    for item in items[:-1]:
        check_cause(item,records)
    check_write_log(records)
    events(last['keys'],True)
    need(len(last['keys'])==6,'按键不完整')
    previous = 0
    downs = ups = keys = writes = 0
    for row in records:
        event = row['event']
        downs += event=='select-down'
        ups += event=='select-up'
        keys += event=='key'
        writes += event=='write'
        need((downs,ups,keys,writes)==(row['downs'],row['ups'],row['keyCount'],len(row['writes'])) and
             row['preset'] is False and row['loaded']==1 and row['rejected'] is False,
             '原始点击、按键、写入信号或加载次数不符')
        need(row['mode']=='external-chain' and row['platform']=='windows' and row['valid'] is True and
             not row['error'] and not row['selfTest'] and 'badInput' not in row and row['qpc']>=previous and row['ms']==row['qpc']//10000 and
             all(row[k]==first[k] for k in ('pid','thread','main')) and row['pending'] is False and
             row['keys']==last['keys'][:row['keyCount']] and 0<=row['ups']<=row['downs']<=1,
             '串联记录不是同一主窗、时钟或事件序列')
        previous = row['qpc']
    start = next((i for i,r in enumerate(records) if r['phase']=='values' and r['ready']),None)
    need(start is not None,'缺提交前首个完整就绪状态')
    check_events(audit,records[start:],items[-1],folder,chain=True)
