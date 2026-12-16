"""只读回放 Qt 6.12 离屏会话查询，不发送 Windows 会话消息。"""
from copy import deepcopy
import unittest

from test_cli_priority_windows import BASE, ROOT, digest, phases
from test_cli_library_dialog import inventory
import priority_windows as host
from h2_candidate import require

BATCH='v23/offline-session'
MATERIALS='fc974876a0e38078c653907a9346d926c1c052cd714a0f85e44cfd71d80c43b1'


def verify(rows,dirty):
    expected=(['queued','unlocked','denied','cancel','returned','preserved','undone'] if dirty else
              ['queued','returned','unlocked','installed'])
    require(list(rows)==expected,'会话回调缺失或顺序错误')
    stamps=[r['tick'] for r in rows.values()]
    require(stamps==sorted(set(stamps)),'会话时间顺序不符')
    result=rows['returned']
    require(result['requests']==1 and result['queries']==result['cancels']==int(dirty), '询问或取消次数不符')
    require(rows['unlocked']['saving'] is dirty, '读取动作恢复时机不符')
    for stage in ['queued','returned']+(['preserved'] if dirty else []):
        r=rows[stage]
        require(r['boards']==0 and r['revision']==2+int(dirty) and r['dirty'] is dirty
                and r['undo'] is dirty and not r['redo'] and host.PINS['B.PCB'] in r['file']
                and r['file']==rows['queued']['file'], '会话结束请求改变原工作副本')
    if dirty:
        require(rows['denied']['saving'] is True and rows['cancel']['saving'] is True,
                '交互拒绝与取消未发生在会话询问内')
        end=rows['undone']
        require(end['revision']==4 and end['boards']==0 and end['redo'] and host.PINS['B.PCB'] in end['file']
                and '当前图元：5；走线：3' in end['file'], '旧请求未作废或原撤销历史丢失')
    else:
        end=rows['installed']
        require(end['revision']==3 and end['boards']==1 and not end['redo'] and host.PINS['MIXED.PCB'] in end['file'],
                '干净组未完成原请求')
    require(not end['dirty'] and not end['undo'], '收尾仍有未保存更改或可撤销项')


@unittest.skipUnless((BASE/BATCH).is_dir(),'仅在保留原件的本机回放')
class OfflineSession(unittest.TestCase):
    def test_control_and_cancel(self):
        self.assertEqual(inventory(BATCH),'544068149e8dc62d28d686b3f994cbd2d216e7fc02ed29e1594d57c0a2a85a38')
        exe=ROOT/'build/priority-one/v23/priority.exe'
        self.assertEqual(digest(exe),'536d415bd8f53ded55ffc5270d53bfcfb19d6142a447605c3a01e1c783532084')
        for mode in host.SESSION_CASES:
            with self.subTest(mode=mode):
                slot=BASE/BATCH/mode
                rows=phases(BATCH+'/'+mode)
                self.assertEqual(host.audit(slot,mode,exe,MATERIALS,False),list(rows))
                self.assertNotIn(mode,host.VISIBLE)
                verify(rows,mode=='session-dirty')

    def test_reject_partial_or_stale(self):
        rows=phases(BATCH+'/session-dirty')
        for phase,key,value in [('cancel','tick',rows['denied']['tick']),('returned','cancels',0),
                                ('unlocked','saving',False),('preserved','boards',1),('undone','redo',False)]:
            broken=deepcopy(rows)
            broken[phase][key]=value
            with self.subTest(phase=phase),self.assertRaises(ValueError):
                verify(broken,True)
        clean=phases(BATCH+'/session-clean')
        clean['returned']['queries']=1
        with self.assertRaises(ValueError):
            verify(clean,False)
