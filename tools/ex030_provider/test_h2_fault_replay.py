"""无窗故障原件只读回归；新建试验仅能显式调用 test_h2_faults.py。"""
import subprocess as sp
import unittest
from unittest.mock import patch

import test_h2_faults as faults
import test_h2_joint_wait as joint
from h2_candidate import read, sha
from h2_entry_check import compact
from h2_ownership import load
from p2_continuation import regular

SLOTS={
    'eof':('fault-833afc626a7b450fa0f168ad0f7d285c','0d81482b774438c6487053e15d3cee6e7128d8675b2405da747597eee13e57bd'),
    'timeout':('fault-686b9f9396354609bf940937c21154dc','4db5bd4259959c21787f5317993042fc7cd93919ac1c0a0b7a8aa26510ceb6d5'),
    'late':('fault-b111124bb6994e92a9c06c0e71d56432','84755e3910b05261e171db3a3b9c4567507f8079d594e7a9a2370e14c76e199d'),
    'stderr':('fault-f5870db0748b4655b2a4df5936a17d2d','28a229e0bd9a18c9dd3597ce09840c08ceb4799b56eac95e737c4cbf8238a0fc'),
    'broken':('fault-44ef25d7276e42f792199c75942a5395','b836b5fabb863d1da9042a491731150b4b6863c3fd8d7c67a00e2091c634c610'),
    'truncated':('fault-6c9a530f3019458cb54eed807214a727','12dc6a8f07c6e83253e5f7bce7f4643110a48c9dbaf66cc1f803a564d95fc813'),
    'lost':('fault-8f3068780d11418caef783dda01624e0','13fdad656625ed568737b92dbc3333ca1bd96ff155db198a91ed3e7a00d51da9'),
}
MISSED='fault-bfe86d3025cb4ecb9b78a3dda0147da2'


class Replay(unittest.TestCase):
    def test_shared_cutoff(self):
        with patch.object(sp,'Popen',side_effect=AssertionError):
            result=joint.review('fault-a825bc51f7b147c58502716a78037ebf')
        self.assertEqual(result['evidence'],'329eb5c7313aebadb771c39488721375b786e874d64b39d783a43a9948bc74e2')
        self.assertEqual(result['waits'],[None]*3)
        self.assertEqual(result['cleanup_codes'],[0,53,58])
        self.assertTrue(3000<=min(result['wait_ms'])<=max(result['wait_ms'])<min(result['cleanup_ms']))
        self.assertEqual((result['remaining_reported'],result['cleanup_remaining']),(2,0))
        self.assertFalse(result['passed'] or result['dispatch_allowed'] or result['retry_allowed'])

    def test_shared_cutoff_rejects_posthoc(self):
        name='fault-a825bc51f7b147c58502716a78037ebf'
        for role in faults.LIMIT:
            def changed(path):
                data=load(path)
                if path.name==role+'-exit.json':
                    data['original_wait']=0
                return data
            with self.subTest(role=role),patch.object(joint,'load',side_effect=changed),self.assertRaises(ValueError):
                joint.review(name)

    def test_all_frozen(self):
        with patch.object(sp,'Popen',side_effect=AssertionError),patch.object(faults,'claim',side_effect=AssertionError):
            for case,(name,digest) in SLOTS.items():
                with self.subTest(case=case):
                    result=faults.review(name)
                    self.assertEqual(result['evidence'],digest)
                    self.assertEqual(result['case'],case)
                    self.assertFalse(result['passed'] or result['dispatch_allowed'] or result['retry_allowed'])
                    if case in faults.EARLY:
                        self.assertIsNone(result['remaining_reported'])
                    else:
                        self.assertEqual(len(set(result['pids'])),4)
                        self.assertEqual(result['children'],2)
                        self.assertEqual(result['cleanup_remaining'],0)

    def test_first_broken_stays_unconfirmed(self):
        slot=faults.folder(MISSED)
        raw={p.name:sha(read(regular(p))) for p in slot.iterdir()}
        self.assertEqual(sha(compact(raw)),'e8fd77cc9ca4c2ac0bd10a3597f3fb2ee4aef57423fdc8740f369877faf0c551')
        self.assertNotIn('pipe.json',raw)
        self.assertNotIn('outcome.json',raw)
        self.assertIn('未命中预定故障'.encode(),read(slot/'holder.log'))
        self.assertEqual([load(slot/(role+'-exit.json'))['original_wait'] for role in faults.LIMIT],[42,1,1])
        self.assertEqual(load(slot/'owner.json')['remaining'],0)
        with self.assertRaises(ValueError):
            faults.review(MISSED)

    def test_distinct_timeout_and_late(self):
        timeout,late=[faults.review(SLOTS[k][0]) for k in ('timeout','late')]
        self.assertEqual(timeout['waits'],[None,53,53])
        self.assertEqual(late['waits'],[0,54,54])
        for item in (timeout,late):
            self.assertTrue(item['late'])
            self.assertGreaterEqual(item['wait_ms'],3000)
            self.assertEqual(item['cleanup_code'],0)
        self.assertEqual(timeout['remaining_reported'],2)
        self.assertGreater(timeout['reaped_ms'],timeout['wait_ms'])

    def test_lost_receipt_is_not_an_exit(self):
        for case,expected in [('truncated',[None,56,56]),('lost',[None,None,57])]:
            name=SLOTS[case][0]
            slot=faults.folder(name)
            self.assertEqual(faults.review(name)['waits'],expected)
            self.assertFalse((slot/'target-created.json').exists() or (slot/'holder.once').exists())
        self.assertEqual(load(slot/'write-error.json')['observed'],56)
        with self.assertRaises(ValueError):
            faults.failure(slot,slot,load(slot/'request.json'))

    def test_reject_modified_evidence(self):
        for case,file,fields in [('timeout','target-exit',dict(original_wait=0)),('late','target-exit',dict(late=False)),
                ('timeout','owner',dict(remaining=0)),('timeout','reaped',dict(handle=1)),
                ('broken','pipe',dict(errno=32)),('broken','pipe',dict(sent=True)),('broken','pipe',dict(statement='other')),
                ('eof','pending',None),('lost','write-error',dict(object=1)),('truncated','denied',dict(reason='other'))]:
            def altered(path):
                obj=load(path)
                if path.name==file+'.json':
                    if fields is None:
                        obj['report']['waits']['target']=dict(code=0,late=False)
                    else:
                        obj.update(fields)
                return obj
            with self.subTest(case=case,file=file),patch.object(faults,'load',side_effect=altered),self.assertRaises(ValueError):
                faults.review(SLOTS[case][0])

    def test_historical_request_replay_only(self):
        for name in faults.HISTORY:
            slot=faults.folder(name)
            r=faults.model(slot,replay=True)
            with self.subTest(name=name),self.assertRaisesRegex(ValueError,'来源漂移'):
                faults.model(slot)
            for key in ('sources','script','start'):
                with patch.object(faults,'load',return_value=dict(r,**{key:'other'})),self.assertRaises(ValueError):
                    faults.model(slot,replay=True)

    def test_no_other_target_or_live_name(self):
        for name in ('ex030-'+'0'*32,'check-'+'0'*32,'../'+MISSED):
            with self.assertRaises(ValueError):
                faults.command(name,'target')
        with self.assertRaises(ValueError):
            faults.command(MISSED,'watch')
        for role in faults.LIMIT:
            argv=faults.command(MISSED,role)
            self.assertEqual(argv[0],str(faults.PYTHON))
            self.assertEqual(argv[6],str(faults.SELF))
            self.assertNotIn('--external-h2',argv)
