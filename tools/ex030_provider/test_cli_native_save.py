"""Windows 原生另存框：只读回放本机原件，不创建许可或桌面窗口。"""
import sys
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools'))
import priority_windows as host

PINS={
    'v11/windows-blank':(1,'63cb192f7961379a6b868b070eedb2554a7bb054f5ccc3bd4b55a8f424900427'),
    'v13/windows-shell':(4,'4ac090b6f84edb7b9c01090e7d026d90e35b54647c6b1721f25d1ddb1f8b5651'),
    'v13/windows-cancel':(0,'f39aedf468b8b221a8d0eecdb14092970921dd629aef1f128d53b8623689046d'),
    'v13/windows-replacement':(9,'4e6c56456ba418e2b68778d22390a70df8dd4a5ca61bb68df625cd2cd96efc1f'),
    'v14/windows-suggested':(0,'3b64a96fb1cfa15d00b3a22ff0cf7b98272fc32a64300712442f15b7dbda8a83'),
}


def phases(slot):
    return {r['phase']:r for r in map(host.parse,host.read(slot/'events.jsonl').splitlines()) if 'phase' in r}


@unittest.skipUnless((host.BASE/'v14/windows-suggested').is_dir(),'仅在保留原件的本机回放')
class NativeSave(unittest.TestCase):
    def test_batches(self):
        for folder,(wait,pin) in PINS.items():
            base=host.BASE/folder
            files={p.relative_to(base).as_posix():host.digest(p) for p in base.rglob('*') if p.is_file()}
            self.assertEqual(host.sha(host.compact(files)),pin)
            permit=host.load(base/'permit.json'); consumed=host.load(base/'consumed.json')
            self.assertEqual(consumed['pin'],files['permit.json'])
            self.assertEqual(permit['operator'],'01a27d2f-33f5-725b-ab59-ef7c4cd33792')
            self.assertTrue(permit['issued']<=consumed['at']<permit['until']<=permit['issued']+120_000_000_000)
            mode,=permit['cases']; slot=base/mode
            self.assertEqual(host.load(slot/'request.json')['stamp'],consumed['stamp'])
            self.assertEqual(host.load(slot/'target-exit.json')['original_wait'],wait)
            self.assertEqual({p.name for p in slot.glob('*.pcb')},{'B.PCB','MIXED.PCB'})
            for name in ['B.PCB','MIXED.PCB','A.NET','OWN.LIB']:
                self.assertEqual(host.digest(slot/name),host.PINS[name])
            if not wait:
                image=ROOT/'build/priority-one'/base.parent.name/'priority.exe'
                self.assertEqual(host.digest(image),(base.parent/'image.txt').read_text().strip().lower())
                host.audit(slot,mode,image,permit['materials'],True)

    def test_cancel_and_replace(self):
        for replace,folder in [(False,'v13/windows-cancel/native-cancel'),(True,'v14/windows-suggested/native-replace')]:
            slot=host.BASE/folder
            rows=phases(slot)
            expected=['before','native','replaced','dispatch','selected','warning','returned'] if replace else [
                      'before','native','dispatch','returned']
            self.assertEqual(list(rows),expected)
            dialog=rows['native']; end=rows['returned']
            self.assertEqual(str(dialog['owner']),rows['before']['hwnd'])
            self.assertEqual((dialog['class'],dialog['focus'],dialog['name']),('#32770','Edit','B-edited'))
            self.assertIs(rows['dispatch']['accept'],replace)
            self.assertTrue(0<rows['dispatch']['duration']<5_000_000)
            self.assertEqual(end['hwnd'],rows['before']['hwnd'])
            self.assertEqual(end['focus'],'boardCanvas')
            self.assertEqual((dialog['revision'],end['revision']),(2,3 if replace else 2))
            self.assertFalse(end['dirty'] or end['undo'] or end['redo'])
            self.assertIs(end['warned'],replace)
            self.assertIn('MIXED.PCB' if replace else 'B.PCB',end['file'])
            if replace:
                self.assertEqual(rows['replaced']['dialog'],dialog['dialog'])
                self.assertEqual(rows['replaced']['output'],rows['selected']['path'])
                self.assertEqual(rows['selected']['path'],(slot/'B-edited.pcb').as_posix())
                self.assertIn('重新另存为',rows['warning']['reason'])

    def test_failures(self):
        self.assertNotIn('dispatch',phases(host.BASE/'v11/windows-blank/native-cancel'))
        self.assertFalse((host.BASE/'v13/windows-shell/native-cancel/events.jsonl').exists())
        rows=phases(host.BASE/'v13/windows-replacement/native-replace')
        self.assertNotEqual(rows['selected']['path'],rows['replaced']['output'])
        self.assertNotIn('returned',rows)
