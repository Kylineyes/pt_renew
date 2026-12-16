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
