"""离线复核拒绝记录和新槽原帧。不接入现场，不将迟到或缺守卫的回执追认为通过。"""
import argparse
from collections import Counter
import json
from guest_runtime import digest, need
from pve_preflight import check_read_inputs
from read_main import FOLDER, load_checks, rows
from read_route import ROOT, trace
from pve_witness import check_events


def classify(row):
    # 旧独立读取器没有 30019。只按现有属性划分后续诊断范围，不能写回 IsPassword。
    if row['30003']==50004 or row['30040'] is True:
        return 'editor'
    if row['30033'] is True or row['30047'] is not None:
        return 'range'
    if row['30045'] not in ('',None):
        return 'value'
    return 'no_value_observed'


def review(name):
    check_read_inputs()
    audit,*_ = load_checks()
    slot = FOLDER/name
    evidence = ROOT/name/'trace'
    record = json.loads((slot/'route.json').read_bytes())
    need(not record['passed'] and not record['p1_allowed'] and not record['dispatch_allowed'], '不是只读拒绝记录')
    need(record['read_wait']==1 and record['reader_wait']==record['target_wait']==record['remaining']==0,
         '退出记录不符')
    need(digest(slot/'A.PCB')==audit.BOARD_SHA,'板图不符')
    target = record['target']
    hwnd = audit.bound_guard('main',record['before'],record['after'],target,record['input_stamp'],rows(slot))
    view = audit.decode((slot/'reader.raw').read_bytes())
    count = audit.focused('main',view,record['before'],expected_board=slot/'A.PCB')
    cli = audit.decode((slot/'cli.raw').read_bytes())
    need(cli['ok'] is False,'不是错误回执')
    marks = record['qpc'].copy()
    result = dict(run=name,nodes=count,cli_error=cli['error']['code'],p1_allowed=False)
    if (evidence/'rpc-2.json').exists():
        rpc,sent,received = [json.loads((evidence/(n+'-2.json')).read_bytes()) for n in ('rpc','sent','received')]
        need(rpc['cliId']==cli['id'] and rpc['method']=='computer.getAppState' and
             rpc['runtimePid']==record['server'],'请求未关联')
        for item in (sent,received):
            for label in ('sidecar','provider'):
                need(item[label+'Pid']==record['identities'][label]['pid'],'桥进程变化')
        for key,item in [('worktrees','worktree.list'),('folderWorkspaces','folderWorkspace.list')]:
            catalog = json.loads((evidence/f'catalog-1-{key}.json').read_bytes())
            need(catalog['empty'] is True and catalog['method']==item and catalog['runtimePid']==record['server']
                 and marks['cli_publish']<=catalog['received']<=rpc['runtime_received'],'目录见证异常')
        req = audit.decode((evidence/'request-2.raw').read_bytes())
        audit.native_request(req,target,hwnd)
        reply = audit.decode((evidence/'response-2.raw').read_bytes())
        need(reply['ok'] is False and 'snapshot' not in reply and reply['requestId']==req['requestId']
             and 'IsPasswordProperty' in reply['error'],'不是已知属性拒绝')
        marks.update(runtime_received=rpc['runtime_received'],provider_sent=sent['provider_sent'],
                     provider_received=received['provider_received'])
        need(marks['cli_publish']<=marks['runtime_received']<=marks['provider_sent']<=marks['provider_received']
             <=marks['cli_first']<=marks['joined'],'时序逆转')
        need('30019' not in view['labels'],'样本列与分析假设不同')
        result['value_classes'] = dict(Counter(map(classify,view['rows'])))
        started = [pid for code,pid,_ in record['job_events'] if code==6 and pid!=record['job_owner']]
        ended = [pid for code,pid,_ in record['job_events'] if code==7]
        need(Counter(started)==Counter(ended),'已收到的进程事件不能配对')
        result.update(observed_pairs=len(started),job_children=record['job_children'],provider_error='IsPasswordProperty')
    else:
        need(cli['error']['message']=='专用校准实例不处理该请求' and not (evidence/'request-2.raw').exists(),
             '不是已知 RPC 拒绝')
    result['elapsed_ms'] = {k:round(1000*(v-marks['start'])/record['qpc_hz'],3) for k,v in marks.items()}
    return result


def review_frames(name):
    """只核对已落盘的整树、进程事件与计时点，不补录事后守卫。"""
    slot = FOLDER/name
    root = ROOT/name
    audit,*_ = load_checks()
    record = json.loads((slot/'route.json').read_bytes())
    need(record['scope']=='main-read-only' and not record['dispatch_allowed'] and not record['p1_allowed'],
         '非主窗资格校准')
    need(all(record[k]==0 for k in ('target_wait','provider_wait','sidecar_wait','runtime_wait','remaining',
                                    'read_wait','reader_wait')) and not record.get('target_forced'), '退出异常')
    events = record['job_events']
    pids = {record['launcher']['pid'],*(item['pid'] for item in record['identities'].values())}
    check_events(events,record['job_children'],pids,record['job_owner'])
    need({record['target']['pid'],record['reader']['pid'],record['read_pid']}<=
         {pid for code,pid,_ in events if code==6 and pid!=record['job_owner']}, '采集进程事件缺失')
    need(digest(slot/'A.PCB')==audit.BOARD_SHA,'板图变化')
    before = record['before']
    view = audit.decode((slot/'reader.raw').read_bytes())
    cli = audit.decode((slot/'cli.raw').read_bytes())
    marks = record['qpc'].copy()
    stamps,req,resp = trace(root,2,record,cli,'computer.getAppState',marks['cli_publish'],marks['cli_first'])
    marks.update(stamps)
    audit.native_request(audit.decode(req),record['target'],before['hwnd'])
    count = audit.focused('main',view,before,expected_board=slot/'A.PCB')
    for guard in ('before','after','final'):
        if guard in record:
            audit.bound_guard('main',before,record[guard],record['target'],record['input_stamp'],rows(slot))
    snap,total = audit.result_tree(cli,view)
    audit.qualify_native(audit.decode(resp),audit.decode(req),snap,view)
    need(total==count==108,'整树数目不符')
    return dict(run=name,nodes=count,job_children=record['job_children'],p1_allowed=False,
                fresh_profile=record['fresh_profile'],final_guard='final' in record,passed=record['passed'],
                elapsed_ms={k:round(1000*(v-marks['start'])/record['qpc_hz'],3) for k,v in marks.items()})


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--frames',help='仅复核已有主窗槽的完整树，不授予许可')
    args = parser.parse_args()
    if args.frames:
        import re
        need(re.fullmatch(r'ex030-[0-9a-f]{32}',args.frames),'不是本机校准槽名')
        print(json.dumps(review_frames(args.frames)))
    else:
        for name in ('ex030-ac8cff4ef8a340ed96ce295f6828228c','ex030-bb7f9aa4dc9c420b980dbfd9eced39dc',
                     'ex030-dc30573ada124ea4aadc8cbe3a2842d8'):
            print(json.dumps(review(name)))
