"""只读重算 P2 历史首图各段。并行读取只计算关键路径，缺失的时钟不补值。"""
import json
from pathlib import Path
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from h2_candidate import parse, read, require, sha
from h2_dual import HZ
from h2_entry_check import compact
from h2_ownership import same
from h2_replay import CATALOG, order
from p2_continuation import original_png, regular
from read_main import load_checks
from test_h2_channel import BASE, LATE

RUNS=dict(cold='ex030-53ca245f1f0241d5b8ec626e15dfab7a',warm='ex030-987b82a9d6a747b896752452abb722c8',
          managed='ex030-b876a5404e8f478ca45f13ce3da88b4a',late=LATE.parent.name)
LABELS={2:'before-image',4:'after-image',7:'control-image',10:'exit-image'}
POINTS=('guard_entry','thread_entry','snapshot_entry','tree_entry','screenshot_entry','validation_entry','validated')


def intervals(m,clocks,points,*,cold=False):
    """每段用结束点命名，单位 100 ns。reader 和 CLI 取最晚完成者，不相加。"""
    times={k:m[k] for k in ('start','guard','cli_publish')}
    times.update(clocks)
    for key in ('cli','reader'):
        t=lambda k:m[key+'_'+k]
        order(t('ready'),m['start'],m['guard'],t('publish'),t('first'),t('stdout_eof'))
        for k in ('waited','stderr_eof','stdout_eof'):
            order(t('publish'),t(k))
            if not cold or key!='cli':
                order(t(k),t('complete'))
    order(m['cli_publish'],m['reader_publish'])
    if points:
        require(len(points)==len(POINTS),'首图七个内部时钟不全')
        order(clocks['provider_sent'],*points,clocks['provider_received'])
    times.update(cli_first=m['cli_first'],cli_stdout_eof=m['cli_stdout_eof'])
    if cold:
        require('joined' not in m and 'checked' not in m and 'cli_complete' not in m,'冷启动不应补齐汇合')
        times['cli_waited']=m['cli_waited']
    else:
        times.update(cli_complete=m['cli_complete'],both_complete=max(m['cli_complete'],m['reader_complete']),
                     joined=m['joined'],checked=m['checked'])
        if 'request' in m:
            times['request']=m['request']
        if 'image_published' in m:
            times['image_published']=m['image_published']
    order(*times.values())
    return dict(zip(list(times)[1:],[b-a for a,b in zip(times.values(),list(times.values())[1:])]))


def picture(batch,n):
    name=RUNS[batch]
    slot=BASE/name
    root=LATE.parent.parent/name
    trace=root/'trace'
    phase=LABELS[n]
    hashes={}
    def get(p,raw=False):
        data=read(regular(p))
        hashes[('slot/' if p.parent==slot else 'trace/')+p.name]=sha(data)
        return data if raw else parse(data)
    route=get(slot/'route.json')
    row=get(slot/(phase+'.json'))
    marks=row['marks']
    passed=batch=='late'
    require(route['qpc_hz']==HZ and route['run']==name and route['passed'] is passed and
            route['dispatch_allowed'] is False and route['target_wait']==(0 if passed else 10) and
            row['frame']==n and row['phase']==phase,'混批或历史结论变化')
    for k in ('reader','cli'):
        proc=row['processes'][k]
        require(same(route['members'][phase+'.'+k],[proc[v] for v in ('pid','birth','handle')]) and
                proc['original_handle'] is True and proc['timeout'] is (batch=='cold' and k=='cli') and
                same(proc['wait'],0) and not get(slot/(phase+'.'+k+'.stderr'),True),'缺原等待、错误流或错误认定超时')
    view,cli=[get(slot/(phase+'.'+k+'.raw')) for k in ('reader','cli')]
    req,reply=[get(trace/f'{k}-{n}.raw') for k in ('request','response')]
    rpc,sent,received=[get(trace/f'{k}-{n}.json') for k in ('rpc','sent','received')]
    guard=get(trace/(phase+'.sent'))
    ids=route['identities']
    hwnd=row['before']['hwnd']
    target=route['target']
    require(view['pid']==target['pid'] and view['birth']==target['birth'] and view['hwnd']==hwnd and
            same(req,dict(tool='get_app_state',requestId=n,windowId=hwnd,app='pid:'+str(target['pid']),
                          noScreenshot=False,restoreWindow=False)) and reply['ok'] is cli['ok'] is True and
            reply['requestId']==n and guard['hwnd']==reply['snapshot']['windowId']==hwnd and
            guard['phase']==phase and guard['frame']==n and guard['target']==str(target['pid']) and
            reply['snapshot']['snapshotId']==cli['result']['snapshot']['id'] and cli['id']==rpc['cliId'] and
            cli['_meta']['runtimeId']==route['ready']['runtimeId'] and rpc['runtimePid']==ids['runtime']['pid'] and
            all(sent[k+'Pid']==received[k+'Pid']==guard[k]==ids[k]['pid'] for k in ('provider','sidecar')),
            '进程、窗口或快照不一致')
    png=original_png(load_checks()[0],root,cli,reply['snapshot'],hwnd)
    hashes['cli.png']=sha(png)
    clocks={}
    for key,method in CATALOG.items():
        catalog=get(trace/f'catalog-{n-1}-{key}.json')
        require(same(catalog,dict(method=method,runtimePid=rpc['runtimePid'],empty=True,received=catalog['received'])),
                '目录查询有内容或不是本运行时')
        clocks[key]=catalog['received']
    recorded=dict(runtime_received=rpc['runtime_received'],provider_sent=sent['provider_sent'],
                  provider_received=received['provider_received'])
    if batch!='cold':
        require(same(recorded,row['cli_qpc']),'槽内和通道时钟不一致')
    clocks.update(recorded)
    points=[]
    if n==2 and batch in ('managed','late'):
        points=[int(v) for v in get(trace/'first-read.qpc',True).split(b',')]
        require(len(points)==7,'缺少完整首图分段')
    require(('request' in marks)==(batch in ('managed','late')) and ('image_published' in marks)==passed and
            'image_ready' not in marks,'不能用旧时钟推断完整就绪')
    if 'request' in marks:
        item=get(slot/(phase+'.request.json'))
        require(get(slot/(phase+'.png'),True)==png and item['sha256']==sha(png) and item['qpc']==marks['request']
                and item['rpc']==cli['id'] and item['snapshot']==reply['snapshot']['snapshotId'],'原图或请求变化')
    if passed:
        require(get(slot/(phase+'.request.ready'),True)==str(marks['image_published']).encode(),'就绪标记内容不符')
    segments=intervals(marks,clocks,points,cold=batch=='cold')
    start=marks['start']
    return dict(batch=batch,frame=n,digest=sha(compact(hashes)),segments=segments,
                provider_points=[p-start for p in points],reader_complete=marks['reader_complete']-start,
                joined=marks['joined']-start if 'joined' in marks else None,
                last=list(segments)[-1],elapsed=sum(segments.values()),image_ready=None,dispatch_allowed=False)


def history():
    return [picture(batch,n) for batch in RUNS for n in (LABELS if batch=='late' else (2,))]


if __name__=='__main__':
    print(json.dumps(history(),ensure_ascii=False,indent=2))
