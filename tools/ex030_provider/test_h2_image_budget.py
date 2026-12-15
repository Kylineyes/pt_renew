"""首图成本回归：只读冻结样本和临时模型；不重复采集、签发或接触桌面。"""
from copy import deepcopy
from pathlib import Path
import subprocess as sp
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from h2_candidate import parse, pinned, read, sha
from h2_dual import HZ
from h2_ownership import load
from h2_runtime import HELLO, ROOT as BUILDS
from p2_check import HELLO_SHA
import test_h2_image_clock as clocks
import test_h2_image_memory as memory
import test_h2_image_provider as provider
import test_h2_image_tail as tail

ROOT=tail.ROOT


class Historical(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.report=parse(pinned(ROOT/'measurement.json','cc3564e01ea9638eac585b4258aab3489b1f91bb1075ebd078225388dfaadea8'))
        cls.rows=cls.report['history']

    def test_original_timing(self):
        with patch.object(sp,'Popen',side_effect=AssertionError):
            self.assertEqual(clocks.history(),self.rows)
        self.assertEqual([(r['last'],r['elapsed']) for r in self.rows],
                         [('cli_waited',5051000),('checked',5017840),('request',4458260),
                          ('image_published',4966734),('image_published',2489137),
                          ('image_published',2338981),('image_published',2235678)])
        self.assertIsNone(self.rows[0]['joined'])
        for r in self.rows:
            self.assertIsNone(r['image_ready'])
            self.assertFalse(r['dispatch_allowed'])
            self.assertEqual(r['elapsed'],sum(r['segments'].values()))
            self.assertEqual(r['segments'].get('both_complete',0),0)

    def test_breakdown(self):
        row=self.rows[3]
        self.assertEqual((row['reader_complete'],row['joined']),(1131548,4861244))
        self.assertEqual(row['segments']['provider_received'],3780167)
        self.assertEqual(row['segments']['cli_stdout_eof'],655428)
        self.assertEqual(HZ//2-row['elapsed'],33266)
        self.assertEqual([r['provider_points'][5]-r['provider_points'][4] for r in self.rows[2:4]],[597062,1005973])

    def test_parallel_reader_not_added_twice(self):
        row=load(clocks.BASE/clocks.RUNS['late']/'before-image.json')
        m=row['marks']
        # 构造独立读路成为较慢一端，汇合时刻保持不变，只改变临界路径的归属。
        when=m['cli_complete']+100
        seg=clocks.intervals(dict(m,reader_complete=when),row['cli_qpc'],[])
        self.assertEqual(seg['both_complete'],100)
        self.assertEqual(sum(seg.values()),4966734)
        with self.assertRaises(ValueError):
            clocks.intervals(dict(m,reader_complete=m['joined']+1),row['cli_qpc'],[])
        for point in ([],[0]*7,[m['start']]*7):
            with self.assertRaises(ValueError):
                clocks.intervals(dict(m,cli_waited=m['joined']+1) if not point else m,row['cli_qpc'],point)

    def test_reject_drift(self):
        original=clocks.read
        for filename,key in [('rpc-2.json','cliId'),('sent-2.json','providerPid'),
                             ('received-2.json','provider_received'),('before-image.sent','hwnd')]:
            def change(path):
                raw=original(path)
                if path.name==filename:
                    item=parse(raw)
                    item[key]=1
                    return clocks.compact(item)
                return raw
            with self.subTest(file=filename),patch.object(clocks,'read',change),self.assertRaises(ValueError):
                clocks.picture('late',2)

    def test_tail_summary(self):
        data=self.report
        self.assertEqual(data['script'],sha(read(Path(tail.__file__)).replace(b'\r\n',b'\n')))
        self.assertFalse(data['dispatch_allowed'])
        self.assertEqual(len(data['samples']),40)
        self.assertEqual(data['summary'],tail.summarize(data['samples'],HZ//2-self.rows[3]['joined']))
        self.assertEqual(data['summary']['total'],dict(min=70590,median=73495.5,p95=114294,max=125676))
        self.assertEqual(tail.summarize([dict(x=1),dict(x=2)],2)['at_or_over'],1)

    def test_pure_ab(self):
        data=parse(pinned(ROOT/'memory.json','0f876a1a1ea0c9ce784cee19b01bbb013657b9efc706de2f71c9b0d0726e85b4'))
        self.assertEqual(sha(memory.memory_script()),data['script'])
        self.assertEqual(memory.summarize(data['rows']),data['medians'])
        self.assertFalse(data['dispatch_allowed'])
        for key,value in [('warm',True),('hash','changed')]:
            rows=deepcopy(data['rows'])
            rows[0][key]=value
            with self.assertRaises(ValueError):
                memory.summarize(rows)

    def test_prior_filter_ab(self):
        data=parse(pinned(ROOT/'prior.json','a476a0d72b53714b8e3f272594366d6b563c5bf63c9ea7f15d045927995faaaa'))
        self.assertEqual(data['scope'],'prior-filter-only')
        self.assertFalse(data['dispatch_allowed'])
        self.assertEqual([sha(provider.render(v,move=True)) for v in (False,True)],data['scripts'])
        self.assertEqual(memory.summarize(data['rows']),data['medians'])
        prior=load(ROOT/'provider.json')
        self.assertEqual(data['hello'],prior['hello'])
        self.assertEqual(data['rows'][0]['hash'],prior['rows'][0]['hash'])
        self.assertEqual([data['medians'][k]['total'] for k in ('base','warm')],[150838.5,19225])

    def test_provider_ab(self):
        data=parse(pinned(ROOT/'provider.json','4c825f70f21ff6901159f6452836fcef3be9d999a4cb1907be4bce6d443659ee'))
        self.assertEqual([sha(provider.render(v)) for v in (False,True)],data['scripts'])
        self.assertEqual(memory.summarize(data['rows']),data['medians'])
        self.assertFalse(data['dispatch_allowed'])
        hello=pinned(BUILDS/HELLO/'trace/response-1.raw',HELLO_SHA)
        self.assertEqual(sha(hello.removesuffix(b'\r\n')),data['hello'])
        self.assertEqual([data['medians'][k]['total'] for k in ('base','warm')],[206548,19239.5])


class Publication(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.probe=tail.Probe()

    def test_stop_at_marker(self):
        with TemporaryDirectory(dir=ROOT,prefix='model-') as tmp:
            slot=Path(tmp)
            row=self.probe.once(slot)
            marks=load(slot/'before-image.json')['marks']
            self.assertEqual(marks['image_ready']-marks['joined'],sum(row.values()))
            self.assertTrue((slot/'before-image.request.ready').exists())
            self.assertNotIn('received',marks)
            self.assertFalse((slot/'before-image.ack.json').exists())

    def test_deadline_failures(self):
        for fault,message in [('marker','就绪标记写完'),('request','500 ms'),('write','就绪标记写入失败'),
                              ('response','原生载荷')]:
            with self.subTest(fault=fault),TemporaryDirectory(dir=ROOT,prefix='model-') as tmp:
                slot=Path(tmp)
                with self.assertRaisesRegex(OSError if fault=='write' else ValueError,message):
                    self.probe.once(slot,fault=fault)
                marks=load(slot/'before-image.json')['marks']
                for k in ('reader','cli'):
                    self.assertEqual(read(slot/('before-image.'+k+'.stderr')),b'')
                    self.assertIn(k+'_waited',marks)
                    self.assertTrue((slot/('before-image.'+k+'.raw')).is_file())
                self.assertEqual((slot/'before-image.request.ready').exists(),fault=='marker')
                self.assertEqual((slot/'before-image.png').exists(),fault!='response')
                self.assertEqual((slot/'before-image.request.json').exists(),fault!='response')
                self.assertNotIn('received',marks)
                if fault in ('marker','request'):
                    key='image_ready' if fault=='marker' else 'image_published'
                    self.assertEqual(marks[key],marks['start']+HZ//2)
