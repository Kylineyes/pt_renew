"""布局版 letter-b 实机九帧只读复算，不创建新进程或查询窗口。"""
from copy import deepcopy
from pathlib import Path
import runpy
import sys
from types import SimpleNamespace
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import audit_cli_tab_visible as port
import cli_tab_layout as layout
import test_cli_tab_timed_live as previous
from guest_runtime import inventory
from h2_candidate import parse,read,sha
from h2_ownership import compact,load,same

BASE,DEST = layout.paths('v1')
SLOT = BASE/'run-8b48a9d2f66e42829a22ebad3a0a5f4a'
FOLDER = SLOT/('desktop-'+SLOT.name[4:])
PIN = '925e92161a08c7fb41b82b729d88d12160b82d92960bf6d170f45a19cae84265'
FILES = '4ec487bcd2dde3073c58543a8bd0336f0cc86dcde6a93cfda0948adfedf9d58c'
TOTALS = [1115627,1084284,1104203,1106735,1123567,1027534,1010343,1113246,1069835]


class LayoutWindows(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        script = DEST/'holder.py'
        layout.verify('v1','641bcff7c0e2354fc308679b05b1b2ab550b89048b834e058e332da5816edbd5',script)
        cls.holder = SimpleNamespace(**runpy.run_path(str(script)))
        cls.record = load(FOLDER/'joint.json')
        cls.req = load(SLOT/'letter-b-request.json')
        cls.lines = read(FOLDER/'target.out').splitlines()
        cls.qt = [parse(line) for line in cls.lines[1::2]]
        cls.frames = [parse(read(FOLDER/(s+'.out')).splitlines()[1]) for s in port.STAGES]

    def test_original_and_exit(self):
        self.assertEqual(sha(compact(inventory(SLOT))),FILES)
        permit = load(SLOT/'permit.json')
        self.assertEqual(permit['operator'],'01a27cd8-81ff-725b-ab59-ef74ec081c23')
        self.assertEqual(permit['coordinator'],'01a27b48-773c-7673-ae9d-8f79067e6016')
        self.assertEqual(permit['materials'],'8ac4f63b55e060f23096be218c14e1e48fe6ba1739214bc6ce8a8c586474e01d')
        result = self.holder.review(SLOT,'letter-b',PIN)
        self.assertIs(result['query'],True)
        self.assertEqual(result['wait'],0)
        self.assertEqual(len(self.lines),19)
        self.assertEqual(self.record['job_children'],10)
        self.assertEqual(result['timing']['gaps'],{'pre-b':35,'post-b':35})
        self.assertEqual(result['timing']['total'],[t/10000 for t in TOTALS])
        for stage,total in zip(port.STAGES,TOTALS,strict=True):
            segments = result['timing']['segments_qpc'][stage]
            self.assertGreaterEqual(min(segments.values()),0)
            self.assertEqual(sum(segments.values()),total)
            self.assertLess(total,port.LIMIT)

    def test_focus_and_guards(self):
        target = self.record['children']['target']
        self.assertEqual(len(target['guards']),18)
        self.assertEqual({g['stamp'] for g in target['guards']},{self.req['input']})
        self.assertEqual([len(f['rows']) for f in self.frames],[107,101,99,99,105,99,99,107,101])
        self.assertEqual(len({(q['thread'],q['main'],q['tree']['root']) for q in self.qt}),1)
        self.assertEqual(len({f['start'] for f in self.frames}),1)
        self.assertEqual(len({q['other'] for q in self.qt if q['popup']}),3)
        for q,f in zip(self.qt,self.frames,strict=True):
            self.assertEqual(q['focus'],'boardCanvas')
            self.assertEqual(f['start'],f['end'])
            self.assertEqual((f['nativeStart'],f['nativeEnd']),(int(q['main']),)*2)
            self.assertEqual(port.compare(q,f),dict(net='未知' if q['seq']<=2 else '空',overlap=[]))

    def test_menu_before_and_after_b(self):
        old = parse(previous.original()[1][-1])
        self.assertEqual(port.compare(old,parse(previous.response('pre-b')))['overlap'],['netlistClear','netlistSource'])
        for i in (4,7):
            q = self.qt[i]
            self.assertEqual(q['popupRect'],old['popupRect'])
            self.assertEqual(q['dock'],old['dock'])
            self.assertEqual(q['reserve'],126)
            self.assertEqual(layout.clearance(q),35)
            for key in port.NET_KEYS:
                x,y,w,h = old['tree']['fields'][key]['rect']
                self.assertEqual(q['tree']['fields'][key]['rect'],[x,y+126,w,h])
        states = [tuple(q['tree']['fields'][k]['enabled'] for k in port.ACTIONS) for q in self.qt if q['popup']]
        self.assertEqual(states,[(False,False,True),(True,False,False),(True,True,True)])

    def test_empty_then_b(self):
        self.assertEqual([q['revision'] for q in self.qt],[1]+[2]*6+[3]*2)
        self.assertEqual([q['commands'] for q in self.qt],[0]+[1]*8)
        self.assertEqual([q['boards'] for q in self.qt],[0]*7+[1]*2)
        self.assertTrue(all(not q['nets'] and not q['net'] for q in self.qt))
        for a,b in [(2,3),(5,6)]:
            self.assertTrue(same(self.qt[a]['tree'],self.qt[b]['tree']))
        # 收起弹窗只改变三个动作的可见性，不能要求两帧整树相同。
        fields = deepcopy(self.qt[7]['tree']['fields'])
        for key in port.ACTIONS:
            self.assertIs(fields[key]['visible'],True)
            fields[key]['visible'] = False
        self.assertTrue(same(fields,self.qt[8]['tree']['fields']))
        text = fields['fileInfoText']['text']
        path = Path(text.split('\n文件：',1)[1].split('\n',1)[0])
        self.assertEqual(path.parent.parent,FOLDER/'tmp')
        self.assertEqual(path.name,'B.PCB')
        self.assertIn('工作修订：3\n当前图元：2；走线：2\n',text)
        self.assertIn('原输入大小：62 字节\n原输入 SHA-256：\n'+port.B_HASH+'\n',text)

    def test_mixed_or_modified_evidence(self):
        with self.assertRaises(ValueError):
            self.holder.review(SLOT,'letter-b',previous.PIN)
        for name,key,value in [('target','forced',True),('post-b','approval','0'*64),('settled','wait',1)]:
            changed = deepcopy(self.record)
            changed['children'][name][key] = value
            with self.subTest(name=name),self.assertRaises(ValueError):
                self.holder.visible(FOLDER,self.req,changed)
        with self.assertRaises(ValueError):
            port.compare(self.qt[4],parse(previous.response('pre-b')))
