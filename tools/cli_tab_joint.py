"""独立页签采样的联合进程联测。固定离屏目标；没有可见入口，不把离屏编号提交给 UIA。"""
from contextlib import ExitStack
from ctypes import wintypes
import json
import os
from pathlib import Path
from queue import Empty, Queue
import re
import subprocess as sp
import sys
from threading import Thread
from time import perf_counter_ns as tick

sys.path.insert(0, str(Path(__file__).resolve().parent))
from cli_tab_sampler import STAGES, MODES, birth, collect, compile_reader, derive
import h2_ownership as owner
from audit_cli_tab_sampler import offline
from guest_probe import bind_job
from h2_candidate import ROOT, WAVE, parse, pinned, read, require, sha
from pve_probe import lock_file
from pve_witness import JobEvents, event_counts, identify

SELF = Path(__file__).resolve()
BASE = WAVE / 'ex030-orca/pve/p2/transition/cli-tab-joint'
BUILD = ROOT / 'build/ex030-cli-tab-joint'
TARGET = ROOT / 'build/ex030-cli-tab-sampler/v4/sampler.exe'
TARGET_SHA = 'c2fdf789c04e578e9c3e77bfde7670e20a85abcddae3a27b576eadc988c252c7'
QT = Path.home() / 'scoop/apps/qt6-msvc/6.12.0'
FAULTS = ('wrong-birth', 'wrong-seq', 'withhold')
CASES = MODES + FAULTS
NS = 1_000_000_000


def dump(path, data):
    with path.open('x', encoding='utf-8') as f:
        json.dump(data, f, ensure_ascii=False, indent=2)


def replace_unused_window_code(source):
    # 本批只需批量缓存预热。移除窗口、焦点和树读取方法，避免离屏请求误入读窗路径。
    start = source.index('    [StructLayout')
    end = source.index('    static readonly string image=')
    source = source[:start]+'    static int pid; static long birth; static uint thread;\n'+source[end:]
    source = source[:source.index('    static List<Dictionary')] + source[source.index('    static void Check'):]
    source = source[:source.index('    static void Identity()')] + source[source.index('    [MTAThread]'):]
    return source.replace('        cached=args[1]=="batch";', '')


def reader_code():
    # 复用原读端预热、参数及映像核对。替换整个请求处理段，不保留可调用的读窗分支。
    source = derive(TARGET, TARGET_SHA).decode('utf-8')
    marker = "        var parts=line.Split(':');"
    require(source.count(marker) == 1, '独立读取器锚点变化')
    prefix = source.split(marker)[0].replace('args[1]!="batch"', 'args[1]!="offline"')
    prefix = replace_unused_window_code(prefix)
    return (prefix + '''        var packet=json.Deserialize<Dictionary<string,object>>(line);
        var raw=Convert.FromBase64String((string)packet["raw"]);
        string digest;
        using(var hash=SHA256.Create()) digest=BitConverter.ToString(hash.ComputeHash(raw)).Replace("-","").ToLowerInvariant();
        Check(digest==(string)packet["digest"]);
        var row=json.Deserialize<Dictionary<string,object>>(Encoding.UTF8.GetString(raw));
        var tree=(Dictionary<string,object>)row["tree"];
        pid=(int)tree["pid"]; birth=long.Parse((string)row["birth"]);
        thread=Convert.ToUInt32(row["thread"]);
        int seq=Array.IndexOf(new[]{"loading","empty","tab","tab-settled","pre-b","dismissed","dismissed-settled","post-b","settled"},args[0])+1;
        Check(seq>0 && seq==(int)row["seq"] && seq==(int)packet["seq"] && args[0]==(string)row["phase"]);
        Check((string)row["platform"]=="offscreen" && pid==(int)packet["pid"] && birth==long.Parse((string)packet["birth"]));
        using(var p=Process.GetProcessById(pid)) {
            Check(!p.HasExited && p.StartTime.ToFileTimeUtc()==birth && String.Equals(p.MainModule.FileName,image,StringComparison.OrdinalIgnoreCase));
            Check(p.Threads.Cast<ProcessThread>().Count(t=>t.Id==thread)==1 && !p.HasExited);
        }
        Console.WriteLine(json.Serialize(new{stage=args[0],seq,pid,birth,thread,digest,query=false,reader=Process.GetCurrentProcess().Id}));
        return 0;
    }
}
''').encode('utf-8')


