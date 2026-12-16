"""开发版 Windows 模态双轮见证。仅回放，不创建进程、授权或输入。"""
from copy import deepcopy
import unittest

from test_cli_priority_windows import BASE, events
from test_cli_cold_uia import common, sample
from priority_uia_fields import witness_conflicts


FOLDER = 'v27/windows-witness'
CASES = ['uia-dirty', 'uia-tab', 'native-uia-net']
MATERIALS = '8c97d02e3ae1180a54046ea57bc72a9ffef06f8b91e56efc63b631be55ef87db'
INVENTORY = '4a59764c67f1cf6d04b7d43604145cfd53e65843c1cdc8b03b58d6dbac62559a'


@unittest.skipUnless((BASE/FOLDER).is_dir(), '仅在保留本机 Windows 原件时回放')
class WindowWitness(unittest.TestCase):
    def setUp(self):
        self.exe = common(self, 'v27', FOLDER, CASES, MATERIALS, INVENTORY,
                          operator='01a27f77-3e27-7769-ba11-f682fadacb9b',
                          coordinator='01a27f62-464d-7769-ba11-f67f73627e75')

    def original(self, mode):
        shell = mode == 'native-uia-net'
        phases = (['before-file', 'ready', 'observed', 'cancelled'] if shell else
                  ['dialog', 'ready', 'observed', 'preserved'])
        data, qt = sample(self, self.exe, FOLDER, mode, phases)
        rows = events(FOLDER + '/' + mode)
        samples = [r for r in rows if 'sample' in r]
        slot = BASE/FOLDER/mode
        markers = {p.name: p.read_bytes() for p in slot.glob('sample-*')}
        self.assertEqual(markers, {f'sample-{i}.{suffix}': data['nonce'].encode('ascii')
                                   for i in range(len(samples)) for suffix in ('ask', 'ack')})
        keys = [(r['key'], r['modifiers']) for r in rows if 'key' in r]
        # 两次 Tab 分别在对话框取样前和外部读取结束后，未发送回车。
        tabs = [r['tick'] for r in rows if r.get('key') == 0x01000001]
        if mode == 'uia-tab':
            self.assertLess(tabs[0], qt['dialog']['tick'])
            self.assertLess(qt['observed']['tick'], tabs[1])
        self.assertEqual(keys, [] if shell else [(0x01000007, 0)] +
                         [(0x01000001, 0)] * (2 if mode == 'uia-tab' else 0) + [(90, 0x04000000)])
        return data, qt, samples

    def test_default_and_focus_moved(self):
        for mode in CASES[:2]:
            with self.subTest(mode=mode):
                data, qt, samples = self.original(mode)
                issues = {'主窗启用状态冲突', '未证实唯一默认取消'}
                if mode == 'uia-tab':
                    issues.add('焦点已移至放弃更改')
                self.assertEqual(witness_conflicts(mode, data, qt, samples), issues)
                nodes = data['rounds'][0]['windows'][1]['nodes']
                states = {n['name']: n['currentState'] for n in nodes if n['class'] == 'QPushButton'}
                expected = '取消' if mode == 'uia-dirty' else '放弃更改'
                self.assertEqual(states, {name: 0x100004 if name == expected else 0x100000
                                          for name in ('取消', '放弃更改')})
                after = qt['preserved']
                self.assertEqual(after['revision'], 3)
                self.assertTrue(after['dirty'] and after['undo'] and not after['redo'])
                self.assertEqual(after['focus'], 'boardCanvas')
                self.assertIn('当前图元：4；走线：2', after['file'])

    def test_cancel_default_bit_cannot_override_focus_or_unavailable_state(self):
        # 只在内存副本中模拟一致的双轮错误；原件的两个按钮均无默认位。
        for mode, state in [('uia-tab', 0x100100), ('uia-dirty', 0x100105)]:
            with self.subTest(mode=mode):
                original, qt, samples = self.original(mode)
                data = deepcopy(original)
                for frame in data['rounds']:
                    cancel, = [node for node in frame['windows'][1]['nodes']
                               if node['class'] == 'QPushButton' and node['name'] == '取消']
                    self.assertIs(cancel['enabled'], True)
                    cancel.update(state=state, currentState=state)
                if mode == 'uia-tab':
                    self.assertIn('焦点已移至放弃更改', witness_conflicts(mode, data, qt, samples))
                else:
                    with self.assertRaisesRegex(ValueError, '控件 Legacy 状态冲突'):
                        witness_conflicts(mode, data, qt, samples)

    def test_stale_or_substituted_sample(self):
        data, qt, samples = self.original('uia-dirty')
        for change in (dict(sample=True), dict(thread=0), dict(front='0'), dict(pid=0),
                       dict(tick=data['timings'][1]['walked'])):
            broken = deepcopy(samples)
            broken[1].update(change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                witness_conflicts('uia-dirty', data, qt, broken)
        for change in (dict(effective=1), dict(accessibleDefault=False), dict(reject=False),
                       dict(id=samples[0]['buttons'][1]['id']), dict(rect=[1, 2, 3, 4])):
            frame, broken = deepcopy(qt), deepcopy(samples)
            for row in [frame['dialog'], *broken]:
                row['buttons'][0].update(change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                witness_conflicts('uia-dirty', data, frame, broken)
        broken = deepcopy(samples)
        broken[2]['buttons'][0]['focus'] = 1
        with self.assertRaisesRegex(ValueError, '按钮变化'):
            witness_conflicts('uia-dirty', data, qt, broken)

    def test_native_visible_does_not_fill_uia_unknown(self):
        data, qt, samples = self.original('native-uia-net')
        self.assertEqual(witness_conflicts('native-uia-net', data, qt, samples),
                         {'主窗启用状态冲突', '窗口根可见性未知', '文件名(N):可见性未知'})
        nodes = data['rounds'][0]['windows'][1]['nodes']
        for node in nodes:
            if node['id'] in (None, '1148'):
                self.assertIsNone(node['currentOffscreen'])
                self.assertIs(node['fallbackOffscreen'], False)
        self.assertEqual(qt['cancelled']['loaded'], 0)
        self.assertEqual(qt['before-file']['file'], qt['cancelled']['file'])
        self.assertEqual(qt['cancelled']['revision'], 2)
        self.assertFalse(qt['cancelled']['dirty'])

    def test_wrong_native_hit_or_default_substitution(self):
        data, qt, samples = self.original('native-uia-net')
        for change in (dict(edit=0), dict(centerHit=1), dict(visible=False), dict(minimized=True),
                       dict(rect=[1, 2, 3, 4])):
            broken = deepcopy(data)
            broken['native']['visibility'].update(change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                witness_conflicts('native-uia-net', broken, qt, samples)
        for change in (dict(currentOffscreen=False), dict(offscreen=False), dict(currentState=0)):
            broken = deepcopy(data)
            for view in broken['rounds']:
                edit, = [n for n in view['windows'][1]['nodes'] if n['id'] == '1148']
                edit.update(change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                witness_conflicts('native-uia-net', broken, qt, samples)
