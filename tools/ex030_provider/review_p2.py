"""只核已消费 P2 的原槽，不发请求或创建补证。"""
import argparse
from collections import Counter
import json
from pathlib import Path

from guest_runtime import digest,need
from p1_plan import lifecycle
from p2_check import initial,receipt,qt_state
from p2_live import caps,frame_count,phases
from p2_plan import BASE,BUILDS,load,load_checks,qualify
from p2_port import Step,arguments,budget,grant,stable,following
from p2_values import binding,check_continuity,check_transition
from pve_probe import fresh_profile
from pve_witness import event_counts
from read_route import trace


def order(values):
    need(all(type(v) is int and v>0 for v in values) and values==sorted(values),'时间乱序或非法')


def timing(m,hz,issued):
    for name in ('cli','reader','action'):
        order([m[name+'_launch'],m[name+'_ready'],m['start'],m['guard'],m[name+'_publish'],
               m[name+'_first'],m[name+'_stdout_eof'],m[name+'_complete']])
        for point in ('waited','stderr_eof'):
            order([m[name+'_publish'],m[name+'_'+point],m[name+'_complete']])
    order([m['cli_publish'],m['reader_publish'],min(m['cli_complete'],m['reader_complete']),
           max(m['cli_complete'],m['reader_complete']),m['joined'],m['checked'],m['armed'],m['action_publish'],
           issued,m['action_first'],m['action_complete'],m['post']])
    budget(m['start'],issued,hz)
    return dict(checked_ms=(m['checked']-m['start'])*1000/hz,issue_ms=(issued-m['start'])*1000/hz,
                post_ms=(m['post']-m['start'])*1000/hz)


