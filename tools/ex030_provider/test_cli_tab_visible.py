"""关闭入口的真进程回放；九阶段通过仅为历史树加内存模型，不读桌面。"""
from copy import deepcopy
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import audit_cli_tab_visible as port
import cli_tab_visible as build
import cli_tab_preload as preload
from audit_cli_uia_fields import samples
from guest_runtime import inventory
from h2_candidate import parse, read, sha
from h2_entry_check import compact
from test_cli_tab_sampler import capture


PIN = 'cdad2ab9fcefd5a8037d22d5309e412190e7d12acaa3feae539aa3acd3f8106b'


def xywh(row):
    x,y,r,b = row['30001']
    return [x,y,r-x,b-y]


def model(trees, qt, seq, shift=720):
    # 仅复用原始布局和控件类型。模拟选中、网表移入、B 文案及采样时钟，不写回历史文件。
    stage = port.STAGES[seq-1]
    frame = deepcopy(trees['expanded' if qt['popup'] else 'folded'])
    fields = qt['tree']['fields']
    qt.update(platform='windows', main=str(frame['hwnd']), birth=str(frame['birth']), thread=9732, qpc='100')
    qt['tree']['pid'] = frame['pid']
    frame.update(stage=stage, reader=500+seq, thread=9732, nativeStart=frame['hwnd'], nativeEnd=frame['hwnd'],
                 query=True, begin=201, finish=202)
    rows = frame['rows']
    def node(path):
        return next(r for r in rows if r['30011']==port.ROOT+path)
    def align(key, item):
        fields[key]['rect'] = xywh(item)
        item['30005'] = fields[key]['name']
        item['30010'] = fields[key]['enabled']
    align('mainWindow',rows[0])
    align('status',node('.QStatusBar'))
    panel = node('.fileInfoDock.QWidget.fileInfoText')
    align('fileInfoText',panel)
    panel['30045'] = fields['fileInfoText']['text']
    if qt['popup']:
        popup = node(port.FILE)
        qt.update(other=str(popup['30020']),popupRect=xywh(popup))
        for key in port.ACTIONS:
            align(key,node(port.FILE+'.'+key))
    if seq>=3:
        for row in rows:
            if row['30003']==50019 and row['30005'] in ('图层显隐',port.TAB):
                row['30079'] = row['30005']==port.TAB
            if row['30011'].startswith(port.ROOT+'.netlistDock') and row['30001']:
                x,y,r,b = row['30001']
                row['30001'] = [x+shift,y+900,r+shift,b+900]
        qt['dock'] = xywh(node('.netlistDock'))
        for key in port.NET_KEYS:
            align(key,node(port.NET+key))
        node(port.NET+'netlistSource')['30045'] = fields['netlistSource']['value']
    focus = node('.'+qt['focus'])
    focus['30008'] = True
    frame['start'] = frame['end'] = focus['30000']
    raw = compact(qt)
    frame['qt'] = sha(raw)
    return raw,frame


class Fake:
    def __init__(self, log, lines):
        self.log, self.lines, self.sent = log,iter(lines),[]

    def send(self, line):
        self.sent.append(line)

    def receive(self, deadline):
        return next(self.lines)

    def finish(self):
        self.log.update(wait=0, wait_handle=1, wait_object=2, eof=True, forced=False, extra=0)