class Child:
    def __init__(self, stack, job, folder, tag, image, args, env, journal):
        self.log = journal[tag] = dict(args=args, wait=None, forced=False, started=tick())
        self.out = stack.enter_context((folder/(tag+'.out')).open('xb'))
        err = stack.enter_context((folder/(tag+'.err')).open('xb'))
        self.events = Queue()
        # 持有者已用 CREATE_NO_WINDOW，子进程共享该无窗控制台，三条流仍各自隔离。
        self.proc = sp.Popen([image, *args], cwd=folder, env=env, stdin=sp.PIPE, stdout=sp.PIPE, stderr=err)
        self.worker = Thread(target=collect, args=(self.proc,self.events), daemon=True)
        self.worker.start()
        stack.callback(self.finish)
        self.log.update(identify(wintypes.HANDLE(int(self.proc._handle)), image, job))
        self.log.update(handle=int(self.proc._handle), created=tick(), object=id(self.proc))
        require(self.proc.pid == self.log['pid'] and birth(self.proc) == self.log['birth'], '原进程身份不符')

    def receive(self, deadline):
        try:
            line = self.events.get(timeout=max(0, (deadline-tick())/NS))
        except Empty:
            raise ValueError('读取期限耗尽') from None
        require(line is not None, '原管道提前结束')
        self.out.write(line+b'\n')
        require(tick()<deadline, '管道记录迟到')
        return line

    def send(self, line):
        require(self.proc.poll() is None and self.proc.stdin.write(line)==len(line), '子进程未收到完整交接')
        self.proc.stdin.flush()

    def finish(self):
        if 'ended' in self.log:
            return
        try:
            self.proc.stdin.close()
        except OSError as error:
            self.log['close_error'] = error.errno
        try:
            self.log['wait'] = self.proc.wait(timeout=4)
        except sp.TimeoutExpired:
            self.log['forced'] = True
            self.proc.kill()
            self.log['cleanup'] = self.proc.wait(timeout=4)
        self.worker.join(timeout=2)
        self.proc.stdout.close()
        rest = []
        while not self.events.empty():
            rest.append(self.events.get_nowait())
        for raw in rest:
            if raw is not None:
                self.out.write(raw+b'\n')
        self.out.flush()
        self.log.update(eof=not self.worker.is_alive() and rest==[None], extra=sum(x is not None for x in rest),
                        ended=tick(), wait_handle=int(self.proc._handle), wait_object=id(self.proc))


def request(row, raw, identity, seq, case):
    from base64 import b64encode
    frame = dict(pid=identity['pid'], birth=str(identity['birth']), seq=seq,
                 raw=b64encode(raw).decode('ascii'), digest=sha(raw))
    require(row['tree']['pid']==frame['pid'] and row['birth']==frame['birth'] and row['seq']==seq
            and row['platform']=='offscreen' and row['phase']==STAGES[seq-1], '非原离屏样本')
    if seq==5 and case=='wrong-birth':
        frame['birth'] = str(identity['birth']+1)
    if seq==5 and case=='wrong-seq':
        frame['seq'] += 1
    return json.dumps(frame, separators=(',',':')).encode('ascii')+b'\n'


def expected_reply(row, digest, reader):
    return dict(stage=row['phase'], seq=row['seq'], pid=row['tree']['pid'], birth=int(row['birth']),
                thread=row['thread'], digest=digest, query=False, reader=reader['pid'])


