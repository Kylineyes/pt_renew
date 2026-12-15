"""EX-030 页签采样离屏联测。独立读取器只预热和拒绝，不提交 UIA 查询。"""
import ctypes as ct
from ctypes import wintypes
import json
import os
from pathlib import Path
import queue
import re
import subprocess as sp
import sys
import threading
import time

sys.path.insert(0, str(Path(__file__).resolve().parent / 'ex030_provider'))
from build import replace_once
from h2_candidate import ROOT, WAVE, parse, pinned, read, require, sha
from p2_reader import compile_reader, reader_source


STAGES = ('loading', 'empty', 'tab', 'tab-settled', 'pre-b', 'dismissed', 'dismissed-settled', 'post-b', 'settled')
BASE = WAVE / 'ex030-orca/pve/p2/transition/cli-tab-sampler'
MODES = ('letter-b', 'menu', 'net')

# 从已核验的批量读取器派生。绑定原线程，同时核对前景、活动窗口和原生焦点。
NATIVE = '''
    [StructLayout(LayoutKind.Sequential)] struct Gui {
        public int size,flags;
        public IntPtr active,focus,capture,menuOwner,moveSize,caret;
        public int left,top,right,bottom;
    }
    [DllImport("user32.dll")] static extern bool GetGUIThreadInfo(uint thread,ref Gui info);
    static uint thread;
    static long Native(){
        uint owner;
        var g=new Gui(); g.size=Marshal.SizeOf(g);
        Check(thread!=0 && GetWindowThreadProcessId(hwnd,out owner)==thread && owner==pid);
        Check(GetGUIThreadInfo(thread,ref g) && g.active==hwnd && g.focus==hwnd && GetForegroundWindow()==hwnd);
        return g.focus.ToInt64();
    }
'''


def derive(image, digest):
    source = reader_source(image, digest).decode('utf-8')
    source = replace_once(source, 'class Reader {', 'class Reader {' + NATIVE)
    stages = ','.join(json.dumps(k) for k in STAGES)
    source = replace_once(source, 'args[0]!="initial"', '!new[]{' + stages + '}.Contains(args[0])')
    source = replace_once(source, 'parts.Length==4', 'parts.Length==5')
    source = replace_once(source, 'Identity();var root=E.FromHandle(hwnd);',
                          'thread=uint.Parse(parts[4]);Identity();var nativeStart=Native();var root=E.FromHandle(hwnd);')
    source = replace_once(source, 'var end=Focus();Identity();', '''var end=Focus();Identity();var nativeEnd=Native();
        Check(start==end && rows.Count(r=>(string)r["30000"]==start)==1);''')
    source = replace_once(source, 'start,end,built,walked,labels,rows',
                          'thread,nativeStart,nativeEnd,start,end,built,walked,labels,rows')
    return source.encode('utf-8')


def birth(proc):
    values = [wintypes.FILETIME() for _ in range(4)]
    require(ct.windll.kernel32.GetProcessTimes(wintypes.HANDLE(int(proc._handle)),
                                              *(ct.byref(v) for v in values)), '原句柄时间不可用')
    return (values[0].dwHighDateTime << 32) | values[0].dwLowDateTime


def collect(proc, events):
    for raw in proc.stdout:
        events.put(raw.rstrip(b'\r\n'))
    events.put(None)


def run(folder, image, args, tag, expected, conversation):
    prefix = folder / tag
    events = queue.Queue()
    with prefix.with_suffix('.out').open('xb') as output, prefix.with_suffix('.err').open('xb') as error:
        proc = sp.Popen([image, *args], cwd=image.parent, stdin=sp.PIPE, stdout=sp.PIPE, stderr=error,
                        creationflags=sp.CREATE_NO_WINDOW)
        worker = threading.Thread(target=collect, args=(proc, events), daemon=True)
        worker.start()
        result = dict(pid=proc.pid, args=args, wait=None, forced=False)
        failure = None

        def receive():
            raw = events.get(timeout=5)
            require(raw is not None, '采样进程提前结束')
            output.write(raw + b'\n')
            return raw

        try:
            result['birth'] = birth(proc)
            conversation(proc, receive, result)
        except (Exception, KeyboardInterrupt) as exc:
            failure = exc
        finally:
            try:
                proc.stdin.close()
            except OSError as exc:
                failure = failure or exc
            try:
                result['wait'] = proc.wait(timeout=5)
            except sp.TimeoutExpired:
                result['forced'] = True
                proc.kill()
                result['cleanup'] = proc.wait(timeout=5)
            worker.join(timeout=2)
            proc.stdout.close()
            extra = []
            while not events.empty():
                raw = events.get_nowait()
                if raw is not None:
                    extra.append(raw)
                    output.write(raw + b'\n')
            result['extra'] = len(extra)
            result['eof'] = not worker.is_alive()
            with prefix.with_suffix('.json').open('x', encoding='utf-8') as stream:
                json.dump(result, stream, ensure_ascii=False, indent=2)
        if failure:
            raise failure
        require(result['wait'] == expected and not extra and result['eof'] and not result['forced'],
                f'{tag} 等待或输出异常：{result}')
    print(tag, result['wait'])