def review(mode,name,sha,*,creator=False):
    data = qualify(mode)
    plan = load(mode,name,sha,review=not creator)
    root,slot = Path(plan['root']),Path(plan['slot'])
    folder = root/'trace'
    audit = load_checks()[0]
    read = audit.read
    report = read(slot/'route.json')
    need(read(BASE/(plan['build']+'.once'))==dict(run=name,session=report['session'],plan_hash=sha)
         and report['session']!=plan['owner'] and report['passed'] is True and report['dispatch_allowed'] is False
         and report['build']==plan['build'] and report['mode']==mode and report['run']==name
         and report['plan_hash']==sha and not report.get('observation_error') and not report.get('error'),
         '非本批完整消费记录')
    route = read(slot/'routing.json')
    need(digest(slot/'routing.json')==report['routing_sha256'] and route['passed'] is False and
         all(audit.eq(report[k],v) for k,v in route.items() if k not in ('passed','members')) and
         all(report[k] is True for k in ('caps','fresh_profile','command_chain','private_acl','pipe_owner')),
         '原路由或创建记录改变')
    need(all(audit.eq(report[k],0) for k in ('target_wait','runtime_wait','server_exit','sidecar_wait','provider_wait',
         'cli_wait','remaining','job_terminated')) and report['job_active']==1 and report['samples']>0 and
         not any(report.get(k) for k in ('target_forced','cli_forced','forced')) and
         report['post_input']==report['end_input'],'退出等待或输入不符')
    need(fresh_profile((folder/'runtime-start.stderr').read_bytes()) and not (folder/'runtime-tail.stderr').read_bytes()
         and digest(slot/'A.PCB')==plan['board'],'诊断或输入异常')
    ready,ids = route['ready'],route['identities']
    runtime = ready['runtimeId']
    need(ready['pid']==report['server']==ids['runtime']['pid']==report['runtime']['pid']
         and ids['runtime']['birth']==report['runtime']['birth'] and ids['runtime']['image']==data['node']
         and ready['endpoint']==rf"\\.\pipe\orca-{ready['pid']}-{runtime[:4]}"
         and ids['sidecar']['image']==data['node'] and report['launcher']['image']==data['slot']['bin/orca.exe'],
         '实例、管道或映像变化')
    hello = read(slot/'hello.raw')
    caps(audit,mode,hello,read(folder/'response-1.raw'),runtime)
    need(audit.eq(read(folder/'request-1.raw'),dict(tool='handshake',requestId=1)) and
         (folder/'provider-ready.raw').read_bytes().strip()==b'{"ready":true}' and
         report['qpc_hz']==10_000_000 and digest(root/'bin/runtime.ps1')==data['script'] and
         digest(root/'bin/read-clock.node')==data['clock'] and digest(root/'bin/orca.exe')==data['slot']['bin/orca.exe'],
         '原握手、时钟或本槽文件有变')
    low = report['runtime_start_ns']//100
    high = report['runtime_wait_ns']//100
    hello_qpc,_,_ = trace(root,1,report,hello,'computer.capabilities',low,high)
    need(audit.eq(hello_qpc,report['handshake_qpc']),'原握手时钟不符')
    chain = mode=='chain'
    seq = phases(mode)
    continuation = mode=='continuation'
    finish = mode=='finish'
    transition = mode=='transition'
    dual = mode=='discard' or continuation or finish or transition
    if continuation or finish or transition:
        from p2_continuation import image_stage,observations,review_observation
        if transition:
            from p2_transition import transition_sequence
            seq = transition_sequence(seq)
        elif finish:
            from p2_finish import finish_sequence
            seq = finish_sequence(seq)
        else:
            seq = observations(seq)
        reviewed,image_history = None,[]
    closed = lifecycle(root,ids,frame_count(mode))
    order([report['target_start_ns'],report['runtime_start_ns'],closed['started']*100,closed['exited']*100,
           closed['closed']*100,report['runtime_wait_ns'],report['children_wait_ns'],report['target_wait_ns']])
    target = report['target']
    need(target['sha256']==data['probe'] and target['original_handle'] is True and target['image']==plan['argv'][0] and
         all(audit.integer(target[k]) for k in ('pid','birth','handle')),'原目标身份不符')
    records = audit.marks((slot/('selection.jsonl' if mode=='select' else 'qt.jsonl')).read_bytes())
    order([r['ms']+1 for r in records])
    members = {'target':target}
    stamp,prior = report['input_stamp'],0
    results = []
    previous = None
    snapshots = set()
    field_ids = None
    for action,phase,n in seq:
        item = read(slot/(phase+'.json'))
        need((action,phase,n)==(item['action'],item['phase'],item['frame']),'阶段顺序错误')
        m = item['marks']
        need(prior<m['start'] and m['post']<closed['exited'],'阶段重叠或桥过早退出')
        prior = m['post']
        observation = phase.endswith('-image') or phase=='authorize'
        stage = image_stage(mode,phase) if observation else phase
        before,after,final = [item[k] for k in ('before','after','final')]
        stable(audit,before,after,final)
        need(before['stamp']==stamp,'阶段间有外部输入')
        if transition:
            from p2_transition import check_previous
            check_previous(audit,previous,before)
        elif finish:
            from p2_finish import check_previous
            check_previous(audit,previous,before)
        elif dual:
            from p2_discard import check_link
            check_link(previous,before)
        elif previous:
            if chain or mode=='values':
                stable(audit,previous,before)
            need(before['qt']['keys']==previous['qt']['keys'] and before['hwnd']==previous['hwnd'] and
                 before['windows']==previous['windows'] and before['threads']==previous['threads'] and
                 before['qt']['ms']>=previous['qt']['ms'],'两键之间窗口或身份跳变')
        if ((continuation or transition) and n in (3,4)) or ((continuation or finish or transition) and not observation):
            stable(audit,reviewed,before)
        states = [before,after,final]
        if not observation:
            previous = post = item['post']
            stamp = post['stamp']
            states.append(post)
        for state in states:
            is_post = not observation and state is post
            check_phase = following(mode,action) if is_post else stage
            Step.check_state(audit,action,check_phase,state,target,is_post,mode=mode,waiting=(continuation or transition) and observation and n in (2,3))
            need(state['qt'] in records,'缺同次 Qt 记录')
        for row in records:
            clock = 'qpc' if chain or dual else 'ms'
            if before['qt'][clock]<=row[clock]<=final['qt'][clock]:
                stable(audit,before,dict(before,qt=row))
        hwnd = before['hwnd']
        def blob(suffix):
            return audit.file_bytes(slot/(phase+'.'+suffix))
        for k in (('cli','reader') if observation else ('cli','reader','action')):
            info = item['processes'][k]
            helper = k=='reader'
            argv = [plan['reader'],phase,'batch'] if helper else [str(root/'bin/orca.exe'),'--p2-once']
            if helper and dual:
                from discard_sample import reader_args
                argv = list(map(str,reader_args(Path(plan['reader']),stage,transition=transition)))
            ready_line = f"{stage}-batch:{info['pid']}:query=false\r\n".encode() if helper else b'p2-ready:no-query\n'
            need(info['argv']==argv and info['image']==argv[0] and info['original_handle'] is True and
                 not info.get('forced') and blob(k+'.ready')==ready_line,'预热身份或原回执异常')
            audit.positive_wait(info,blob(k+'.stderr'))
            members[phase+'.'+k] = info
        def response(k,frame,method,guard):
            cli = audit.decode(blob(k+'.raw'))
            times,q,r = trace(root,frame,report,cli,method,m[k+'_publish'],m[k+'_first'])
            label = guard['phase']
            need(times==item[k+'_qpc'] and cli['_meta']['runtimeId']==runtime and
                 read(folder/(label+'.sent'))==guard==read(folder/(label+'.guard')),'阶段帧或时间不符')
            for catalog in ('worktrees','folderWorkspaces'):
                cat = read(folder/f'catalog-{frame-1}-{catalog}.json')
                need(cat['empty'] is True and cat['runtimePid']==ready['pid'] and
                     m[k+'_publish']<=cat['received']<=times['runtime_received'],'目录查询不符')
            return audit.decode(q),audit.decode(r),cli
        pid = target['pid']
        common = dict(hwnd=hwnd,target=str(pid),provider=ids['provider']['pid'],sidecar=ids['sidecar']['pid'])
        if finish or transition:
            common['main'] = int(before['qt']['main'])
        if transition:
            common['control'] = int(before['qt']['control'])
        req,reply,cli = response('cli',n,'computer.getAppState',dict(common,phase=phase,frame=n))
        view = audit.decode(blob('reader.raw'))
        snap = reply['snapshot']
        if observation:
            reviewed,result = review_observation(audit,root,slot,report,item,view,req,reply,cli,records,
                                                 snapshots,image_history)
            results.append(result)
            continue
        if finish or transition:
            if transition:
                from p2_transition import transition_binding as finish_binding,transition_frame as finish_frame
            else:
                from p2_finish import finish_binding,finish_frame
            xy,extra = finish_binding(audit,before,target,slot/'A.PCB',view,req,reply,cli,n)
            label,method = action,'computer.click'
        elif dual:
            from p2_discard import discard_binding,check_frame
            xy,extra = discard_binding(audit,before,target,slot/'A.PCB',view,req,reply,cli,n,continuation=continuation)
            label,method = action,'computer.click'
        elif action=='select':
            qt = before['qt']['selection'] if chain else before['qt']
            xy = initial(audit,target,hwnd,slot/'A.PCB',qt,view,req,reply,cli,chain=chain)
            label,method,extra = 'select','computer.click',dict(x=xy[0],y=xy[1])
        elif action=='commit':
            from p2_commit import commit_binding,check_commit_frame,check_events,check_pair
            xy,extra = commit_binding(audit,before,target,slot/'A.PCB',view,req,reply,cli,chain=chain)
            label,method = 'commit','computer.click'
        else:
            from p2_keys import check_read,check_key_receipt
            check_read(audit,phase,before,target,slot/'A.PCB',view,req,reply,cli,n,values=chain or mode=='values',chain=chain)
            xy,extra,method = binding(action,snap,before['qt'])
            label = action+'-key'
        proof = grant(action,snap['snapshotId'],target,hwnd,xy,before['threads'][0],m['start'],before['stamp'])
        need(blob('reader.args')==f"{phase}:{pid}:{target['birth']}:{hwnd}\n".encode() and
             blob('cli.args')==arguments(None,pid,hwnd) and blob('action.args')==arguments(action,pid,hwnd,xy)
             and (root/(label+'.used')).read_bytes()==proof and not (root/(label+'.once')).exists(),'原请求或消费不符')
        req,res,out = response('action',n+1,method,dict(common,phase=label,frame=n+1,**extra))
        issued = int((folder/(label+'.qpc')).read_bytes())
        need(item['issued']==issued and item['action_qpc']['provider_sent']<=issued<=item['action_qpc']['provider_received'],
             '动作时间不在原桥等待区间')
        if chain or dual or mode=='values':
            if not dual:
                field_ids = check_continuity(field_ids,snap,before['qt'])
            for native in (snap,res['snapshot']):
                ident = native['snapshotId']
                need(audit.text(ident) and ident not in snapshots,'跨阶段代次复用')
                snapshots.add(ident)
        if finish or transition:
            finish_frame(audit,snap,req,res,out,runtime,n+1,folder,issued)
        elif dual:
            check_frame(audit,snap,req,res,out,runtime,n+1,folder,issued,continuation=continuation)
        elif action=='select':
            a,b = before['qt'],post['qt']
            receipt(audit,snap,xy,req,res,out,runtime,a['selection'] if chain else a,b['selection'] if chain else b,chain=chain)
            if not chain:
                qt_state(audit,records[-1],pid,hwnd,True)
        elif action=='commit':
            check_commit_frame(audit,snap,before['qt'],req,res,out,runtime,n+1)
            check_pair(audit,folder,snap,req,res,issued)
            if chain:
                from p2_chain import check_chain
                check_chain(audit,records,slot,folder)
            else:
                check_events(audit,records,item,folder)
        elif chain or mode=='values':
            check_transition(audit,action,snap,req,res,out,runtime,before,post,n+1,chain=chain)
        else:
            check_key_receipt(audit,action,snap,req,res,out,runtime,before,post,n+1)
        results.append(dict(action=action,nodes=len(view['rows']),**timing(m,report['qpc_hz'],issued)))
    need(stamp==report['post_input'],'末次输入标记不符')
    if dual:
        if transition:
            from p2_transition import check_log
        elif finish:
            from p2_finish import check_log
        else:
            from p2_discard import check_log
        check_log(audit,records,slot,folder)
    if mode in ('keys','values'):
        from p2_keys import check_end
        check_end(records,values=mode=='values')
    counts = event_counts(report['job_events'],report['job_children'],report['job_owner'])
    roles = [*members.values(),*ids.values(),report['launcher']]
    need(report['members']=={k:[item[f] for f in ('pid','birth','handle')] for k,item in members.items()}
         and len({(v['pid'],v['birth']) for v in roles})==len(roles) and
         all(counts.get(pid,0)>=num for pid,num in Counter(v['pid'] for v in roles).items()),'作业与原句柄不符')
    result = dict(run=name,stages=results,children=sum(counts.values()),remaining=0,dispatch_allowed=False)
    if not creator:
        if dual:
            from discard_outer import verify_outer
            verify_outer(audit,name,sha,report)
        if finish or transition:
            need(audit.eq(read(BASE/(name+'.operator.once')),dict(plan=sha,session=report['session'])) and
                 audit.file_bytes(BASE/(name+'.operator.exit'))==b'0','缺独立操作者的原计划或外层成功退出记录')
        need(audit.eq(read(slot/'audit.json'),result),'与现场结算不符')
    return result


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mode',choices=BUILDS,required=True)
    parser.add_argument('--run',required=True)
    parser.add_argument('--plan-hash',required=True)
    args = parser.parse_args()
    print(json.dumps(review(args.mode,args.run,args.plan_hash),ensure_ascii=False,indent=2))