def execute(stack, job, case, folder, dest, env, journal):
    readers = {}
    logs = journal['children']
    for stage in STAGES:
        child = readers[stage] = Child(stack,job,folder,stage,dest/'keys-read.exe',[stage,'offline'],env,logs)
        require(child.receive(tick()+4*NS)==f'{stage}-offline:{child.proc.pid}:query=false'.encode(), '读取器未就绪')
        child.log['ready'] = tick()
    mode = case if case in MODES else 'menu'
    target = Child(stack, job, folder, 'target', TARGET, [mode], env, logs)
    target.log['sent'] = []
    key = None
    for seq, stage in enumerate(STAGES, 1):
        raw = target.receive(tick()+4*NS)
        started = tick()
        row = parse(raw)
        deadline = started + 500_000_000
        current = (row['thread'], row['tree']['root'], row['main'])
        require(key in (None, current) and row['mode']==mode, '进程内主窗或模式变化')
        key = current
        child = readers[stage]
        packet = request(row, raw, target.log, seq, case)
        child.log.update(request=sha(packet), begin=started)
        if case=='withhold' and seq==5:
            # 有意不发第五次请求，持有原句柄直到目标自己的离屏超时退出。
            target.proc.wait(timeout=4)
            return
        child.send(packet)
        child.log['delivered'] = tick()
        if seq==5 and case in FAULTS:
            child.finish()
            require(child.log['wait']==31, '反例未拒绝')
            return
        reply = parse(child.receive(deadline))
        child.finish()
        require(child.log['wait']==0 and child.log['eof'] and (folder/(stage+'.err')).stat().st_size==0
                and reply==expected_reply(row,sha(raw),child.log), '读取器回执或原等待错误')
        line = f'offline:{seq}:{sha(raw)}\n'
        require(tick()<deadline, '离屏交接超时')
        target.send(line.encode('ascii'))
        child.log['ack'] = tick()
        target.log['sent'].append(line)
        end = parse(target.receive(deadline))
        require(end.get('ack')==sha(raw) and end['seq']==seq and end['after']==row['tree']
                and end['focus']==row['focus'], 'Qt 结束样本不一致')
        child.log['verified'] = tick()
        require(child.log['verified']<deadline, '离屏核验超时')


def review(folder, case, record):
    children = record['children']
    require(case in CASES and record['case']==case, '跨场景记录')
    build = parse(read(folder.parent/'build.json'))
    require(set(children)=={'target',*STAGES} and record['job_active']==1 and not record['job_terminated']
            and record['query'] is False and 'error' not in record, '作业成员或状态不符')
    counts = event_counts(record['job_events'],record['job_children'],record['job_owner'])
    require(len(counts)==len(children) and all(counts.get(p['pid'])==1 for p in children.values()), '作业事件不完整')
    require(set(counts)=={item['pid'] for item in children.values()}, '作业成员与原记录不匹配')
    for role,item in children.items():
        require(item['image']==(TARGET_SHA if role=='target' else build['reader']) and item['same_user'] is True
                and item['medium'] is True and item['session']==children['target']['session'], '映像、会话不符')
        require(item['handle']==item['wait_handle'] and item['object']==item['wait_object'] and item['eof'] is True
                and not item['extra'] and not item['forced'] and 'close_error' not in item
                and type(item['wait']) is int and item['started']<=item['created']<item['ended'], '原等待缺失或异常')
    target = children['target']
    lines = read(folder/'target.out').splitlines()
    positive = case in MODES
    completed = len(STAGES) if positive else 4
    require(target['args']==[case if positive else 'menu'], '目标参数与场景不符')
    require(target['wait']==(0 if positive else 20) and len(target['sent'])==completed, '目标退出或交接次数不符')
    if positive:
        offline(target, lines)
    else:
        require(len(lines)==9 and parse(lines[-1])['phase']=='pre-b', '失败后继续推进')
    previous = target['created']
    original = None
    for seq, stage in enumerate(STAGES, 1):
        reader = children[stage]
        output = read(folder/(stage+'.out')).splitlines()
        require(reader['created']<=reader['ready']<=target['started'] and reader['args']==[stage,'offline']
                and output[0]==f"{stage}-offline:{reader['pid']}:query=false".encode(), '读取器就绪证据错误')
        require(bool(read(folder/(stage+'.err')))==(seq==5 and case in ('wrong-birth','wrong-seq')), '读取器错误流异常')
        if seq>completed:
            rejected = seq==5 and case!='withhold'
            require(reader['wait']==(31 if rejected else 24) and len(output)==1 and 'ack' not in reader
                    and ('delivered' in reader)==rejected, '失败后发出额外请求或回执')
            if not rejected:
                continue
        raw = lines[2*seq-2]
        row = parse(raw)
        key = (row['thread'],row['main'],row['tree']['root'])
        require(original in (None,key) and row['mode']==target['args'][0], '样本主窗或模式变化')
        original = key
        require(reader['request']==sha(request(row,raw,target,seq,case)), '传输原文不符')
        if seq<=completed:
            after = parse(lines[2*seq-1])
            require(after.get('ack')==sha(raw) and after['seq']==seq and after['focus']==row['focus']
                    and owner.same(after['after'], row['tree']), '结束样本不符')
            require(reader['wait']==0 and len(output)==2 and owner.same(parse(output[1]),expected_reply(row,sha(raw),reader))
                    and reader['begin']>=previous and reader['begin']<=reader['delivered']<=reader['ended']
                    <=reader['ack']<=reader['verified']<reader['begin']+500_000_000
                    and target['sent'][seq-1]==f'offline:{seq}:{sha(raw)}\n', '回执、退出或计时不符')
            previous = reader['verified']


