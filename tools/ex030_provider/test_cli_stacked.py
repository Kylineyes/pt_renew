"""停靠避让的独立 Qt 记录。只核原始几何，不打开窗口，不替代外部 UIA。"""
from copy import deepcopy
from pathlib import Path
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import priority_windows as host
from cli_tab_layout import ACTIONS, NET_KEYS, TAB, box, contains
from h2_candidate import require
from test_cli_priority_windows import BASE, ROOT, digest, events, phases


def check_frame(row,loaded):
    fields=row['tree']['fields']
    menu,dock,bar=row['menu'],row['dock'],row['bar']
    root=fields['mainWindow']['rect']
    require(len(fields)==10 and all(contains(root,b) for b in (menu,dock,bar)), '菜单或页签越界')
    require(row['revision']==(3 if loaded else 2),'非预期修订')
    for key,enabled in zip(ACTIONS,(True,loaded,loaded),strict=True):
        item=fields[key]
        require(item['visible'] is True and item['enabled'] is enabled and contains(menu,item['rect']), '菜单动作不符')
    require([t['name'] for t in row['tabs']]==['图层显隐','元件检索与定位（只读）',TAB]
            and all(t['selected'] is (i==2) and t['width']>=t['text']>0 for i,t in enumerate(row['tabs']))
            and sum(t['width'] for t in row['tabs'])<=bar[2], '页签裁切、顺序或选中不符')
    require(all(fields[k]['visible'] is True and contains(dock,fields[k]['rect']) for k in NET_KEYS), '网表字段不可见')
    gap=min(box(fields[k]['rect'])[1] for k in NET_KEYS)-box(menu)[3]
    require(gap==row['gap'] and gap>0,'文件菜单遮挡')
    require(fields['netlistOpen']['enabled'] is True and fields['netlistClear']['enabled'] is False
            and fields['netlistSource']['value']=='尚无网络来源' and fields['netlistStatus']['name'].startswith('尚无网表。'),
            '网表状态变化')
    text=fields['fileInfoText']['text']
    require(fields['fileInfoText']['visible'] is True and contains(root,fields['fileInfoText']['rect']), '文件信息越界')
    require(box(menu)[2]<box(fields['fileInfoText']['rect'])[0] and box(menu)[3]<box(bar)[1], '文件信息或页签受遮挡')
    require(fields['status']['visible'] is True and contains(root,fields['status']['rect'])
            and not fields['status']['name'].startswith('正在后台读取板图'), '缺少状态或仍在加载')
    if loaded:
        require('工作修订：3\n当前图元：5；走线：3' in text and '/B.PCB\n' in text and host.PINS['B.PCB'] in text,'后继 B 不符')
    else:
        require(text.startswith('尚未打开文件。') and '工作修订：' not in text, '非空板')
    return gap


LIVE='v18/windows-stack'
PIN='f53e816f8f83c57ae97acdebcfc6be6ae71dd10ad1cd51bd965a29f4f2a8f4a3'
OFFLINE={
    'v16/offline-a':(4,'a4edda99775628a44f1b29c9519a45e23beb032e38b6fa780a4690878b11345a'),
    'v16/offline-dock':(9,'854b796fa0efd97a91c2da462ae1acb402198ff5055c9930329d4a73efca9729'),
    'v17/offline-a':(4,'c4bb4dd661979a0c686e1ac69d9a67c14729f8f00a044b2800883cbe00ccc6dc'),
    'v17/offline-focus':(9,'a1ec63efd9a8f580aa2e682240f60333e575fdb0a107b3c11688011c629fa54d'),
    'v18/offline-activation':(4,'bad69ec1090608158a68b7981ee3104439a170f8c5e96133d94248e4cf02c569'),
    'v18/offline-input':(9,'1d1ab879bf096909988005b0ba78d1adb954202f24a88f897d7ba640ffa35a33'),
}


def inventory(base):
    return host.sha(host.compact({p.relative_to(base).as_posix():digest(p) for p in base.rglob('*') if p.is_file()}))


