"""库文件框与工作历史隔离：只读原始批次，不启动 GUI 或签发许可。"""
from copy import deepcopy
from pathlib import Path
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import priority_windows as host
from h2_candidate import require
from test_cli_priority_windows import BASE, ROOT, digest, events, phases

FAILED='v19/offline-chooser'
OFFLINE='v20/offline-completion'
MATERIALS='5c2750121b7e118d663a8a57220ad0fb3e1a083901287901cc642407c2607662'


def inventory(folder):
    base=BASE/folder
    return host.sha(host.compact({p.relative_to(base).as_posix():digest(p) for p in base.rglob('*') if p.is_file()}))


def selection(rows,path):
    popup,dialog,signal=(rows[k] for k in ('completion','qt-open','selected'))
    require(popup['name']==dialog['path']==signal['path']==path and popup['owner']==dialog['focus']=='fileNameEdit',
            '未选中本槽库副本或焦点异常')
    require(dialog['command']=='library.file' and dialog['placement'] is False and
            popup['tick']<=dialog['tick']<=signal['tick'],'命令、预览或顺序不符')


@unittest.skipUnless((BASE/OFFLINE).is_dir(),'仅在保留原件的本机回放')
class LibraryDialogs(unittest.TestCase):
    def test_offline(self):
        self.assertEqual(inventory(FAILED),'b85a70517bf5ff4972983543420836f54898b6c1a1504a5f16d1b7b20eef0698')
        old=FAILED+'/lib-choose'
        self.assertEqual(host.load(BASE/old/'target-exit.json')['original_wait'],9)
        self.assertNotIn('selected',phases(old))
        self.assertTrue(any(e.get('超时')=='QFileDialog' for e in events(old)))
        self.assertEqual(inventory(OFFLINE),'7022e3633ae522d49a621f2b555618c58a5b25cb8175b02f79297c3f659a00a7')
        slot=BASE/OFFLINE/'lib-choose'
        exe=ROOT/'build/priority-one/v20/priority.exe'
        self.assertEqual(host.audit(slot,slot.name,exe,MATERIALS,False),
                         ['preview','completion','qt-open','selected','offline-loaded'])
        rows=phases(OFFLINE+'/lib-choose')
        path=(slot/'OWN.LIB').as_posix()
        selection(rows,path)
        self.assertEqual(rows['offline-loaded']['path'],path)
        self.assertEqual(rows['offline-loaded']['revision'],rows['preview']['revision'])
        for field,key,value in [('selected','path','OWN.LIB'),('qt-open','placement',True),
                                ('completion','owner','boardCanvas'),('qt-open','command','file.open')]:
            changed=deepcopy(rows)
            changed[field][key]=value
            with self.subTest(key=key),self.assertRaises(ValueError):
                selection(changed,path)

    def test_windows(self):
        batch='v20/windows-lib'
        self.assertEqual(inventory(batch),'c3f813cc500a6e4664a94b70a1f13fbc70fee76fe70184a6afa3723736d7e918')
        permit=host.load(BASE/batch/'permit.json')
        self.assertEqual(permit['cases'],['lib-choose','native-lib'])
        self.assertEqual(permit['materials'],MATERIALS)
        for mode in permit['cases']:
            with self.subTest(mode=mode):
                self.check_live(batch,mode)

    def check_live(self,batch,mode):
        base=BASE/batch
        permit=host.load(base/'permit.json')
        consumed=host.load(base/'consumed.json')
        self.assertEqual(permit['operator'],'01a27d2f-33f5-725b-ab59-ef7c4cd33792')
        self.assertEqual(permit['coordinator'],'01a27b48-773c-7673-ae9d-8f79067e6016')
        self.assertIn(mode,permit['cases'])
        self.assertEqual(consumed['pin'],digest(base/'permit.json'))
        self.assertTrue(permit['issued']<=consumed['at']<permit['until']<=permit['issued']+120_000_000_000)
        self.assertEqual(host.load(base/mode/'request.json')['stamp'],consumed['stamp'])
        exe=ROOT/'build/priority-one'/base.parent.name/'priority.exe'
        self.assertEqual(digest(exe),(base.parent/'image.txt').read_text().strip().lower())
        names=host.audit(base/mode,mode,exe,permit['materials'],True)
        native=mode=='native-lib'
        middle=['filtered','shortcut','native','dispatch','cancelled'] if native else ['completion','qt-open','selected','filtered']
        self.assertEqual(names,['preview',*middle,'cleared','retained','redone','clean'])
        rows=phases(batch+'/'+mode)
        path=(base/mode/'OWN.LIB').as_posix()
        self.assertEqual(rows['filtered']['hash'],host.PINS['OWN.LIB'])
        self.assertEqual(rows['filtered']['path'],path)
        self.assertIn('匹配 1 / 1',rows['filtered']['status'])
        self.assertTrue(rows['filtered']['query'])
        self.assertIn('尚未打开 LIB',rows['cleared']['status'])
        self.assertEqual(rows['cleared']['hwnd'],rows['filtered']['hwnd'])
        self.assertNotEqual(rows['filtered']['hwnd'],rows['preview']['hwnd'])
        for key,rev,count,dirty,undo,redo in [('preview',5,2,True,True,True),('retained',5,2,True,True,True),
                                             ('redone',6,1,True,True,False),('clean',8,3,False,False,True)]:
            row=rows[key]
            self.assertEqual(row['hwnd'],rows['preview']['hwnd'])
            self.assertEqual((row['revision'],row['dirty'],row['undo'],row['redo'],row['boards']),(rev,dirty,undo,redo,0))
            self.assertIn(f'当前图元：{count}；走线：{count}',row['file'])
            self.assertIn(host.PINS['MIXED.PCB'],row['file'])
            self.assertNotIn('最近另存为：',row['file'])
        self.assertEqual(rows['preview']['file'],rows['retained']['file'])
        commands=3 if native else 4
        self.assertEqual([rows[k]['commands'] for k in ('preview','retained','redone','clean')],
                         [3,commands,commands+1,commands+3])
        if not native:
            selection(rows,path)
            return
        self.assertEqual(rows['shortcut']['focus'],'librarySearch')
        self.assertEqual((rows['shortcut']['key'],rows['shortcut']['modifiers']),(ord('O'),0x04000000))
        dialog,dispatch=rows['native'],rows['dispatch']
        self.assertEqual(dialog['class'],'#32770')
        self.assertEqual(dialog['title'],'打开旧封装库（只读）')
        self.assertEqual(str(dialog['owner']),rows['filtered']['hwnd'])
        self.assertEqual((dialog['revision'],dialog['focus'],dialog['name']),(5,'Edit',''))
        self.assertIs(dispatch['accept'],False)
        self.assertTrue(0<dispatch['duration']<host.HZ//2)
        for key in ('hwnd','focus','query','status'):
            self.assertEqual(rows['cancelled'][key],rows['filtered'][key])
