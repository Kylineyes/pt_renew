"""预热批 Pi 资格和 Windows 无窗准备期交接原件回放。禁止重发资格、重建槽或启动目标。"""
from contextlib import ExitStack
from copy import deepcopy
from pathlib import Path
import subprocess as sp
import unittest
from unittest.mock import patch

import h2_live_gate as gate
import h2_readiness as ready
import h2_warm as warm
import test_h2_warm_prepare as probe
from h2_ownership import load


class Prepare(unittest.TestCase):
    def test_real_session(self):
        report,t=probe.history('current')
        self.assertFalse(report['dispatch_allowed'])
        self.assertEqual(report['readiness']['prefix'],dict(length=40207,
            sha256='76ae17101830e1b4ad97bfd3180f122a17f36f4765b029670364caaa7bb8e3a7'))
        self.assertEqual(t['end']-t['begin'],3873_000_000)
        self.assertLess(t['end'],t['image_begin'])
        self.assertEqual(t['image_end']-t['image_begin'],62_000_000)
        self.assertLess(t['image_end'],t['answered'])
        self.assertEqual(t['answered']-t['end'],15649_000_000)
        # 只用资格工具结束时钟测首个合法边界；不是空闲确认或启动。
        r=dict(report=report,wall=t['end'],sources=probe.SOURCE)
        probe.check_report(r)
        with self.assertRaisesRegex(ValueError,'晚于原起点'):
            probe.check_report(dict(r,wall=t['end']-1))

    def test_old_receipt_is_not_transferable(self):
        current,_=probe.history('current')
        old,t=probe.history('previous')
        bound=dict(old,confirmation=dict(start_wall_ns=t['end']))
        ready.qualification_receipt(bound)
        with self.assertRaisesRegex(ValueError,'批次变化'):
            ready.check_readiness(bound,probe.SOURCE)
        for k in ('journal','operator','readiness'):
            with self.subTest(k=k),self.assertRaises(ValueError):
                ready.check_readiness(dict(bound,**{k:current[k]}),probe.SOURCE)
        altered=deepcopy(bound)
        altered['readiness']['cohort']=probe.COHORT
        with self.assertRaisesRegex(ValueError,'其他批次'):
            ready.check_readiness(altered,probe.SOURCE)

    def test_qualification_is_not_image_proof(self):
        report,t=probe.history('current')
        journal=Path(report['journal'])
        with journal.open('rb') as f:
            raw=f.read(t['length'])
        item=dict(path=(probe.BASE/'sample.png').as_posix(),session=report['operator'],sha256=t['sample'],wall=t['end'])
        # 仅截取或改动内存对象，绝不更改原 Pi 日志或图片。
        with self.assertRaisesRegex(ValueError,'直接 read'):
            probe.proof(item,journal,raw[:report['readiness']['prefix']['length']])
        for change in (dict(wall=t['image_begin']+1),dict(sha256='0'*64),dict(session='other')):
            with self.subTest(change=change),self.assertRaises(ValueError):
                probe.proof(dict(item,**change),journal,raw)

    def test_replay_both_waits(self):
        pins={'current':'a731bbd8adedc980bff89b43cd098732f3726987d9beca7d64af8e932a21ee48',
              'previous':'382e994fefc7a65e92c129358e2beeccc18199526b2d0d1aa1edc377d7985f0f'}
        with patch.object(sp,'Popen',side_effect=AssertionError),patch.object(probe,'claim',side_effect=AssertionError):
            for case,code in probe.CASES.items():
                result=probe.review(case)
                self.assertEqual(result['evidence'],pins[case])
                self.assertNotEqual(result['owner'],result['child'])
                self.assertEqual(result['original_wait'],code)
                self.assertTrue(0<result['held_ms']<result['wait_ms']<30_000)
                self.assertEqual(result['reason'] is None,case=='current')
                self.assertFalse(result['dispatch_allowed'])

    def test_drift_before_and_after_transfer(self):
        for filename,key,value in [('held','qpc',1),('observed','request','old'),('observed','package_checked',False),
                                   ('observed','dispatch_allowed',True),('request','deadline',0),('request','sources','old'),
                                   ('request','binding',dict(warm.binding(),hello=warm.bound.HELLO)),
                                   ('released-after','qpc',1)]:
            def changed(path):
                doc=load(path)
                if path.stem==filename:
                    doc[key]=value
                return doc
            with self.subTest(filename=filename,key=key),patch.object(probe,'load',side_effect=changed),self.assertRaises(ValueError):
                probe.review('current')

    def test_cutoff_and_original_wait(self):
        slot=probe.slot_for('previous')
        r=load(slot/'request.json')
        for file,fields in [('reader-exit',dict(original_wait=0)),('reader-exit',dict(end=r['deadline'])),
                            ('reader-created',dict(request='old')),('reader-created',dict(inherited=0))]:
            def changed(path):
                doc=load(path)
                return dict(doc,**fields) if path.stem==file else doc
            with self.subTest(fields=fields),patch('h2_ownership.load',side_effect=changed),self.assertRaises(ValueError):
                probe.review('previous')

    def test_no_authority_from_qualification(self):
        r=load(probe.slot_for('current')/'request.json')
        self.assertEqual(r['sources'],probe.SOURCE)
        self.assertNotEqual(r['scope'],'h2-external-once')
        self.assertFalse(r['dispatch_allowed'])
        for case in ('ex030-'+'a'*32,'../previous','holder','watch','outer'):
            with self.assertRaises(ValueError):
                probe.command(case)
        with ExitStack() as stack,patch.object(ready,'lock_file',side_effect=AssertionError),self.assertRaisesRegex(ValueError,'未分别核准'):
            ready.hold_sources(stack,r,r['report'])
        self.assertFalse(gate.ONCE.exists())
