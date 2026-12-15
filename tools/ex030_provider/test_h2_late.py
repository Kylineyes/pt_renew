"""只读复核延后显示 H2 离屏原槽；突变只作用于内存。"""
from copy import deepcopy
import json
import unittest
from unittest.mock import patch

import h2_late_offline as h2
from h2_late_build import read, parse, sha, verify

SLOTS = ('offline-be08cc01a89343f9b80dde0762a9b154','offline-8b45d37655c04f988106df3a3310155f',
         'offline-fd6930460053487ab89f2323913f035d','offline-41c05a36e5134596a19580ad1095c693',
         'offline-bf2d2ce8aeb54d0f98033d9376134487','offline-03b7482c1083410bb3bf044942c44aa2')


class LateH2(unittest.TestCase):
    def test_offline_only(self):
        for case in h2.CASES:
            with self.subTest(case=case):
                args = h2.target_args(case)
                self.assertEqual(args[0],str(h2.EXE))
                self.assertEqual(args[1]=='--offline-h2',case!='reject-visible')
                self.assertEqual(h2.environment(h2.EVIDENCE)['QT_QPA_PLATFORM'],'offscreen')
        for name in ('../offline-'+'a'*32,'live','offline-A','offline-'+'a'*33):
            with self.assertRaises(ValueError):
                h2.slot_for(name)


@unittest.skipUnless(h2.EVIDENCE.is_dir(), '需要本机冻结的离屏证据')
class LateEvidence(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = verify(h2.BUILD,h2.PIN)
        cls.slot = h2.slot_for(SLOTS[0])
        cls.child = parse(read(cls.slot/'target-created.json'))['child']
        cls.token = read(cls.slot/h2.EXPECTED)
        cls.events = h2.rows(cls.slot)

    def test_frozen_results(self):
        files = {}
        for name,case in zip(SLOTS,h2.CASES,strict=True):
            slot = h2.slot_for(name)
            for p in slot.iterdir():
                files[name+'/'+p.name] = sha(read(p))
            result = h2.review(name,self.manifest)
            self.assertEqual(result,parse(read(slot/'result.json')))
            self.assertEqual(result['case'],case)
            self.assertFalse(result['visible_allowed'])
        self.assertEqual(len(files),87)
        self.assertEqual(sha(json.dumps(files,sort_keys=True).encode()),
                         'd80467185d2cb6a0eddb39bc3dbff0726a6e5e7e1eb10cdfbb9016845fb9f5de')

    def test_inputs(self):
        with self.assertRaises(ValueError):
            verify(h2.BUILD,'0'*64)
        for key in ('pid','birth','scenario','nonce'):
            altered = dict(parse(self.token),**{key:'0'})
            with self.subTest(key=key),self.assertRaises(ValueError):
                h2.check_token(json.dumps(altered).encode(),self.child)

    def test_order_and_identity(self):
        records = deepcopy(self.events)
        by_name = {e['event']:e for e in records}
        def check():
            h2.review_events(records,self.child,self.token)
        check()
        for name in ('request','watcher-finished-observed','watcher-destroyed','post-drain','business-result',
                     'outer-choice-observed','finish-pressed','finish-released','stop','exit-active','main-closed'):
            idx = records.index(by_name[name])
            records.pop(idx)
            with self.subTest(event=name),self.assertRaises(ValueError):
                check()
            records.insert(idx,by_name[name])
        for event,change in [('start',dict(platform='windows')),('request',dict(path='C.PCB')),
                             ('nested-inspect-start',dict(path='B.PCB')),('nested-inspect-return',dict(same_modal=False)),
                             ('nested-inspect-return',dict(returned=True)),('watcher-destroyed',dict(watcher='0')),
                             ('business-result',dict(control_shows=1)),('control-shown',dict(proceed_enabled=True)),
                             ('control-ready',dict(focus='同步探测 B')),('stop',dict(reason='window-close')),
                             ('pre-close',dict(attempt=2)),('exit-active',dict(box=by_name['discard-active']['box'])),
                             ('exit-choice',dict(destructive=False)),('final',dict(code=1))]:
            with self.subTest(event=event),patch.dict(by_name[event],change),self.assertRaises(ValueError):
                check()
        for field,value in [('board_signals',1),('net_signals',1),('undo',False),('document','0'),('watchers',1)]:
            with self.subTest(field=field),patch.dict(by_name['pre-close']['state'],{field:value}),self.assertRaises(ValueError):
                check()

    def test_deadlines(self):
        for start,stop,delta in [('business-destroyed','control-ready',1_500_000_000),
                                 ('control-closed','final',4_099_999_999)]:
            events = deepcopy(self.events)
            rows = {r['event']:r for r in events}
            shift = int(rows[start]['ns'])+delta-int(rows[stop]['ns'])
            idx = events.index(rows['final-geometry' if stop=='final' else stop])
            for row in events[idx:]:
                row['ns'] = str(int(row['ns'])+shift)
            with self.subTest(stop=stop),self.assertRaisesRegex(ValueError,'期限'):
                h2.review_events(events,self.child,self.token)

    def test_wait_chain(self):
        for name,key in [('target-exit.json','original_wait'),('holder-exit.json','object'),('holder-exit.json','handle')]:
            def change(path):
                data = read(path)
                if path.name==name:
                    return json.dumps(dict(parse(data),**{key:-1})).encode()
                return data
            with self.subTest(name=name,key=key),patch.object(h2,'read',side_effect=change),self.assertRaises(ValueError):
                h2.review(SLOTS[0],self.manifest)


if __name__=='__main__':
    unittest.main()