@unittest.skipUnless((BASE/'v18/offline-input').is_dir(),'仅在保留原件的本机回放')
class Stacked(unittest.TestCase):
    def test_offline(self):
        for batch,(wait,pin) in OFFLINE.items():
            base=BASE/batch
            self.assertEqual(inventory(base),pin)
            slot=base/'stacked'
            self.assertEqual(host.load(slot/'target-exit.json')['original_wait'],wait)
            created=host.load(slot/'target-created.json')
            elapsed=created['created']-host.load(slot/'request.json')['start']
            if wait==4:
                self.assertGreaterEqual(elapsed,2*host.HZ)
                self.assertFalse((slot/'events.jsonl').exists())
            else:
                rows=phases(batch+'/stacked')
                self.assertFalse(rows['drop']['floating'])
                self.assertEqual(rows['drop']['area'],1)
                self.assertLess(box(rows['drop']['selection'])[3],box(rows['drop']['layers'])[1])
                self.assertNotIn('pre-b',rows)
                self.assertFalse(events(batch+'/stacked')[-1]['closed'])
        state=phases('v18/offline-input/stacked')['canvas']
        self.assertFalse(state['active'] or state['main'] or state['selected'])
        self.assertEqual(state['focus'],'无焦点')

    def test_windows(self):
        base=BASE/LIVE
        self.assertEqual(inventory(base),PIN)
        permit=host.load(base/'permit.json')
        consumed=host.load(base/'consumed.json')
        self.assertEqual(permit['materials'],'66e10312ccc22afcd1ebd00584f1d354829ec465f7ed585cddb507ab50c12b1f')
        self.assertEqual(permit['operator'],'01a27d2f-33f5-725b-ab59-ef7c4cd33792')
        self.assertEqual(permit['cases'],['stacked'])
        self.assertEqual(consumed['pin'],digest(base/'permit.json'))
        self.assertTrue(permit['issued']<=consumed['at']<permit['until']<=permit['issued']+120_000_000_000)
        slot=base/'stacked'
        self.assertEqual(host.load(slot/'request.json')['stamp'],consumed['stamp'])
        exe=ROOT/'build/priority-one'/base.parent.name/'priority.exe'
        self.assertEqual(digest(exe),(base.parent/'image.txt').read_text().strip().lower())
        names=host.audit(slot,'stacked',exe,permit['materials'],True)
        self.assertEqual(names,['queued','empty','drop','docked','canvas','pre-b-stable','pre-b','pre-b-dismissed',
                                'post-b-stable','post-b','post-b-dismissed'])
        rows=phases(LIVE+'/stacked')
        self.assertEqual(len({e['hwnd'] for e in rows.values() if 'elapsed' in e}),1)
        self.assertEqual(len({e['tree']['root'] for e in rows.values() if 'tree' in e}),1)
        busy=rows['queued']['tree']['fields']
        self.assertTrue(busy['status']['name'].startswith('正在后台读取板图'))
        self.assertEqual([busy[k]['enabled'] for k in ACTIONS],[False,False,True])
        self.assertEqual(rows['drop']['area'],1)
        self.assertFalse(rows['drop']['floating'])
        self.assertTrue(rows['canvas']['main'] and rows['canvas']['active'])
        self.assertEqual(rows['canvas']['focus'],'boardCanvas')
        self.assertEqual(rows['pre-b']['menu'],rows['post-b']['menu'])
        for stage,loaded in [('pre-b',False),('post-b',True)]:
            row=rows[stage]
            self.assertEqual(check_frame(row,loaded),286)
            stable=rows[stage+'-stable']
            self.assertIs(stable['stable'],True)
            self.assertEqual((stable['index'],stable['focus'],stable['nets'],stable['boards']),(2,'boardCanvas',0,int(loaded)))
            for k in (*NET_KEYS,'fileInfoText'):
                self.assertEqual(row['tree']['fields'][k],stable['tree']['fields'][k])
            end=rows[stage+'-dismissed']
            self.assertEqual((end['revision'],end['commands'],end['focus']),(row['revision'],1,'boardCanvas'))
            self.assertFalse(end['dirty'] or end['undo'] or end['redo'])

    def test_corruption(self):
        original=phases(LIVE+'/stacked')['pre-b']
        for case in ('cut','hidden','covered','focus','source','enabled'):
            row=deepcopy(original)
            fields=row['tree']['fields']
            if case=='cut':
                row['tabs'][2]['width']=row['tabs'][2]['text']-1
            elif case=='hidden':
                fields['netlistClear']['visible']=False
            elif case=='covered':
                row['menu'][3]+=row['gap']+1
            elif case=='focus':
                row['tabs'][1]['selected']=True
            elif case=='source':
                fields['netlistSource']['value']='外部 NET（不与板内自动合并）'
            else:
                fields['file.close']['enabled']=True
            with self.subTest(case=case),self.assertRaises(ValueError):
                check_frame(row,False)
