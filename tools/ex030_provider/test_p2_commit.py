"""只读字段现场及离屏时序。所有点击请求和响应仅为内存反例，绝不连接运行时。"""
from copy import deepcopy
import unittest
from unittest.mock import patch

from guest_runtime import digest
from p2_commit import move_button,check_commit_frame
from p2_plan import BASE,ROOT,load_checks
from p2_keys import check_end


class Commit(unittest.TestCase):
    def setUp(self):
        self.a = load_checks()[0]
        slot = BASE/'ex030-35dc3e5b329241278c4cbc2424ac341b'
        trace = ROOT/slot.name/'trace'
        frame = trace/'response-11.raw'
        self.assertEqual(digest(frame),'b691f0af8364ab8acf92099bee460c0ad449534916b2851cbd37cb367ade5c78')
        self.snap = self.a.read(frame)['snapshot']
        self.qt = self.a.read(slot/'y.json')['post']['qt']
        self.slot = slot
        self.cli = self.a.read(slot/'y.action.raw')

    def test_actual_cancel(self):
        records = self.a.marks((self.slot/'qt.jsonl').read_bytes())
        check_end(records,values=True)
        self.assertEqual(records[-1]['writes'],self.qt['writes'])
        self.assertTrue(records[-1]['rejected'])
        self.assertEqual(self.cli['result']['action']['actionName'],'setValue')
        self.assertEqual(self.cli['result']['snapshot']['id'],self.snap['snapshotId'])
        with self.assertRaises(ValueError):
            move_button(self.a,self.snap,records[-1])

    def test_unique_button(self):
        def find():
            return move_button(self.a,self.snap,self.qt)
        button = find()
        cancel = next(e for e in self.snap['elements'] if e['name']=='取消')
        self.assertEqual(button['name'],'移动')
        self.assertEqual(button['automationId'],cancel['automationId'])
        for bad in [dict(name='取消'),dict(isDisabled=True),dict(className='QLabel'),dict(actions=['SetValue']),
                    dict(runtimeId=cancel['runtimeId']),dict(frame=cancel['frame']),dict(index=cancel['index']),
                    dict(frame=dict(button['frame'],x=-1))]:
            with patch.dict(button,bad),self.assertRaises(ValueError):
                find()
        for bad in [dict(focus='x'),dict(y='0'),dict(phase='filled'),dict(ready=False),dict(other='1')]:
            with patch.dict(self.qt,bad),self.assertRaises(ValueError):
                find()
        with patch.dict(cancel,name='移动'),self.assertRaises(ValueError):
            find()

    def test_synthetic_frame(self):
        snap = self.snap
        button = move_button(self.a,snap,self.qt)
        req = dict(requestId=13,tool='click',app='pid:'+str(self.qt['pid']),element=deepcopy(button),
                   windowId=snap['windowId'],windowBounds=None,restoreWindow=False,noScreenshot=True,
                   mouse_button='left',click_count=1)
        meta = dict(path='accessibility',actionName='primaryAction',delivery='foreground',fallbackReason=None)
        res = dict(ok=True,requestId=13,snapshot=deepcopy(snap),action=meta)
        cli = self.cli
        cli['_meta']['runtimeId'] = 'offline'
        cli['result']['action'] = dict(meta,targetWindowId=snap['windowId'],targetWindowIndex=None,
                                       verification=dict(state='unverified',reason='accessibility_action_unasserted'))
        tree = cli['result']['snapshot']
        tree['id'] = res['snapshot']['snapshotId'] = 'synthetic-new'
        def check():
            check_commit_frame(self.a,snap,self.qt,req,res,cli,'offline',13)
        check()
        for reason in [None,dict(state='verified'),dict(state='unverified',reason='window_changed'),
                       dict(state='unverified',reason='synthetic_input')]:
            with patch.dict(cli['result']['action'],verification=reason),self.assertRaises(ValueError):
                check()
        for bad in [dict(click_count=2),dict(mouse_button='right'),dict(restoreWindow=True),dict(key='enter'),
                    dict(windowId=int(self.qt['main'])),dict(element=snap['elements'][-1])]:
            with patch.dict(req,bad),self.assertRaises(ValueError):
                check()
        for bad in [dict(ok=False),dict(error='app_not_found'),dict(requestId=12),
                    dict(action=dict(meta,verification=dict(state='unverified',reason='window_changed')))]:
            with patch.dict(res,bad),self.assertRaises(ValueError):
                check()
        for bad in [dict(windowId=int(self.qt['main'])),dict(snapshotId=snap['snapshotId']),
                    dict(app=dict(snap['app'],pid=1))]:
            with patch.dict(res['snapshot'],bad),self.assertRaises(ValueError):
                check()
        with patch.dict(tree['window'],id=int(self.qt['main'])),self.assertRaises(ValueError):
            check()
        with patch.dict(cli['result']['action'],targetWindowId=int(self.qt['main'])),self.assertRaises(ValueError):
            check()
        with patch.dict(res['snapshot']['elements'][button['index']],runtimeId=[42,99]),self.assertRaises(ValueError):
            check()

    def test_offscreen_timeline(self):
        folder = BASE/'commit-probe/press'
        result = self.a.read(folder/'result.json')
        self.assertEqual(result,dict(wait=0,before=self.a.BOARD_SHA,after=self.a.BOARD_SHA,
                                     probe='31f3c81605daf9e76c19bd1e76a141ecd3aebe0579cf44be3414b2c3c89de8da'))
        rows = self.a.marks((folder/'commit.jsonl').read_bytes())
        self.assertEqual([r['event'] for r in rows],
                         ['invoke','pressed','return','released','accepted','clicked','destroyed','unwound','verified'])
        self.assertEqual([r['us'] for r in rows],sorted(r['us'] for r in rows))
        self.assertLess(rows[2]['us'],rows[3]['us'])
        for i,row in enumerate(rows):
            self.assertEqual(row['platform'],'offscreen')
            self.assertEqual(row['down'],i in (1,2))
            self.assertEqual(row['revision'],2 if i<4 else 3)
            for field in ('visible','modal','selected'):
                self.assertEqual(row[field],i<4)
            for field in ('dirty','undo'):
                self.assertEqual(row[field],i>=4)
            self.assertFalse(row['redo'])


if __name__=='__main__':
    unittest.main()
