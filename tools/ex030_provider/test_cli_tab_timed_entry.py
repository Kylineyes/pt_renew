"""重绑批实际进程仅验证显示前停止；九帧回放使用内存模型，不打开桌面。"""
from copy import deepcopy
from pathlib import Path
import runpy
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import cli_tab_timed_entry as binding
import audit_cli_tab_timed as timed
import audit_cli_tab_visible as port
from guest_runtime import inventory
from h2_candidate import parse, read, sha
from h2_ownership import compact
import test_cli_tab_entry as model
import test_cli_tab_holder as prior

SLOT,DEST = binding.paths('v1')
BUILD = '588c27f74ef8d968a1b940dd7b98c65e8e47116e0ac4541233f424c2bda82927'
BUNDLE = '8416a4ad6aab7d07b43c52bee4478e33e1db16d8f905700ae4d66b57e90f9c16'


def setUpModule():
    global holder,materials
    script = DEST/'holder.py'
    binding.verify('v1',BUILD,script)
    holder = SimpleNamespace(**runpy.run_path(str(script)))
    materials = holder.materials()


class BoundCandidate(unittest.TestCase):
    def test_materials(self):
        self.assertEqual(sha(compact(materials)),BUNDLE)
        self.assertIs(holder.audit,timed)
        self.assertEqual(holder.TARGET,DEST/'tab-windows.exe')
        self.assertEqual(holder.READER,DEST/'keys-read.exe')
        self.assertIs(materials['cohort']['dispatch_allowed'],False)
        code = read(DEST/'KeyReader.cs').decode()
        self.assertIn(str(holder.TARGET),code)
        self.assertIn(materials['cohort']['target'],code)
        self.assertNotIn(str(prior.holder.TARGET),code)
        self.assertIn('steps=new[]{lineAt,parsedAt,identityAt,nativeAt,rootAt,begin,focusAt,cacheAt,walkAt,focusEndAt,nativeEndAt}',code)
        self.assertEqual(code.count('root.GetUpdatedCache(request)'),1)
        with self.assertRaises(ValueError):
            binding.verify('v1',prior.holder.BUILD,holder.SELF)
        with self.assertRaises(ValueError):
            binding.verify('v1',BUILD,prior.holder.SELF)

    def test_original_processes(self):
        probe = SLOT/'probe-1'
        self.assertEqual(sha(compact(inventory(probe))),'d97ee35f1721a82852e93ebec2129b80a5bfd040a08bdbbccb8ee873aa56047e')
        for case,code in [('disconnect',4),('wrong-use',13),('bad-confirm',13),('timeout',9)]:
            with self.subTest(case=case):
                self.assertEqual(holder.review(probe,case),dict(case=case,wait=code,query=False))
                req = parse(read(probe/(case+'-request.json')))
                record = parse(read(probe/('desktop-'+req['nonce'])/'joint.json'))
                children = record['children']
                self.assertEqual(record['job_children'],10)
                self.assertEqual([children[k]['wait'] for k in port.STAGES],[24]*9)
                self.assertEqual(children['target']['wait'],code)
                if case=='bad-confirm':
                    target = children['target']
                    ack = target['confirmation']
                    self.assertTrue(ack.startswith('show:'))
                    self.assertEqual(sum(x!=y for x,y in zip(ack[5:],target['packet'],strict=True)),1)

    def test_old_permit_and_task_rejected(self):
        data = prior.model_permit('letter-b',materials)
        for change in [{},dict(task='EX-030-cli-tab-timed',materials=prior.BUNDLE)]:
            raw = compact({**data,**change})
            with self.assertRaises(ValueError):
                holder.validate_permit(raw,sha(raw),prior.NAME,'letter-b',materials,10,prior.OP)


