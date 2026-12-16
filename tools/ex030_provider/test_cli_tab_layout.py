"""布局批离屏原件、显示前中止和历史 Windows 遮挡反例；不创建窗口、签发或发送许可。"""
from copy import deepcopy
from pathlib import Path
import runpy
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import Mock

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import cli_tab_layout as layout
import audit_cli_tab_visible as port
import test_cli_tab_timed_live as live
from guest_runtime import inventory,digest
from h2_candidate import parse,read,sha
from h2_ownership import compact,load
from pve_witness import event_counts

SLOT,DEST = layout.paths('v1')
BUILD = '641bcff7c0e2354fc308679b05b1b2ab550b89048b834e058e332da5816edbd5'
MATERIALS = '8ac4f63b55e060f23096be218c14e1e48fe6ba1739214bc6ce8a8c586474e01d'


def rows(mode):
    return [parse(raw) for raw in read(SLOT/(mode+'.out')).splitlines()[::2]]


class Layout(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        script = DEST/'holder.py'
        layout.verify('v1',BUILD,script)
        cls.holder = SimpleNamespace(**runpy.run_path(str(script)))

    def test_binding(self):
        self.assertEqual(sha(compact({p.name:digest(p) for p in SLOT.iterdir() if p.is_file()})),
                         '6439713531a1affbdbdec676728b36ee5b349582afad080ebef96f7edc5601b9')
        self.assertEqual(sha(compact(self.holder.materials())),MATERIALS)
        self.assertEqual(self.holder.TARGET,DEST/'tab-windows.exe')
        self.assertIn(digest(self.holder.TARGET).encode(),read(DEST/'KeyReader.cs'))
        old = read(live.SLOT/'permit.json')
        data = parse(old)
        with self.assertRaises(ValueError):
            self.holder.validate_permit(old,sha(old),data['run'],data['mode'],self.holder.materials(),
                                        data['issued_ns'],data['operator'])

    def test_only_vertical_geometry_changed(self):
        for mode in port.MODES:
            current = rows(mode)
            previous = [parse(raw) for raw in read(layout.prior.PRIOR/('fast-'+mode+'.out')).splitlines()[::2]]
            self.assertEqual(len(current),9)
            for i,(before,after) in enumerate(zip(previous,current,strict=True)):
                with self.subTest(mode=mode,phase=after['phase']):
                    self.assertEqual(after['reserve'],100)
                    for key in ('popupRect','focus','receiver','selected','commands','boards','nets','revision'):
                        self.assertEqual(before.get(key),after.get(key))
                    old,new = before['tree']['fields'],after['tree']['fields']
                    self.assertEqual(new['mainWindow'],old['mainWindow'])
                    if i<2:
                        # 隐藏页按新内容高度停放在窗外，不能把负坐标当作可见页面的实际位置。
                        x,y,w,h = before['dock']
                        self.assertEqual(after['dock'],[x,y-100,w,h+100])
                        self.assertTrue(all(not new[k]['visible'] for k in port.NET_KEYS))
                    else:
                        self.assertEqual(before['dock'],after['dock'])
                        for key in port.NET_KEYS:
                            x,y,w,h = old[key]['rect']
                            self.assertEqual(new[key]['rect'],[x,y+100,w,h])

    def test_nine_stages_and_resize(self):
        for mode in port.MODES:
            result = layout.validate_rows(rows(mode),mode)
            gap = 26 if mode=='letter-b' else 25
            self.assertEqual(result,{'pre-b':gap,'post-b':gap})
            self.assertEqual(load(SLOT/(mode+'.json'))['wait'],0)
        data = rows('net')
        self.assertEqual([q['tree']['fields']['netlistSource']['rect'][2] for q in data[2:]],
                         [366,366,770,770,770,366,366])
        self.assertEqual([q['net'] for q in data],[False]*4+[True]*3+[False]*2)
        self.assertEqual([q['revision'] for q in data],[1]+[2]*6+[3]*2)

    def test_geometry_and_state_rejections(self):
        for key in port.NET_KEYS:
            for defect in ('invisible','touch','outside'):
                with self.subTest(key=key,defect=defect):
                    qt = rows('net')[4]
                    field = qt['tree']['fields'][key]
                    if defect=='invisible':
                        field['visible'] = False
                    elif defect=='touch':
                        field['rect'][1] = port.box(qt['popupRect'])[3]
                    else:
                        field['rect'][0] = -1
                    with self.assertRaises(ValueError):
                        layout.clearance(qt)
        for i,change in [(7,dict(net=True)),(4,dict(focus='netlistSearch')),(8,dict(revision=4)),
                         (5,dict(reserve=120)),(4,dict(selected=[])),(4,dict(popup=False))]:
            altered = rows('net')
            altered[i].update(change)
            with self.assertRaises(ValueError):
                layout.validate_rows(altered,'net')

    def test_windows_original_is_still_blocked(self):
        raw = live.original()[1][-1]
        frame = parse(live.response('pre-b'))
        qt = parse(raw)
        self.assertEqual(port.compare(qt,frame)['overlap'],['netlistClear','netlistSource'])
        # 即使声称有预留高度，仍须按实测几何拒绝，且不能发送续行。
        target = self.holder.GuardedTarget.__new__(self.holder.GuardedTarget)
        target.child,target.guard = Mock(),Mock()
        target.current = dict(qt,reserve=126)
        with self.assertRaisesRegex(ValueError,'竖向分离'):
            target.send(b'model')
        target.child.send.assert_not_called()
        target.guard.assert_not_called()
        # 只做几何敏感性对照，不将位移后的副本当作真实 UIA 证据。
        moved = deepcopy(target.current)
        for key in port.NET_KEYS:
            moved['tree']['fields'][key]['rect'][1] += 126
        self.assertEqual(layout.clearance(moved),35)
        with self.assertRaisesRegex(ValueError,'矩形'):
            port.compare(moved,frame)

    def test_initial_timeout_not_disconnect(self):
        probe = SLOT/'probe-1'
        self.assertEqual(sha(compact(inventory(probe))),'cdcfe5e7a6d705acab9b59570273e4c580a6f753d605c35c9649a5fcdd2cb130')
        req = load(probe/'disconnect-request.json')
        folder = probe/('desktop-'+req['nonce'])
        record = load(folder/'joint.json')
        target = record['children']['target']
        self.assertGreater(target['created']-target['started'],2_000_000_000)
        self.assertGreater(target['sent']-record['start'],20_000_000)
        self.assertNotIn('received',target)
        self.assertFalse((folder/'entry-consumed.json').exists())
        self.assertIs(record['query'],False)
        self.assertEqual(target['wait'],9)
        self.assertEqual(load(probe/'disconnect-exit.json')['original_wait'],1)
        self.assertEqual((record['job_active'],record['job_terminated']),(1,0))
        self.assertEqual(event_counts(record['job_events'],record['job_children'],record['job_owner']),
                         {child['pid']:1 for child in record['children'].values()})
        with self.assertRaises(ValueError):
            self.holder.review(probe,'disconnect')

    def test_four_pre_display_stops(self):
        probe = SLOT/'probe-2'
        self.assertEqual(sha(compact(inventory(probe))),'784990b02baf665b31f3507b43f0dce1d12655b337f83cd706f537919046b455')
        for case,code in [('disconnect',4),('wrong-use',13),('bad-confirm',13),('timeout',9)]:
            self.assertEqual(self.holder.review(probe,case),dict(case=case,wait=code,query=False))
