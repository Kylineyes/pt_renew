"""页签进程链的时间与采样原件复算。无启动或放行命令，只接收已确认的原进程。"""
import re

from audit_cli_tab_visible import MODES, STAGES, check_end, decision, exchange, packet
from h2_candidate import parse, read, require, sha
from h2_ownership import HZ, compact, positive
from pve_witness import event_counts


def chronology(record):
    # 本机 Windows 的 perf_counter_ns 与 10 MHz QPC 同源，一个计数对应 100 ns。
    children = record['children']
    target = children['target']
    require(tuple(children)==(*STAGES,'target') and all(len({item[k] for item in children.values()})==len(children)
            for k in ('object','handle','pid')), '同时存活的进程身份重复')
    previous = 0
    for stage in STAGES:
        reader = children[stage]
        require(previous<reader['started']<=reader['created']<=reader['ready']<reader['ended']<=100*record['collected'],
                '读取器创建、就绪或结束顺序不符')
        previous = reader['ready']
    require(previous<=100*record['start']<=target['started']<=target['created']<=100*target['sent']
            <target['ended']<=100*record['collected'], '目标创建、交接或退场顺序不符')
    if 'received' in target:
        require(target['sent']<=target['received']<=target.get('confirmed',target['received'])
                and 100*target.get('confirmed',target['received'])<target['ended'], '消费回执或确认迟于原等待')


class _LoggedPort:
    """保留真正交给管道的请求和续行摘要，而非在回放阶段补写。"""
    def __init__(self, child, readers=None):
        self.child, self.log, self.readers = child, child.log, readers
        self.receive, self.finish = child.receive, child.finish
        self.sent = 0

    def send(self, data):
        if self.readers is None:
            destination, key = self.log, 'request'
        else:
            destination, key = self.readers[STAGES[self.sent]].log, 'approval'
            require('request' in destination, '未发原请求')
        require(key not in destination, '禁止重复交接')
        self.child.send(data)
        destination[key] = sha(data)
        self.sent += 1


def check_ticket(folder, record):
    target = record['children']['target']
    ticket = read(folder/'entry-consumed.json')
    nonce = folder.name.removeprefix('desktop-')
    plan = dict(purpose='desktop',nonce=nonce,slot=folder.as_posix(),mode=target['args'][0],image=target['image'],
                holder=str(record['job_owner']),holder_birth=str(record['owner_birth']),start=str(record['start']))
    receipt = dict(plan,pid=str(target['pid']),birth=str(target['birth']),handle=str(target['parent_handle']))
    require(re.fullmatch('desktop-[0-9a-f]{32}',folder.name) and folder.resolve(strict=True)==folder
            and plan['mode'] in MODES and target['args']==[plan['mode']] and positive(target['parent_handle'])
            and record['start']<=target['sent']<=target['received']<=target['confirmed']<record['start']+2*HZ
            and ticket==compact(receipt) and read(folder/'entry.json')==compact(plan)
            and target['packet']==sha(ticket) and target['confirmation']=='show:'+sha(ticket), '非本目标的消费回执')
    return sha(ticket)


def collect_samples(target, readers, folder, record, cohort):
    """持有者在外部确认后调用。退出失败交回原作业收尾，不重试；收齐作业事件后另调 samples。"""
    children = record['children']
    require(record['query'] is False and tuple(readers)==STAGES and target.log is children['target']
            and target.log['image']==cohort['target'] and target.log['confirmation']=='show:'+target.log['packet']
            and all(child.log is children[stage] and child.log['image']==cohort['reader']
                    and child.log['args']==[stage,'batch'] and child.log['ready']<=target.log['started']
                    and 'request' not in child.log and 'approval' not in child.log and 'clock' not in child.log
                    for stage,child in readers.items()), '非当批已放行目标或九个未使用的读端')
    check_ticket(folder,record)
    record['query'] = True
    exchange(_LoggedPort(target,readers), {stage:_LoggedPort(child) for stage,child in readers.items()}, folder)
    target.finish()


def samples(folder, record, cohort):
    """复算已获准并完成采样的目标与九读端。独立批准、入口和持有者原等待仍由外层核验。"""
    chronology(record)
    children = record['children']
    target = children['target']
    require(record['query'] is True and record['job_active']==1 and record['job_terminated']==0 and 'error' not in record,
            '不是完成读窗的作业')
    events = event_counts(record['job_events'],record['job_children'],record['job_owner'])
    require(len(events)==len(children) and all(events.get(child['pid'])==1 for child in children.values()),
            '缺少原作业创建和退出事件')
    for name, child in children.items():
        require(child['image']==cohort['target' if name=='target' else 'reader'] and child['session']==target['session']
                and child['medium'] is child['same_user'] is True and positive(child['handle']) and positive(child['object'])
                and child['wait_handle']==child['handle'] and child['wait_object']==child['object']
                and type(child['wait']) is int and child['wait']==0 and child['eof'] is True and not child['extra']
                and child['forced'] is False and 'close_error' not in child and not read(folder/(name+'.err')),
                '进程身份、错误流或正常等待不符：'+name)
    digest = check_ticket(folder,record)
    rows = read(folder/'target.out').splitlines()
    require(len(rows)==1+2*len(STAGES) and rows[0]==b'consumed:'+digest.encode(), '目标原行缺失或多余')
    original = None
    previous = last_end = target['confirmed']
    durations = []
    for seq,stage in enumerate(STAGES,1):
        raw,final = rows[2*seq-1:2*seq+1]
        qt = parse(raw)
        key = (qt['main'],qt['thread'],qt['tree']['root'])
        # Qt 写完结束行即可准备下一帧；父级须在复核完上一帧后才发下一请求。
        require(original in (None,key) and last_end<=int(qt['qpc']), '主窗变化或跨阶段时序倒置')
        original = key
        reader = children[stage]
        replies = read(folder/(stage+'.out')).splitlines()
        require(len(replies)==2 and replies[0]==f"{stage}-batch:{reader['pid']}:query=false".encode(), '读端就绪或原帧不符')
        require(reader['request']==sha(packet(qt,raw,target,seq)) and reader['approval']==sha(decision(raw,replies[1],reader)),
                '请求或续行原文不符')
        clock = reader['clock']
        check_end(raw,replies[1],final,clock)
        require(previous<=clock['sent'] and 100*parse(replies[1])['finish']<=reader['ended']<=100*clock['joined'],
                '请求或读端原等待时序错误')
        last_end = int(parse(final)['qpc'])
        previous = clock['verified']
        durations.append((previous-int(qt['qpc']))/10000)
    require(100*previous<=target['ended'], '目标原等待早于末帧复核')
    return durations