def simulated_stage(seq,mode):
    # 历史 Windows 树和离屏业务投影组成模型，不对原文件做任何替换。
    raw,frame = model.visible.Visible().pair(seq,mode)
    now = seq*100
    qt = dict(parse(raw),qpc=str(now))
    raw = compact(qt)
    frame.update(qt=sha(raw),steps=list(range(now+6,now+17)),begin=now+11,finish=now+18,built=0.0001,walked=0.0002)
    reply = compact(frame)
    stamps = dict(control=False,count=2,published=now+1,lastStart=now+10,lastWake=now+25,
                  longest=15,seen=now+26,readAt=now+27,before=now+28,after=now+29)
    end = dict(seq=seq,ack=sha(raw),uia=sha(reply),focus=qt['focus'],after=qt['tree'],qpc=str(now+31),ms=0,timing=stamps)
    return raw,reply,compact(end)


class Stages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        model.visible.Visible.setUpClass()
        cls.data = {mode:[simulated_stage(i,mode) for i in range(1,10)] for mode in port.MODES}

    def exchange(self, folder, mode, fail=0, fault=None):
        folder.mkdir()
        cohort = materials['cohort']
        name = 'run-'+folder.name[8:]
        permit = compact(dict(prior.model_permit(mode,materials),task='EX-030-cli-tab-timed',run=name))
        req = dict(case=mode,operator=prior.OP,slot=name,permit=sha(permit),materials=materials,start=1,input=123)
        (folder.parent/'permit.json').write_bytes(permit)
        (folder.parent/'consumed.json').write_bytes(compact(req))
        logs,lines,clock,extra,guards = {},[],[],[],[]
        record = dict(children=logs,query=False,start=50,job_active=1,job_terminated=0,job_owner=12,owner_birth=34,
                      show_ns=10,stable=1100,collected=2000,job_children=10)
        self.readers = {}
        for i,(raw,reply,end) in enumerate(self.data[mode],1):
            now,stage = i*100,port.STAGES[i-1]
            qt = parse(raw)
            frame = parse(reply)
            if i==fail and fault=='reader':
                frame['steps'][2] = now+1
                reply = compact(frame)
            if i==fail and fault=='qt':
                final = parse(end)
                final['timing']['before'] = now+30
                end = compact(final)
            lines.extend([raw,end])
            log = logs[stage] = dict(pid=frame['reader'],args=[stage,'batch'],handle=i,object=i,
                session=2,medium=True,same_user=True,image=cohort['reader'],started=i*100,created=i*100+1,
                ready=i*100+2,ended=(now+21)*100)
            self.readers[stage] = model.ModelChild(log,[reply])
            clock.extend(now+k for k in (5,6,22,23,25,33,34))
            extra.extend(now+k for k in (4,20,25,32))
            guards.extend(dict(seq=i,hwnd=int(qt['main']),thread=qt['thread'],at=now+k,stamp=123) for k in (3,24))
            (folder/(stage+'.out')).write_bytes(f"{stage}-batch:{log['pid']}:query=false\n".encode()+reply+b'\n')
            (folder/(stage+'.err')).touch()
        log = logs['target'] = dict(pid=frame['pid'],birth=frame['birth'],args=[mode],image=cohort['target'],
            handle=10,object=10,parent_handle=11,session=2,medium=True,same_user=True,started=5100,created=5200,
            sent=53,received=54,confirmed=55,ended=100000,guards=[])
        plan = dict(purpose='desktop',slot=folder.as_posix(),nonce=folder.name[8:],mode=mode,start='50',
                    image=cohort['target'],holder='12',holder_birth='34')
        (folder/'entry.json').write_bytes(compact(plan))
        ticket = compact(dict(plan,pid=str(log['pid']),birth=str(log['birth']),handle='11'))
        (folder/'entry-consumed.json').write_bytes(ticket)
        log.update(packet=sha(ticket),confirmation='show:'+sha(ticket))
        (folder/'target.out').write_bytes(b'consumed:'+sha(ticket).encode()+b'\n'+b'\n'.join(lines)+b'\n')
        (folder/'target.err').touch()
        class GuardedModel(model.ModelChild):
            def send(self,data):
                self.log['guards'].extend(guards[2*len(self.sent):2*len(self.sent)+2])
                super().send(data)
        self.target = GuardedModel(log,lines)
        with patch.object(port,'tick',side_effect=clock),patch.object(timed,'tick',side_effect=extra):
            holder.audit.collect_samples(self.target,self.readers,folder,record,cohort)
        record['job_events'] = [(code,c['pid'],code) for code in (6,7) for c in logs.values()]
        return req,record

    def test_full_replay(self):
        for mode in port.MODES:
            with self.subTest(mode=mode),tempfile.TemporaryDirectory(dir=SLOT.parent) as tmp:
                folder = Path(tmp)/model.MODEL
                req,record = self.exchange(folder,mode)
                result = holder.visible(folder,req,record)
                self.assertEqual(result['total'],[0.0034]*9)
                self.assertEqual(tuple(result['segments_qpc']),port.STAGES)
                for segments in result['segments_qpc'].values():
                    self.assertEqual(sum(segments.values()),34)
                    self.assertTrue(all(value>=0 for value in segments.values()))
                for key,value in [('response',99),('returned',135),('flushed',123),('verified',100+port.LIMIT)]:
                    changed = deepcopy(record)
                    changed['children']['loading']['clock'][key] = value
                    with self.assertRaises(ValueError):
                        holder.visible(folder,req,changed)

    def test_stop_on_each_stage(self):
        for fault in ('reader','qt'):
            for fail in range(1,10):
                with self.subTest(fault=fault,fail=fail),tempfile.TemporaryDirectory(dir=SLOT.parent) as tmp:
                    with self.assertRaisesRegex(ValueError,'分段时间戳'):
                        self.exchange(Path(tmp)/model.MODEL,'letter-b',fail,fault)
                    self.assertEqual(len(self.target.sent),fail-int(fault=='reader'))
                    self.assertEqual([len(c.sent) for c in self.readers.values()],[1]*fail+[0]*(9-fail))

    def test_reader_boundaries(self):
        frame = parse(self.data['menu'][0][1])
        for i in range(len(timed.READER)):
            changed = deepcopy(frame)
            changed['steps'][i] = True
            with self.assertRaises(ValueError):
                timed.reader_times(changed,105,120)
        for change in (dict(steps=[]),dict(begin=110),dict(finish=121),dict(built=10),dict(walked=float('nan'))):
            with self.assertRaises(ValueError):
                timed.reader_times({**frame,**change},105,120)

    def test_qt_boundaries(self):
        end = parse(self.data['menu'][0][2])
        for key in timed.QT:
            changed = deepcopy(end)
            changed['timing'][key] = False
            with self.assertRaises(ValueError):
                timed.qt_times(changed,100,124,132)
        for change in (dict(control=True),dict(count=0),dict(longest=1),dict(longest=26),dict(seen=123)):
            with self.assertRaises(ValueError):
                timed.qt_times(dict(end,timing={**end['timing'],**change}),100,124,132)
        timed.qt_times(end,100,124,100+port.LIMIT-1)
        with self.assertRaises(ValueError):
            timed.qt_times(end,100,124,100+port.LIMIT)

    def test_offscreen_timing_observations(self):
        # 实测的 Qt 时间戳仅用于验证字段含义。对照组不能充当高精度现场回执。
        for kind in ('control','timer'):
            for i in range(12):
                name = f'{kind}-{i:02}'
                raw,final = read(binding.PRIOR/(name+'.out')).splitlines()[:2]
                start = int(parse(raw)['qpc'])
                clock = parse(read(binding.PRIOR/(name+'.json')))['exchanges'][0]
                args = parse(final),start,clock['sent'],clock['returned']
                if kind=='control':
                    with self.assertRaises(ValueError):
                        timed.qt_times(*args)
                else:
                    timed.qt_times(*args)
