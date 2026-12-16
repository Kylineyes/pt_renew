"""小板换入的两个时序，只读交接和事件原件。"""
from copy import deepcopy
from pathlib import Path
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import priority_windows as host
from test_cli_priority_windows import BASE,ROOT,digest,events,phases
from test_cli_library_dialog import inventory
from h2_candidate import require


MODES=('switch-preview','switch-params')
MATERIALS='3f9e73b8dbb782cd4f99338fd7c07336510c693085865f4f52fa59d1bf1bfa27'
OFFLINE='v21/offline-previews'


def sequence(rows,keys,parameters):
    require(all(k['active'] is True and k['popup'] is False and k['modifiers']==0 for k in keys), '输入窗口或修饰键不符')
    request=rows['requested']
    if parameters:
        ordered=[rows['original'],keys[0],request,keys[1],rows['installed'],keys[2],rows['result']]
        require(keys[1]['focus']==keys[2]['focus']==rows['installed']['focus']=='trackLayer', '层号焦点变化')
    else:
        ordered=[rows['original'],rows['preview'],request,keys[0],rows['received'],rows['result']]
        require(rows['received']['busy'] is rows['received']['focus'] is True, 'F3 未命中加载窗口')
    stamps=[r['tick'] for r in ordered]
    require(stamps==sorted(set(stamps)), '按键、请求或结果错序')


@unittest.skipUnless((BASE/OFFLINE).is_dir(),'仅在保留原件的本机回放')
class SwitchBoard(unittest.TestCase):
    def test_offline(self):
        self.assertEqual(inventory(OFFLINE),'d090750073dda66fd895f6487df3478975cad062c9199754bca84fff8471eaa5')
        for mode in MODES:
            with self.subTest(mode=mode):
                self.check_switch(OFFLINE,mode,MATERIALS)

    def test_windows(self):
        folder='v21/windows-swap'
        base=BASE/folder
        self.assertEqual(inventory(folder),'c1a5afb9d91d35975aa03319a7a2bd6ced0b8acc8a61775819c7abf5f6569840')
        permit=host.load(base/'permit.json')
        consumed=host.load(base/'consumed.json')
        self.assertEqual(permit['operator'],'01a27d2f-33f5-725b-ab59-ef7c4cd33792')
        self.assertEqual(permit['coordinator'],'01a27b48-773c-7673-ae9d-8f79067e6016')
        self.assertEqual(permit['materials'],MATERIALS)
        self.assertEqual(permit['cases'],list(MODES))
        self.assertEqual(consumed['pin'],digest(base/'permit.json'))
        self.assertTrue(permit['issued']<=consumed['at']<permit['until']<=permit['issued']+120_000_000_000)
        for mode in MODES:
            with self.subTest(mode=mode):
                self.assertEqual(host.load(base/mode/'request.json')['stamp'],consumed['stamp'])
                self.check_switch(folder,mode,MATERIALS)
                self.assertEqual(phases(folder+'/'+mode)['result']['focus'],'boardCanvas')
                self.assertEqual(len(list((base/mode).glob('*.png'))),3)

    def test_rejected(self):
        for mode in MODES:
            path=OFFLINE+'/'+mode
            rows=phases(path)
            keys=[e for e in events(path) if 'key' in e]
            for key,value in [('active',False),('popup',True),('modifiers',1),('tick',rows['requested']['tick'])]:
                bad=deepcopy(keys)
                bad[0][key]=value
                with self.subTest(mode=mode,key=key),self.assertRaises(ValueError):
                    sequence(rows,bad,mode=='switch-params')
            if mode=='switch-params':
                keys[2]['focus']='boardCanvas'
            else:
                rows['received']['busy']=False
            with self.assertRaises(ValueError):
                sequence(rows,keys,mode=='switch-params')

    def check_switch(self,folder,mode,materials):
        live='/windows-' in folder
        base=BASE/folder
        slot=base/mode
        exe=ROOT/'build/priority-one'/base.parent.name/'priority.exe'
        self.assertEqual(digest(exe),(base.parent/'image.txt').read_text().strip().lower())
        names=host.audit(slot,mode,exe,materials,live)
        rows=phases(folder+'/'+mode)
        self.assertEqual(len(rows),len(names))
        self.assertEqual(rows['original']['revision'],2)
        self.assertIn(host.PINS['MIXED.PCB'],rows['original']['file'])
        self.assertEqual(rows['requested']['revision'],2)
        self.assertTrue(rows['requested']['hint'].startswith('正在后台读取板图'))
        keys=[row for row in events(folder+'/'+mode) if 'key' in row]
        sequence(rows,keys,mode=='switch-params')
        self.assertEqual(keys[0]['key'],0x01000032)
        self.assertEqual(keys[0]['focus'],'boardCanvas')
        result=rows['result']
        self.assertEqual(result['hwnd'],rows['original']['hwnd'])
        self.assertEqual((result['revision'],result['boards']),(3,1))
        self.assertFalse(result['dirty'] or result['undo'] or result['redo'])
        self.assertIn('当前图元：5；走线：3',result['file'])
        self.assertIn(host.PINS['B.PCB'],result['file'])
        self.assertIn('规范 CRLF',result['availability'])
        if mode=='switch-params':
            self.assertEqual(names,['original','requested','installed','result'])
            self.assertEqual(rows['installed']['revision'],3)
            self.assertEqual(rows['installed']['path'],(slot/'B.PCB').as_posix())
            self.assertIn('规范 CRLF',rows['installed']['reason'])
            self.assertNotEqual(rows['installed']['hwnd'],result['hwnd'])
            self.assertEqual([r['key'] for r in keys[1:]],[ord('1'),0x01000004])
            self.assertIn('选择参数期间板图或读取状态已变化',result['hint'])
            self.assertEqual(result['commands'],1)
        else:
            self.assertEqual(names,['original','preview','requested','received','result'])
            self.assertTrue(rows['received']['busy'] and rows['received']['focus'])
            self.assertEqual(len(keys),1)
            self.assertEqual(result['commands'],0)
            self.assertEqual(rows['preview']['revision'],2)
            self.assertIn('已载入 B.PCB',result['hint'])
