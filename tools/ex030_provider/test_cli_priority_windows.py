"""第一优先级原件回放。只读，不启动窗口，不消费许可。"""
import hashlib
import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools'))
import priority_async as gate

BASE = ROOT/'.local-analysis/priority-one'
PINS = {
    'v8/windows-first':'571cc5731a781a5f494ec174c7423d8628d21b02e36803b9f7301c21f4cceca6',
    'v8/windows-contexts':'f983c80dfea4e7ac0766081940f5fcc024093b23066bfa81bffdca80ae0e04d1',
    'v8/offline-b':'4b06593a4a55be27727d6383ba09b0f0e774d22a8ec0532bf6bae17d177b5be7',
    'v9/windows-style':'10239c2dc6a7ba241b2e7a47d57f40d902298d9001bc62ea04d1f5b7fa2d0c2c',
    'v9/windows-metric':'099c53c69c4d71fa579e461576d10dc990fa9f72c8394e30c97895f3b77093ad',
    'v10/windows-edges':'34e2af7c4d1b057ec7f585478b190a8705b07fd675faf06f2173e401f9ad533d',
    'async/v1':'a9b57677ad9308edc2394ed67ad4da0d62c1a113e189bfab68ec39bde8dbab50',
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def events(folder):
    return [json.loads(line) for line in (BASE/folder/'events.jsonl').read_bytes().splitlines()]


def phases(folder):
    return {e['phase']:e for e in events(folder) if 'phase' in e}


def cancel_phases(rows, case, pid, pins):
    # 仅限 v8 的两个离屏分支。其它场景可能合法地多次记录同名阶段。
    from h2_candidate import require
    early = case == 'early'
    expected = ['before', 'decision'] + (['empty', 'successor'] if early else ['refused'])
    require(case in ('early', 'late') and rows and rows[0].get('mode') == case
            and rows[0].get('platform') == 'offscreen' and rows[-1].get('closed') is True,
            '不是完整的离屏早晚对照')
    require(all(type(r.get('pid')) is int and r['pid'] == pid and type(r.get('tick')) is int
                and '失败行' not in r and '超时' not in r for r in rows), '事件身份或结果不符')
    require(all(a['tick'] <= b['tick'] for a,b in zip(rows, rows[1:])), '事件时间倒序')
    stages = [r for r in rows if 'phase' in r]
    require([r['phase'] for r in stages] == expected and
            all(a['tick'] < b['tick'] for a,b in zip(stages, stages[1:])), '阶段缺失、重复或错序')
    before, decision = stages[:2]
    require(all(type(r.get('fromStart')) is int for r in stages[:2])
            and 0 < before['fromStart'] < decision['fromStart'], '采样起点或次序不符')
    require(before['tree']['root'] == decision['tree']['root'], '采样根窗口变化')
    for row,pending in ((before,True), (decision,early)):
        tree = row['tree']
        fields = tree['fields']
        installed = not pending
        require(tree['pid'] == pid and row['busy'] is pending and fields['file.close']['enabled'] is True
                and fields['file.open']['enabled'] is fields['file.save_as']['enabled'] is installed
                and fields['status']['name'].startswith('正在后台读取板图' if pending else '已载入 A.PCB')
                and fields['fileInfoText']['text'].startswith('尚未打开文件。') is pending,
                '加载判定与当次窗口内容冲突')
    for row in stages[2:]:
        require(row['dirty'] is row['undo'] is row['redo'] is False and row['focus'] == 'boardCanvas',
                '交付后的历史、修改状态或焦点不符')
    if early:
        empty, successor = stages[2:]
        require(empty['hwnd'] == successor['hwnd'] and empty['commands'] == 1
                and empty['file'].startswith('尚未打开文件。'), '缺少同窗关板后验')
    name = 'B.PCB' if early else 'A.PCB'
    require(stages[-1]['boards'] == 1 and pins[name] in stages[-1]['file'], '交付次数或来源摘要不符')
    return {r['phase']:r for r in stages}


@unittest.skipUnless((BASE/'v9/windows-metric').is_dir(), '独立验收原件仅在本机保留')
class Replay(unittest.TestCase):
    def test_original_batches_and_exits(self):
        import priority_windows as host
        images=0
        for name,pin in PINS.items():
            base=BASE/name
            inventory={p.relative_to(base).as_posix():digest(p) for p in base.rglob('*') if p.is_file()}
            self.assertEqual(host.sha(host.compact(inventory)),pin)
            if 'windows' not in name:
                continue
            permit=host.load(base/'permit.json')
            self.assertEqual(permit['operator'],'01a27d2f-33f5-725b-ab59-ef7c4cd33792')
            self.assertEqual(permit['batch'],base.name)
            if name.endswith('style'):
                self.assertEqual(set(inventory),{'permit.json'})
                continue
            consumed=host.load(base/'consumed.json')
            self.assertEqual(consumed['pin'],digest(base/'permit.json'))
            self.assertTrue(permit['issued']<=consumed['at']<permit['until']<=permit['issued']+120_000_000_000)
            if name.endswith('first'):
                self.assertEqual(host.load(base/'extreme/target-exit.json')['original_wait'],9)
                self.assertFalse(list(base.rglob('*.png')))
                continue
            exe=ROOT/'build/priority-one'/base.parent.name/'priority.exe'
            self.assertEqual(digest(exe),(base.parent/'image.txt').read_text().strip().lower())
            for mode in permit['cases']:
                slot=base/mode
                self.assertEqual(host.load(slot/'request.json')['stamp'],consumed['stamp'])
                host.audit(slot,mode,exe,permit['materials'],True)
                images+=len(list(slot.glob('*.png')))
        self.assertEqual(images,29)

    def test_extreme_hit_and_history(self):
        rows=phases('v9/windows-metric/extreme')
        for key in ('reset','reset-again'):
            self.assertEqual((rows[key]['matched'],rows[key]['tested']),(113,113))
        for key,rev in [('picked',3),('zoom',3),('undo',4),('repicked',5),('redo',5)]:
            row=rows[key]
            self.assertEqual((row['revision'],row['dirty'],row['redo']),(rev,rev!=4,rev==4))
            self.assertIn('线宽：10 mil',row['attr'])
            self.assertIn('长度：500 mil',row['attr'])
            offset=0 if rev==4 else 900000
            for axis,num in [('X',100),('Y',100),('X',400),('Y',500)]:
                self.assertIn(f'{axis}：{num+offset} mil',row['attr'])
        self.assertLess(rows['picked']['lengthPx'],1)
        self.assertAlmostEqual(rows['picked']['lengthPx']*16,rows['zoom']['lengthPx'])

    def test_focus_and_history(self):
        rows=phases('v8/windows-contexts/placement')
        self.assertTrue(rows['busy']['hint'].startswith('正在后台读取板图'))
        self.assertEqual([rows[k]['revision'] for k in ('busy','loaded','return','history')],[2,3,5,7])
        self.assertEqual(rows['busy']['commands'],1)
        self.assertEqual(rows['loaded']['boards'],1)
        edges=phases('v10/windows-edges/edges')
        for name in ('lf','extra','embedded'):
            self.assertIn('不可用',edges[name]['availability'])
            self.assertEqual(edges[name]['commands'],0)
        for name in ('both','retained'):
            row=edges[name]
            self.assertEqual((row['revision'],row['undo'],row['redo'],row['dirty']),(8,True,True,True))
        self.assertFalse(edges['restored']['dirty'])

    def test_layout_must_not_be_admitted(self):
        for batch in ('v8/windows-contexts','v8/offline-b'):
            rows=phases(batch+'/tabs')
            self.assertTrue(rows['normal']['whole'])
            self.assertEqual(rows['normal']['overlap'],['netlistClear','netlistSource'])
            self.assertFalse(rows['narrow']['whole'])
            self.assertEqual(rows['narrow']['overlap'],[])
            self.assertTrue(rows['narrow']['tabs'][2]['clipped'])

    def test_early_vs_late(self):
        import priority_windows as host
        exe=ROOT/'build/priority-one/v8/priority.exe'
        self.assertEqual(digest(exe),'94fb928767cf46e4443da311fe9501b55f907486a7d8a446dbb3bf1bd8bd9124')
        materials='47fe71f6683975fa735d69337760bff371f0a1394de9ba49cb2a8aa49c95b848'
        for case in ('early','late'):
            folder='v8/offline-b/'+case
            slot=BASE/folder
            names=host.audit(slot,case,exe,materials,False)
            pid=host.load(slot/'target-created.json')['child']['pid']
            rows=cancel_phases(events(folder),case,pid,host.PINS)
            self.assertEqual(list(rows),names)
            self.assertTrue(rows['before']['busy'])
            self.assertIs(rows['decision']['busy'],case=='early')
            if case=='early':
                self.assertEqual((rows['empty']['boards'],rows['empty']['revision']),(0,2))
                self.assertEqual((rows['successor']['commands'],rows['successor']['revision']),(1,3))
                self.assertIn('/B.PCB\n',rows['successor']['file'])
            else:
                self.assertEqual((rows['refused']['boards'],rows['refused']['commands']),(1,0))
                self.assertIn('/A.PCB\n',rows['refused']['file'])

    def test_cancel_rejects_mixed_and_reordered_rows(self):
        import priority_windows as host
        for case in ('early','late'):
            rows=events('v8/offline-b/'+case)
            pid=rows[0]['pid']
            i=next(i for i,r in enumerate(rows) if r.get('phase')=='decision')
            decision=rows[i]
            before=next(r for r in rows if r.get('phase')=='before')
            # 交换名称但不改时钟，避免仅靠时间倒序断言通过。
            swapped=[dict(r,phase='before') if r is decision else dict(r,phase='decision') if r is before
                     else r for r in rows]
            def replace_decision(**changes):
                return rows[:i]+[dict(decision,**changes)]+rows[i+1:]
            variants = {
                '整体倒序': rows[::-1], '阶段互换': swapped, '缺少决策': rows[:i]+rows[i+1:],
                '重复决策': rows[:i]+[decision]+rows[i:], '跨进程': replace_decision(pid=pid+1),
                '跨树': replace_decision(tree=dict(decision['tree'],pid=pid+1)),
                '重复采样时刻': replace_decision(fromStart=before['fromStart']),
                '加载判定冲突': replace_decision(busy=not decision['busy']),
            }
            for reason,changed in variants.items():
                with self.subTest(case=case,reason=reason), self.assertRaises(ValueError):
                    cancel_phases(changed,case,pid,host.PINS)

    def test_session_query_only(self):
        for case in ('cancel','allow'):
            row=phases('v8/windows-contexts/session-'+case)['preserved']
            self.assertIs(row['allowed'],case=='allow')
            self.assertEqual((row['requests'],row['boards'],row['revision']),(2,0,3))
            self.assertTrue(row['dirty'] and row['undo'] and not row['redo'])

    def test_worker_branch_and_order(self):
        for mode in gate.CASES:
            folder=BASE/'async/v1'/mode
            receipt=json.loads((folder/'exit.json').read_bytes())
            self.assertEqual(receipt['wait'],0)
            self.assertEqual(receipt['image'],digest(ROOT/'build/priority-one/async/v1/gate.exe'))
            self.assertNotEqual(digest(folder/'A.NET'),digest(folder/'B.NET'))
            raw=(folder/'stdout.log').read_bytes()
            gate.audit(mode,raw)
            for modified in (raw.replace(b'offline-release',b'cancel'), raw+raw,
                             raw.replace(b'-returned',b'-aborted')):
                with self.assertRaises(ValueError):
                    gate.audit(mode,modified)
