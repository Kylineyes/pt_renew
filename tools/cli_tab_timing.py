"""EX-030 独立首帧计时对照。只跑离屏合成确认，Windows 主体固定链接关闭入口。"""
from contextlib import ExitStack
import os
from pathlib import Path
import re
from statistics import median
import sys
import time

SELF = Path(__file__).resolve()
sys.path.insert(0,str(SELF.parent))
import cli_tab_visible as base
from cli_tab_joint import Child, bind_job, dump
from cli_tab_sampler import STAGES, MODES, run, preload, compile_reader
from build import replace_once
from h2_candidate import ROOT, parse, pinned, read, require, sha
from h2_ownership import compact, same, tick, validate_clock

PROVIDER = SELF.parent/'ex030_provider'
BUILD = base.BUILD.with_name('ex030-cli-tab-timing')
BASE = base.BASE.with_name('cli-tab-timing')
LIMIT = 5_000_000
# 复现首批末守卫时刻，不使用任何旧许可、读窗原帧或旧动作。
DELAY = 4_916_538
TRIALS = 12


def generated():
    # 原采样器和主体均是既有证据的输入。只在新构建目录生成副本，原锚点不唯一即停止。
    sampler = read(PROVIDER/'CliTabSampler.h').decode()
    for old,new in [
        ('#include <QElapsedTimer>', '#include <QElapsedTimer>\n#include "CliTabTimed.h"'),
        ('QByteArray("uia:")', 'QByteArray(protocol)'),
        ('    const auto prefix=', '''#ifdef PT_TIMING_OFFLINE
    constexpr auto protocol="timing:";
#else
    constexpr auto protocol="uia:";
#endif
    const auto prefix='''),
        ('    QByteArray received;', '''    TabWait wait;
    const auto published=TabWait::tick();
    QByteArray received;'''),
        ('        QTest::qWait(2);', '        if (!wait.pause()) return false;'),
        ('        char buf[160];','        const auto seen=TabWait::tick();\n        char buf[160];'),
        ('        received.append(buf,size);','        const auto readAt=TabWait::tick();\n        received.append(buf,size);'),
        ('        const auto after=snapshot(window);','''        const auto before=TabWait::tick();
        const auto after=snapshot(window);
        const auto stamps=wait.measurements(published,seen,readAt,before,TabWait::tick());'''),
        ('{"rejected",row["phase"]}', '{"timing",stamps},{"rejected",row["phase"]}'),
        ('{"ack",QString::fromLatin1(digest)}','{"timing",stamps},{"ack",QString::fromLatin1(digest)}'),
        ('if (!QueryPerformanceCounter(&now) || now.QuadPart>=expires) return false;', '''if (!QueryPerformanceCounter(&now)) return false;
        if (now.QuadPart>=expires) {
            const QJsonObject failure{{"timing",stamps},{"after",after},{"rejected",row["phase"]},
                                      {"ms",clock.elapsed()},{"expired",QString::number(now.QuadPart)}};
            writeSample(QJsonDocument(failure).toJson(QJsonDocument::Compact));
            return false;
        }''')]:
        sampler = replace_once(sampler,old,new)
    body = read(PROVIDER/'CliTabFocusTest.cpp').decode()
    # 仅在编译离屏采样函数时复用 500 ms 和双摘要验证。平台入口仍只接受 offscreen。
    body = replace_once(body,'#include "CliTabSampler.h"','''#ifdef PT_TIMING_OFFLINE
#define PT_TAB_WINDOWS
#endif
#include "TimedSampler.h"
#ifdef PT_TIMING_OFFLINE
#undef PT_TAB_WINDOWS
#endif''')
    return {'TimedSampler.h':sampler.encode(),'TimedFocus.cpp':body.encode()}


def reader_source(image,digest):
    code = base.source(image,digest).decode()
    # 不提前访问 UIA。保持原有 begin、finish、焦点及完整属性检查，细分首次调用。
    for anchor,label in [('string line=Console.ReadLine();','lineAt'),('thread.ToString()==parts[4]);','parsedAt'),
                         ('Identity();var nativeStart=Native();','nativeAt'),('var root=E.FromHandle(hwnd);','rootAt'),
                         ('var start=Focus();','focusAt'),('double built=timer.Elapsed.TotalMilliseconds;','cacheAt'),
                         ('double walked=timer.Elapsed.TotalMilliseconds;','walkAt'),('var end=Focus();','focusEndAt'),
                         ('var nativeEnd=Native();','nativeEndAt')]:
        code = replace_once(code,anchor,anchor+'long '+label+'=Stopwatch.GetTimestamp();')
    code = replace_once(code,'Identity();var nativeStart=Native();',
                        'Identity();long identityAt=Stopwatch.GetTimestamp();var nativeStart=Native();')
    code = replace_once(code,'query=true,begin,finish=',
        'query=true,steps=new[]{lineAt,parsedAt,identityAt,nativeAt,rootAt,begin,focusAt,cacheAt,walkAt,focusEndAt,nativeEndAt},begin,finish=')
    return code.encode()