def exchange(mode, fault=None):
    def talk(proc, receive, result):
        receipts = result['sent'] = []
        started = time.monotonic()
        identity = None
        for seq, phase in enumerate(STAGES, 1):
            raw = receive()
            row = parse(raw)
            require(row['mode'] == mode and row['platform'] == 'offscreen' and row['seq'] == seq
                    and row['phase'] == phase and row['tree']['pid'] == proc.pid
                    and row['birth'] == str(result['birth']), '目标、平台或采样顺序不符')
            current = (row['thread'], row['main'], row['tree']['root'])
            require(all(int(x) > 0 for x in current) and identity in (None, current), '原主窗身份变化')
            identity = current
            if fault == 'eof':
                return
            if fault == 'timeout':
                require(proc.wait(timeout=4) == 10, '目标未在采样超时后退出')
                result['elapsed_ms'] = round((time.monotonic()-started)*1000, 3)
                return
            digest = sha(raw)
            line = f'offline:{seq}:{digest}\n'.encode('ascii')
            if fault == 'wrong':
                line = line.replace(b':1:', b':2:')
            if fault == 'duplicate':
                line += line
            proc.stdin.write(line)
            proc.stdin.flush()
            receipts.append(line.decode('ascii'))
            if fault:
                return
            end = parse(receive())
            require('rejected' not in end, '目标拒绝不稳定样本：'+phase)
            require(end['ack'] == digest and end['seq'] == seq and end['after'] == row['tree']
                    and end['focus'] == row['focus'] and 0 <= end['ms'] < 1500, '前后样本或摘要不一致')
        result['elapsed_ms'] = round((time.monotonic()-started)*1000, 3)
    return talk


def preload(stage, wrong=False):
    def talk(proc, receive, result):
        require(receive() == f'{stage}-batch:{proc.pid}:query=false'.encode(), '读取器预热不符')
        if wrong:
            proc.stdin.write(b'invalid-stage\n')
            proc.stdin.flush()
    return talk


def main(version):
    require(re.fullmatch(r'v[1-9][0-9]{0,3}', version) and os.environ.get('QT_QPA_PLATFORM') == 'offscreen',
            '仅允许离屏新槽')
    folder = BASE / version
    dest = ROOT / 'build/ex030-cli-tab-sampler' / version
    require(folder.resolve() == folder and dest.resolve() == dest and not (folder / 'started').exists(), '非独立新槽')
    image = dest / 'sampler.exe'
    entries = parse(read(folder / 'files.json'))
    require(Path(entries[3]['Path']) == image, '非本槽探针')
    for entry in entries:
        pinned(Path(entry['Path']), entry['Hash'].lower())
    digest = entries[3]['Hash'].lower()
    with (folder / 'started').open('xb') as stream:
        stream.write(digest.encode('ascii'))
    source = derive(image, digest)
    compile_reader(dest, os.environ.copy(), keys_source=source)
    reader = dest / 'keys-read.exe'
    with (folder / 'reader.json').open('x') as stream:
        json.dump({'source': sha(source), 'image': sha(read(reader)), 'target': digest, 'query': False}, stream)
    for stage in STAGES:
        run(folder, reader, [stage, 'batch'], 'reader-'+stage, 24, preload(stage))
    run(folder, reader, ['loading', 'batch'], 'reader-wrong', 31, preload('loading', True))
    run(folder, reader, ['loading', 'current'], 'reader-current', 2, lambda *_: None)
    run(folder, image, ['windows'], 'visible-argument', 2, lambda *_: None)
    for mode in MODES:
        run(folder, image, [mode], mode, 0, exchange(mode))
    for fault in ('eof', 'wrong', 'duplicate', 'timeout'):
        run(folder, image, ['menu'], fault, 10, exchange('menu', fault))
    pinned(image, digest)
    pinned(reader, parse(read(folder / 'reader.json'))['image'])


if __name__ == '__main__':
    main(sys.argv[1])