def argv(version,case):
    return [str(owner.PYTHON),'-X','utf8','-I','-S','-B',str(SELF),version,case]


def contract(version,case,start):
    slot = BASE/version
    build = parse(read(slot/'build.json'))
    require(case in CASES and build['target']==TARGET_SHA and build['script']==sha(read(SELF))
            and build['query'] is False and build['source']==sha(reader_code()), '非本批构建')
    return dict(start=start, case=case, version=version, build=sha(read(slot/'build.json')), query=False)


def verify_outer(version,case):
    slot = BASE/version
    req = parse(read(slot/(case+'-request.json')))
    require(owner.same(req,contract(version,case,req['start'])), '场景请求变更')
    code = 20 if case in FAULTS else 0
    launch,_ = owner.verify_wait(slot,case,argv(version,case),req,req['start']+30*owner.HZ,code)
    record = parse(read(slot/case/'joint.json'))
    require(launch['child']['pid']==record['job_owner'] and launch['child']['birth']==record['owner_birth'],
            '作业持有者不符')
    review(slot/case,case,record)
    return record


def worker(version, case):
    folder = BASE/version/case
    dest = BUILD/version
    require(case in CASES and folder.resolve()==folder and dest.resolve()==dest, '非法槽')
    slot = folder.parent
    req = parse(read(slot/(case+'-request.json')))
    launch = owner.receive_parent(slot,case,argv(version,case),req)
    require(owner.same(req,contract(version,case,req['start'])), '交接请求变更')
    folder.mkdir()
    env = dict(os.environ, QT_QPA_PLATFORM='offscreen', QT_PLUGIN_PATH=str(QT/'plugins'),
               QT_QPA_PLATFORM_PLUGIN_PATH=str(QT/'plugins/platforms'), QT_FORCE_STDERR_LOGGING='1',
               TEMP=str(folder), TMP=str(folder), PATH=str(QT/'bin')+';'+os.environ['PATH'])
    record = dict(case=case, children={}, query=False,owner_birth=launch['child']['birth'])
    job = bind_job()
    with ExitStack() as stack:
        events = JobEvents(stack,job)
        lock_file(stack,TARGET,TARGET_SHA)
        lock_file(stack,dest/'keys-read.exe',parse(read(BASE/version/'build.json'))['reader'])
        try:
            with ExitStack() as group:
                execute(group,job,case,folder,dest,env,record)
        except Exception as exc:
            record['error'] = repr(exc)
            raise
        finally:
            events.collect(record)
            dump(folder/'joint.json',record)
    review(folder,case,record)
    owner.parent_identity(launch['inherited'],launch['owner'])
    return record['children']['target']['wait']


def main(version):
    slot, dest = BASE/version, BUILD/version
    require(slot.resolve()==slot and dest.resolve()==dest and not slot.exists() and not dest.exists(), '需要未使用的新槽')
    slot.mkdir(parents=True)
    dest.mkdir(parents=True)
    code = reader_code()
    compile_reader(dest,dict(os.environ,TEMP=str(dest),TMP=str(dest)),keys_source=code)
    dump(slot/'build.json',dict(reader=sha(read(dest/'keys-read.exe')),source=sha(code),target=TARGET_SHA,
                                script=sha(read(SELF)), query=False))
    owner.validate_clock()
    for case in CASES:
        req = contract(version,case,owner.tick())
        dump(slot/(case+'-request.json'),req)
        code = owner.create(slot,case,argv(version,case),req,os.environ.copy(),req['start']+30*owner.HZ,
                            lambda proc,launch: owner.compact(launch))
        require(code==(20 if case in FAULTS else 0), '独立持有者异常：'+case)
        record = verify_outer(version,case)
        print(case,record['job_children'],record['children']['target']['wait'],flush=True)


if __name__=='__main__':
    require(len(sys.argv) in (2,3) and re.fullmatch(r'v[1-9][0-9]{0,3}',sys.argv[1]), '只接受离屏批号')
    if len(sys.argv)==3:
        sys.exit(worker(*sys.argv[1:]))
    else:
        main(sys.argv[1])