def paths(name):
    require(re.fullmatch('v[1-9][0-9]{0,3}',name),'批号不符')
    slot,dest = BASE/name,BUILD/name
    require(slot.resolve(strict=True)==slot and dest.resolve(strict=True)==dest,'目录重定向')
    return slot,dest


def manifest(slot,dest):
    files = parse(read(slot/'files.json'))
    paths = {Path(item['Path']):item['Hash'].lower() for item in files}
    required = {SELF,SELF.with_name('build-cli-tab-timing.ps1'),ROOT/'tests/FileDialogTestEnvironment.h',
                *(PROVIDER/p for p in ('CliTabSampler.h','CliTabFocusTest.cpp','CliProbeCommon.h','CliTabClosed.cpp','CliTabTimed.h')),
                *(dest/p for p in ('TimedSampler.h','TimedFocus.cpp','timing.exe','tab-closed.exe')),
                *(ROOT/'build/ex030-target'/p for p in ('pt_ui.lib','pt_core.lib','pt_geometry.lib'))}
    require(len(files)==len(paths) and paths.keys()==required,'来源集合错误')
    for path,digest in paths.items():
        pinned(path,digest)
    for name,data in generated().items():
        require(read(dest/name)==data,'派生源码变化')
    return paths


def cases():
    for i in range(TRIALS):
        for kind in (('control','timer') if i%2==0 else ('timer','control')):
            yield f'{kind}-{i:02}',kind,'letter-b',DELAY
    for mode in MODES:
        yield 'fast-'+mode,'timer',mode,0
    for fault in ('duplicate','wrong','missing'):
        yield fault,'timer','letter-b',None


def request(raw, seq, fault):
    digest = sha(b'no-window:'+raw)
    ack = f'timing:{seq}:{sha(raw)}:{digest}\n'.encode()
    if fault=='wrong':
        return ack.replace(b':1:',b':2:')
    return ack*2 if fault=='duplicate' else ack


def exercise(job,slot,dest,env,name,kind,mode,delay):
    logs = {}
    with ExitStack() as stack:
        child = Child(stack,job,slot,name,dest/'timing.exe',[mode],dict(env,PT_TIMING_WAIT=kind),logs)
        log = child.log
        log.update(kind=kind,delay=delay,exchanges=[])
        try:
            for seq,stage in enumerate(STAGES,1):
                raw = child.receive(time.perf_counter_ns()+4_000_000_000)
                qt = parse(raw)
                require(qt['phase']==stage and qt['seq']==seq and qt['tree']['pid']==child.proc.pid
                        and qt['platform']=='offscreen' and qt['birth']==str(log['birth']), '非原离屏帧')
                start = int(qt['qpc'])
                record = dict(arrived=tick())
                log['exchanges'].append(record)
                if name=='missing':
                    child.proc.wait(timeout=3)
                    break
                data = request(raw,seq,name)
                if seq==1 and delay:
                    time.sleep(max(0,start+delay-tick())/10_000_000)
                record['sent'] = tick()
                if record['sent']>=start+LIMIT:
                    record['withheld'] = True
                    child.proc.wait(timeout=3)
                    break
                child.send(data)
                record.update(written=tick(),digest=sha(data))
                if delay is None:
                    break
                final = parse(child.receive(time.perf_counter_ns()+2_000_000_000))
                record['returned'] = tick()
                if 'rejected' in final:
                    break
                require(final['ack']==sha(raw) and final['uia']==sha(b'no-window:'+raw)
                        and same(final['after'],qt['tree']), '结束投影错误')
                record['verified'] = tick()
                if record['verified']>=start+LIMIT:
                    break
        finally:
            child.finish()
            dump(slot/(name+'.json'),log)


def check_pair(raw,final,clock,kind,seq):
    qt,end = parse(raw),parse(final)
    timing = end['timing']
    start = int(qt['qpc'])
    require(timing['control'] is (kind=='control') and timing['count']>0 and timing['longest']>0
            and same(qt['tree'],end['after']) and clock['digest']==sha(request(raw,seq,'')), '对照、原文或结束投影错误')
    # WriteFile 返回与另一进程读完没有必然先后，不以 flush 时间作为管道到达时间。
    order = [start,timing['published'],timing['lastStart'],timing['lastWake'],timing['seen'],
             timing['readAt'],timing['before'],timing['after'],clock['returned']]
    require(all(type(x) is int for x in order) and order==sorted(order) and
            start<=clock['arrived']<=clock['sent']<start+LIMIT and clock['sent']<=timing['seen']
            and clock['sent']<=clock['written']<=clock['returned'], '交接时序错误')
    if 'rejected' in end:
        require(end['rejected']==qt['phase'] and 'ack' not in end and 'verified' not in clock and
                (end['ms']>=500 or int(end.get('expired',0))>=start+LIMIT), '非超时拒绝')
        outcome = 'qt-late'
    else:
        require(end['ack']==sha(raw) and end['uia']==sha(b'no-window:'+raw) and end['seq']==seq
                and end['focus']==qt['focus'] and timing['after']<=int(end['qpc'])<start+LIMIT
                and int(end['qpc'])<=clock['returned']<=clock['verified'] and 0<=end['ms']<500,'非原结束回执')
        outcome = 'ok' if clock['verified']<start+LIMIT else 'parent-late'
    return dict(outcome=outcome, count=timing['count'],send=(clock['sent']-start)/10000,
                wake=(timing['seen']-clock['sent'])/10000, longest=timing['longest']/10000,
                snapshot=(timing['after']-timing['before'])/10000,elapsed=(clock.get('verified',clock['returned'])-start)/10000)


