"""只读核当前基线和已归档的外部投影，不签发或复用旧资格。"""
from copy import deepcopy
import unittest
from unittest.mock import patch

from test_cli_priority_windows import BASE, ROOT, digest, phases
from test_cli_cold_uia import common, conflicts, sample
import priority_candidate as candidate
import priority_windows as host
from priority_uia import STATE_CASES, audit_reader
from priority_projection import compare_state, match_runtime
from async_product_client.product import WindowPolicy


VERSION = 'v36'
MATERIALS = '5cdc801dcb00a34d30639f1d0af3a777cf6442eecd349b228040dfa0a66815f0'
COMPARISON = 'efc734d824f338c6c4535cdcc57990fee20b1dcdbc3224b514d2cded1f387fc5'


class ProjectionIdentity(unittest.TestCase):
    def test_text_or_id_suffix_alone_cannot_bind_a_control(self):
        rect = [10,20,110,50]
        field = dict(id=2**31+2,rect=rect,enabled=True,focus=False)
        actual = dict(runtime=[42,15,4,2-2**31], rect=rect, hwnd=0, enabled=True, focus=False, offscreen=False)
        root = dict(runtime=[42,15],rect=[0,0,400,300])
        tree = dict(hwnd=15, nodes=[root,actual])
        self.assertIs(match_runtime(tree, field),actual)
        for change in (dict(runtime=[42,16,4,2-2**31]),dict(rect=[11,20,111,50]),
                       dict(offscreen=None),dict(enabled=1),dict(focus=True)):
            with self.subTest(change=change), self.assertRaises(ValueError):
                match_runtime(dict(tree,nodes=[root,dict(actual,**change)]),field)
        with self.assertRaises(ValueError):
            match_runtime(dict(tree,nodes=[root,actual,actual]),field)


class CurrentInputs(unittest.TestCase):
    @unittest.skipUnless((BASE/VERSION/'comparison.json').is_file(), '本机比对报告')
    def test_new_image_or_claimed_permission_invalidates_comparison(self):
        path = BASE/VERSION/'comparison.json'
        original = host.load(path)
        for changes in (dict(dispatch_allowed=True), dict(ready_for_live=True), dict(images={}),
                        dict(frozen_files=146), dict(materials='旧材料')):
            with self.subTest(changes=changes), patch.object(candidate,'snapshot',return_value=dict(original,**changes)), \
                    self.assertRaises(ValueError):
                candidate.verify(path, COMPARISON, None, MATERIALS)

    def test_extra_missing_or_unexplained_changes(self):
        old = {k: [1,'旧'] for k in candidate.CHANGED}
        new = {k: [2,'新'] for k in candidate.CHANGED}
        old['same'] = new['same'] = [3,'未改']
        self.assertEqual(set(candidate.difference(old, new, candidate.CHANGED)), candidate.CHANGED)
        for altered in (dict(new, extra=[1,'新']), dict(new, same=[1,'变化']),
                        {k:v for k,v in new.items() if k!='same'}, old):
            with self.subTest(names=list(altered)), self.assertRaises(ValueError):
                candidate.difference(old, altered, candidate.CHANGED)
        with self.assertRaises(ValueError):
            candidate.difference(old, new, candidate.CHANGED | {'same'})

    @unittest.skipUnless((BASE/VERSION/'comparison.json').is_file(), '本机当前版本比对原件')
    def test_comparison_is_not_authority(self):
        base = BASE/VERSION
        self.assertEqual(digest(base/'comparison.json'), COMPARISON)
        data = host.load(base/'comparison.json')
        self.assertEqual(data['materials'], MATERIALS)
        self.assertEqual((data['source_count'], data['frozen_files']), (155,147))
        self.assertEqual(set(data['changes']), candidate.CHANGED)
        self.assertEqual(data['reference'], candidate.REFERENCE)
        self.assertEqual(data['current'], 'a80fdb02e16063b588bda05a5da6794267031391')
        self.assertEqual(data['manifest'], candidate.MANIFEST)
        self.assertEqual(data['frozen'], candidate.FROZEN)
        self.assertIs(data['dispatch_allowed'], False)
        self.assertIs(data['ready_for_live'], False)
        for name, code in [('priority',5), ('observe',2)]:
            refusal = host.load(base/(name+'-refused.json'))
            self.assertEqual(refusal['code'], code)
            self.assertEqual(data['images'][name+'.exe'][1], refusal['image'])
        # 同一路径在构建前后对应两个不同映像，均不能替代实验目标。
        inventory = BASE/'v36-inventory.json'
        self.assertEqual(digest(inventory), '8599758c19fe9bfb8ef739a9df30bb136f8a145cac6321240b737ef3539bc194')
        scan = host.load(inventory)
        goal = scan['expected']['pt_renew_sha256']
        self.assertNotIn(goal, scan['found'].values())
        self.assertNotEqual(data['images']['pt-renew.exe'][1], goal)
        self.assertFalse(any(scan['dependencies']['base_wrappers'].values()))
        self.assertIs(scan['dispatch_allowed'], False)