class Visible(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.trees = {f['stage']:f for f,_,_ in samples()}
        cls.rows = {mode:[parse(x) for x in capture(mode)[1][::2]] for mode in port.MODES}

    def pair(self, seq, mode='letter-b', shift=720):
        return model(self.trees,deepcopy(self.rows[mode][seq-1]),seq,shift)

    def test_closed_build(self):
        manifest = build.verify('v1')
        self.assertFalse(manifest['dispatch_allowed'] or manifest['desktop_queried'])
        slot = build.BASE/'v1'
        self.assertEqual(sha(compact(inventory(slot))), PIN)
        def check(tag, expected):
            result = parse(read(slot/(tag+'.json')))
            self.assertEqual(result['wait'],expected)
            self.assertTrue(result['eof'] and not result['forced'] and not result['extra'])
            return result,read(slot/(tag+'.out')).splitlines()
        for stage in port.STAGES:
            result,lines = check('reader-'+stage,24)
            self.assertEqual(lines,[f"{stage}-batch:{result['pid']}:query=false".encode()])
        for bad in ('wrong-stage','short','offline'):
            self.assertEqual(len(check(bad,31)[1]),1)
        check('current',2)
        for platform in ('windows','offscreen'):
            for mode in port.MODES:
                self.assertFalse(check(platform+'-'+mode,33)[1])
            check(platform+'-invalid',2)

    def test_joint_preload(self):
        slot = build.BASE/'preload-1'
        self.assertEqual(sha(compact(inventory(slot))), '471ba816ec561e1b60955bd88bce6f98aab555bffe26f4a65cd72c4a4a51736d')
        log = preload.review(slot)
        self.assertEqual(log['job_children'],9)
        self.assertFalse(log['query'])

    def test_stop_on_each_wrong_digest(self):
        frames = [self.pair(i) for i in range(1,10)]
        with tempfile.TemporaryDirectory(dir=build.BASE) as tmp:
            folder = Path(tmp)
            for stage in port.STAGES:
                (folder/(stage+'.err')).touch()
            for fail in range(1,10):
                lines, readers, clock = [], {}, []
                for seq,(raw,frame) in enumerate(frames,1):
                    stage, qt = frame['stage'],parse(raw)
                    reply = compact(dict(frame,qt='0'*64) if seq==fail else frame)
                    readers[stage] = Fake(dict(pid=frame['reader'],args=[stage,'batch'],handle=1,object=2),[reply])
                    lines += [raw, compact(dict(seq=seq,ack=sha(raw),uia=sha(reply),focus=qt['focus'],
                                                 after=qt['tree'],qpc='206',ms=1))]
                    clock += [200,201,203,204,205,207,208]
                target = Fake(dict(pid=frame['pid'],birth=frame['birth'],args=['letter-b']),lines)
                with self.subTest(fail=fail), patch.object(port,'tick',side_effect=clock), self.assertRaisesRegex(ValueError,'原行绑定'):
                    port.exchange(target,readers,folder)
                self.assertEqual(len(target.sent),fail-1)
                self.assertEqual([len(r.sent) for r in readers.values()],[1]*fail+[0]*(9-fail))

    def test_nine_stage_exchange(self):
        with tempfile.TemporaryDirectory(dir=build.BASE) as directory:
            folder = Path(directory)
            for stage in port.STAGES:
                (folder/(stage+'.err')).touch()
            for mode in port.MODES:
                lines, readers, receipts, clock = [], {}, [], []
                for seq,stage in enumerate(port.STAGES,1):
                    raw,uia = self.pair(seq,mode)
                    qt = parse(raw)
                    response = compact(uia)
                    log = dict(pid=uia['reader'],args=[stage,'batch'],handle=1,object=2)
                    readers[stage] = Fake(log,[response])
                    lines += [raw,compact(dict(seq=seq,ack=sha(raw),uia=sha(response),focus=qt['focus'],
                                               after=qt['tree'],qpc='206',ms=1))]
                    receipts.append(f'uia:{seq}:{sha(raw)}:{sha(response)}\n'.encode())
                    clock += [200,201,203,204,205,207,208]
                target = Fake(dict(pid=uia['pid'],birth=uia['birth'],args=[mode]),lines)
                with patch.object(port,'tick',side_effect=clock):
                    port.exchange(target,readers,folder)
                self.assertEqual(target.sent,receipts)
                self.assertTrue(all(len(c.sent)==1 for c in readers.values()))

    def test_focus_handle_and_digest(self):
        raw,frame = self.pair(5)
        reader = dict(args=['pre-b','batch'],pid=frame['reader'],wait=0,handle=1,wait_handle=1,object=2,
                      wait_object=2,extra=0,eof=True,forced=False)
        port.decision(raw,compact(frame),reader)
        for key,value in [('reader',0),('qt','0'*64),('nativeEnd',0),('end','stale'),('query',False),('thread',1)]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                port.decision(raw,compact(dict(frame,**{key:value})),reader)
        for key,value in [('wait',None),('wait',False),('wait_handle',0),('forced',True),('eof',False)]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                port.decision(raw,compact(frame),dict(reader,**{key:value}))
        with self.assertRaises(ValueError):
            port.decision(raw+b' ',compact(frame),reader)

    def test_overlap_and_selection(self):
        raw,frame = self.pair(5,shift=875)
        self.assertEqual(port.compare(parse(raw),frame)['net'],'未知')
        reader = dict(args=['pre-b','batch'],pid=frame['reader'],wait=0,handle=1,wait_handle=1,object=2,
                      wait_object=2,extra=0,eof=True,forced=False)
        with self.assertRaisesRegex(ValueError,'相交'):
            port.decision(raw,compact(frame),reader)
        raw,frame = self.pair(5)
        tab = next(r for r in frame['rows'] if r['30003']==50019 and r['30005']==port.TAB)
        tab['30079'] = False
        with self.assertRaisesRegex(ValueError,'选中'):
            port.compare(parse(raw),frame)

    def test_clock_and_end(self):
        raw,frame = self.pair(8)
        qt,response = parse(raw),compact(frame)
        end = dict(seq=8,ack=sha(raw),uia=sha(response),focus=qt['focus'],after=qt['tree'],qpc='206',ms=499)
        clock = dict(sent=200,joined=203,approved=204,verified=100+port.LIMIT-1)
        port.check_end(raw,response,compact(end),clock)
        for change in (dict(verified=100+port.LIMIT),dict(approved=207),dict(joined=201)):
            with self.assertRaises(ValueError):
                port.check_end(raw,response,compact(end),{**clock,**change})
        for change in (dict(ms=500),dict(seq=9),dict(uia='old'),dict(after={})):
            with self.assertRaises(ValueError):
                port.check_end(raw,response,compact({**end,**change}),clock)

    def test_wrong_net_and_b(self):
        for stage in (5,8):
            raw,frame = self.pair(stage,'net')
            self.assertEqual(port.compare(parse(raw),frame)['net'],'外部' if stage==5 else '空')
            qt = parse(raw)
            if stage==5:
                qt['net'] = False
            else:
                qt['revision'] = 4
            with self.assertRaises(ValueError):
                port.compare(qt,frame)