def replay(slot,image,name,kind,mode,delay):
    log = parse(read(slot/(name+'.json')))
    rows = read(slot/(name+'.out')).splitlines()
    require(log['image']==image and log['kind']==kind and log['args']==[mode] and log['delay']==delay and
            log['same_user'] is log['medium'] is log['eof'] is True and not log['forced'] and not log['extra']
            and log['wait_handle']==log['handle'] and log['wait_object']==log['object'] and 'close_error' not in log,
            '进程身份、输出或等待错误')
    result = []
    for i,clock in enumerate(log['exchanges']):
        raw = rows[2*i]
        qt = parse(raw)
        require(qt['mode']==mode and qt['seq']==i+1 and qt['phase']==STAGES[i] and qt['platform']=='offscreen'
                and qt['tree']['pid']==log['pid'] and qt['birth']==str(log['birth']), '阶段或原进程变化')
        if delay is None or clock.get('withheld'):
            require(i==0 and len(rows)==1 and len(log['exchanges'])==1 and log['wait']==10,'异常后仍继续')
            if clock.get('withheld'):
                require(clock['sent']>=int(qt['qpc'])+LIMIT and 'written' not in clock,'超时后仍发送')
                return [dict(outcome='withheld')]
            if name=='missing':
                require('sent' not in clock and log['ended']>=100*(int(qt['qpc'])+LIMIT),'未等到超时')
            else:
                require(clock['digest']==sha(request(raw,1,name)), '非原反例')
            return []
        result.append(check_pair(raw,rows[2*i+1],clock,kind,i+1))
    require(result and len(rows)==2*len(result) and all(r['outcome']=='ok' for r in result[:-1]), '帧数或拒绝次序错误')
    if result[-1]['outcome']=='ok':
        require(len(result)==len(STAGES) and log['wait']==0, '缺完整九阶段或原等待非零')
    else:
        require(len(result)==1 and delay==DELAY and log['wait'] in (10,11), '非首帧时限反例')
    return result


def audit(slot,dest):
    files = manifest(slot,dest)
    bindings = parse(read(slot/'reader.json'))
    code = reader_source(dest/'tab-closed.exe',files[dest/'tab-closed.exe'])
    require(bindings['query'] is False and pinned(dest/'KeyReader.cs',bindings['source'])==code,'读端派生错误')
    pinned(dest/'keys-read.exe',bindings['image'])
    for name,expected in [('closed',33)]+[('reader-'+s,24) for s in STAGES]:
        log = parse(read(slot/(name+'.json')))
        expected_line = b'' if name=='closed' else f"{name[7:]}-batch:{log['pid']}:query=false\n".encode()
        require(log['wait']==expected and not log['forced'] and not log['extra'] and log['eof'] is True
                and not read(slot/(name+'.err')) and read(slot/(name+'.out'))==expected_line,'预热或关闭入口异常')
    return {args[0]:replay(slot,files[dest/'timing.exe'],*args) for args in cases()}


def main(action,version):
    slot,dest = paths(version)
    if action=='derive':
        for name,data in generated().items():
            with (dest/name).open('xb') as out:
                out.write(data)
        return
    if action=='test':
        validate_clock()
        require(os.environ.get('QT_QPA_PLATFORM')=='offscreen','仅限离屏')
        files = manifest(slot,dest)
        image = dest/'tab-closed.exe'
        code = reader_source(image,files[image])
        compile_reader(dest,os.environ.copy(),keys_source=code)
        reader = dest/'keys-read.exe'
        dump(slot/'reader.json',dict(query=False,source=sha(code),image=sha(read(reader))))
        run(slot,image,['letter-b'],'closed',33,lambda *_:None)
        for stage in STAGES:
            run(slot,reader,[stage,'batch'],'reader-'+stage,24,preload(stage))
        job = bind_job()
        for args in cases():
            exercise(job,slot,dest,os.environ.copy(),*args)
            result = replay(slot,files[dest/'timing.exe'],*args)
            print(args[0],result[:1],flush=True)
    require(action in ('audit','test'),'只允许构建、离屏对照及回放')
    results = audit(slot,dest)
    for kind in ('control','timer'):
        rows = [v[0] for k,v in results.items() if k.startswith(kind+'-')]
        measured = [r for r in rows if 'wake' in r]
        print(kind,'首帧通过',sum(r['outcome']=='ok' for r in rows),'/',len(rows),'有测量',len(measured))
        for key in ('send','wake','longest','snapshot','elapsed'):
            data = [r[key] for r in measured]
            if data:
                print(key,'最小／中位／最大 ms',min(data),median(data),max(data))


if __name__=='__main__':
    require(len(sys.argv)==3,'需要操作与批号')
    main(*sys.argv[1:])