FOLDER = VERSION+'/windows-projection'
INVENTORY = 'ebfbcee2daf2fb8356478b05ed60ab65395d702111c02f49b3132f9ef250d660'


@unittest.skipUnless((BASE/FOLDER).is_dir(), '本机主窗双轮对照原件')
class StateWindows(unittest.TestCase):
    def test_reader_receipts_and_state(self):
        exe = common(self, VERSION, FOLDER, list(STATE_CASES), MATERIALS, INVENTORY,
                     operator='01a27fdf-2945-7149-bbf1-81fa0c05c7d9', coordinator='01a27fdb-1dec-7149-bbf1-81f84de56119')
        base = BASE/FOLDER
        self.assertEqual(host.load(base/'permit.json')['comparison'], COMPARISON)
        states = []
        for mode in STATE_CASES:
            with self.subTest(mode=mode):
                data, qt = sample(self, exe, FOLDER, mode, ['canvas','ready','observed'])
                states.append(compare_state(data, qt, base/mode, host.STATE_PINS))
                self.assertEqual(conflicts(data), {'canvas','netlistOpen','copperAnalyze','root-id','root-class'})
                self.assertNotEqual(WindowPolicy('B.PCB').title(False), qt['ready']['title'])
        self.assertEqual(states, ['无来源','已映射','保留','无来源','保留'])

    def test_consistent_but_wrong_rounds_are_rejected(self):
        slot = BASE/FOLDER/'uia-state-retained'
        qt = phases(FOLDER+'/'+slot.name)
        original = host.load(slot/'uia.json')
        self.assertEqual(compare_state(original,qt,slot,host.STATE_PINS),'保留')
        for key, change in [('netlistStatus',dict(value='')), ('netlistStatus',dict(name='尚无网表。')),
                            ('netlistDetails',dict(value='')), ('fileInfoText',dict(readOnly=None)),
                            ('netlistSearch',dict(legacyValue='')), ('copperAnalyze',dict(enabled=False)),
                            ('boardCanvas',dict(id='boardCanvas')), ('boardCanvas',dict(type=50033))]:
            data = deepcopy(original)
            for view in data['rounds']:
                node, = [n for n in view['windows'][0]['nodes'] if (n['id'] or '').endswith('.'+key)]
                node.update(change)
            with self.subTest(key=key, change=change), self.assertRaises(ValueError):
                compare_state(data,qt,slot,host.STATE_PINS)

    def test_agreement_does_not_replace_source_checks(self):
        slot = BASE/FOLDER/'uia-state-loaded'
        qt = phases(FOLDER+'/'+slot.name)
        data = host.load(slot/'uia.json')
        for key in ('netlistStatus', 'netlistDetails', 'fileInfoText'):
            changed = deepcopy(qt)
            external = deepcopy(data)
            fields = changed['canvas']['projection']['fields']
            text = fields[key]['text']
            if key == 'netlistStatus':
                text = text.replace('/A.NET','/OTHER.NET')
            else:
                pin = host.PINS['A.NET' if key == 'netlistDetails' else 'B.PCB']
                text = text.replace(pin, '0'*64)
            self.assertNotEqual(fields[key]['text'],text)
            fields[key]['text'] = text
            if key == 'fileInfoText':
                changed['canvas']['file'] = text
            for view in external['rounds']:
                node, = [n for n in view['windows'][0]['nodes'] if (n['id'] or '').endswith('.'+key)]
                if key=='netlistStatus':
                    node['name'] = text
                else:
                    node.update(value=text,legacyValue=text)
            with self.subTest(key=key), self.assertRaises(ValueError):
                compare_state(external,changed,slot,host.STATE_PINS)

    def test_cleared_is_not_proof_of_no_load(self):
        slot = BASE/FOLDER/'uia-state-cleared'
        qt = phases(FOLDER+'/'+slot.name)
        data = host.load(slot/'uia.json')
        self.assertEqual(compare_state(data,qt,slot,host.STATE_PINS),'无来源')
        qt['canvas']['results'] = []
        with self.assertRaisesRegex(ValueError,'实际加载信号序列不同'):
            compare_state(data,qt,slot,host.STATE_PINS)

    def test_timing_does_not_allow_disjoint_qt_samples(self):
        slot = BASE/FOLDER/'uia-state-loaded'
        req = host.load(slot/'request.json')
        exe = ROOT/'build/priority-one'/VERSION/'priority.exe'
        data = audit_reader(slot,exe,req)
        data['timings'][1]['begin'] = data['timings'][0]['walked']
        with patch('priority_uia._reader',return_value=data), self.assertRaisesRegex(ValueError,'未夹住冷读'):
            audit_reader(slot,exe,req)
