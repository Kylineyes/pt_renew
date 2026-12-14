"""P2 无窗回归：离屏几何、请求形状、合成起点与回执，不创建动作许可。"""
from copy import deepcopy
import json
import os
from pathlib import Path
import subprocess as sp
import tempfile
import unittest

from p1_plan import BASE,HERE
from p2_check import confirm_selection_caps,EMPTY,PANEL,PROBE,PROBE_SHA,P2,initial,point,postcondition,preflight,receipt
from read_build import NODE_REL
from read_main import load_checks
from verify import run


class Selection(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audit = load_checks()[0]
        cls.slot = BASE/'ex030-536700d3e1a744b984a8c98d9686adfa'
        cls.board = cls.slot/'A.PCB'
        cls.data = preflight()

    def test_select_handshake(self):
        from guest_probe import confirm_caps
        from unittest.mock import patch
        # 独立加载本批脚本，关闭输入后退出。只发握手，不绑定 PID，不提供任何许可。
        with tempfile.TemporaryDirectory(dir=BASE.parent/'p2') as tmp,patch.dict(os.environ,EX030_SELECT='select-ft-once'):
            os.environ.pop('EX030_PROBE_ONLY',None)
            native, = run(Path(tmp),P2/'runtime.ps1','-Serve',data=b'{"requestId":1,"tool":"handshake"}\n')
        cli = dict(ok=True,_meta=dict(runtimeId='synthetic'),result=deepcopy(native['capabilities']))
        cli['result']['supports']['observation']['treeDiff'] = True
        confirm_selection_caps(self.audit,cli,native,'synthetic')
        with self.assertRaises(ValueError):
            confirm_caps(json.dumps(cli),'synthetic')
        with self.assertRaises(ValueError):
            confirm_selection_caps(self.audit,cli,native,'other')
        for group,key in [('actions','click'),('actions','pressKey'),('windows','focus'),('observation','screenshot')]:
            for response in [cli['result'],native['capabilities']]:
                values = response['supports'][group]
                values[key] = not values[key]
                with self.assertRaises(ValueError):
                    confirm_selection_caps(self.audit,cli,native,'synthetic')
                values[key] = not values[key]

    def test_reader(self):
        self.assertEqual(len(self.data['slot']),301)
        for args,code in [(('initial','batch'),24),(('main','batch'),2),(('initial','current'),2)]:
            child = sp.Popen([P2/'select-read.exe',*args],stdin=sp.DEVNULL,stdout=sp.PIPE,stderr=sp.PIPE,
                             creationflags=sp.CREATE_NO_WINDOW)
            stdout,stderr = child.communicate(timeout=10)
            self.assertEqual((child.returncode,stderr),(code,b''))
            self.assertEqual(stdout,f'initial-batch:{child.pid}:query=false\r\n'.encode() if code==24 else b'')

    def test_sidecar(self):
        # Node 24 在内存中擦除类型，运行与打包输入相同的帧判定，不加载侧车。
        check = """
const assert = require('node:assert/strict')
const test = require('node:module').stripTypeScriptTypes(require('node:fs').readFileSync(process.argv[1],'utf8'))
const frame = new Function(test+';return selectionFrame')()
const initial = {phase:'initial',target:'123',hwnd:456}
const select = {...initial,phase:'select',x:12,y:34}
const read = {tool:'get_app_state',app:'pid:123',windowId:456,requestId:2,noScreenshot:true,restoreWindow:false}
const click = {...read,tool:'click',requestId:3,x:12,y:34,click_count:1,mouse_button:'left',windowBounds:null}
assert(!frame(read,initial,2) && !frame(click,select,3))
process.env.EX030_SELECT='select-ft-once'
assert(frame(read,initial,2) && frame(click,select,3))
for(const bad of [{windowId:1},{requestId:4},{restoreWindow:true},{noScreenshot:false},{x:13},{y:33},
  {mouse_button:'right'},{click_count:2},{element:0},{modifiers:'ctrl'},{windowBounds:{}},{app:'pid:124'}]) {
  assert(!frame({...click,...bad},select,3))
}
assert(!frame(read,select,2) && !frame(click,initial,3) && !frame(click,select,4))
process.env.EX030_PROBE_ONLY='1'
assert(!frame(read,initial,2) && !frame(click,select,3))
"""
        env = {k:os.environ[k] for k in ('SystemRoot','WINDIR')}
        sp.run([P2/NODE_REL,'-e',check,HERE/'selection-frame.ts'],env=env,check=True,timeout=12,
               stdin=sp.DEVNULL,creationflags=sp.CREATE_NO_WINDOW)

    def test_provider_offscreen(self):
        qt = Path.home()/'scoop/apps/qt6-msvc/current'
        with tempfile.TemporaryDirectory(dir=BASE.parent/'p2') as tmp:
            folder = Path(tmp)
            (folder/'A.PCB').write_bytes(self.board.read_bytes())
            env = {k:os.environ[k] for k in ('SystemRoot','WINDIR','COMSPEC','PATHEXT')}
            env.update(PATH=str(qt/'bin')+os.pathsep+str(Path(env['SystemRoot'])/'System32'),
                       QT_PLUGIN_PATH=str(qt/'plugins'),QT_QPA_PLATFORM='offscreen',TEMP=tmp,TMP=tmp,
                       USERPROFILE=tmp,HOME=tmp,APPDATA=tmp,LOCALAPPDATA=tmp)
            sp.run([PROBE,'--geometry-only'],cwd=folder,env=env,stdin=sp.DEVNULL,timeout=10,
                   check=True,creationflags=sp.CREATE_NO_WINDOW)
            rows = [json.loads(line) for line in (folder/'selection.jsonl').read_bytes().splitlines()]
            self.assertEqual(len(rows),49)
            for r in rows:
                self.assertEqual(point(r['w'],r['h']),(r['x'],r['y']))
            view = self.audit.read(self.slot/'main.reader.raw')
            (folder/'ft.txt').write_bytes(self.audit.row_match(view['rows'],PANEL)['30045'].encode())
            (folder/'runtime.ps1').write_bytes((P2/'runtime.ps1').read_bytes())
            probe = (HERE/'test-selection.ps1').read_text('utf-8').replace('requestId=2','requestId=3')
            (folder/'offline.ps1').write_bytes(probe.encode('utf-8-sig'))
            self.assertEqual(run(folder,folder/'offline.ps1'),[dict(points=49,bad=16,noInput=True)])

    def synthetic(self):
        # 只在内存派生标为合成的未选择树；原实测已选树必须原样拒绝。
        from audit_h2_batch import visible_text
        a = self.audit
        view,request,reply,cli = [a.read(self.slot/('main.'+name+'.raw')) for name in
                                  ('reader','provider-request','provider','cli')]
        hwnd = view['hwnd']
        target = dict(a.read(self.slot/'header.json')['target'],image=str(PROBE),sha256=PROBE_SHA)
        native = reply['snapshot']
        snap = cli['result']['snapshot']
        row = a.row_match(view['rows'],PANEL)
        x,y,r,b = a.row_match(view['rows'],'QApplication.mainWindow.boardCanvas')['30001']
        qt = dict(valid=True,active=True,front=True,focus=True,threadFocus=True,changes=0,downs=0,ups=0,
                  ms=50,panel=EMPTY,pid=view['pid'],hwnd=str(hwnd),revision='2',selected=False,x=x,y=y,w=r-x,h=b-y)
        args = (target,hwnd,self.board,qt,view,request,reply,cli)
        with self.assertRaises(ValueError):
            initial(a,*args)
        view['stage'] = 'initial'
        native['app'].update(name='probe',bundleId='probe',bundleIdentifier='probe')
        snap['app'].update(name='probe',bundleId='probe')
        snap['treeText'] = snap['treeText'].replace('App=batch','App=probe').replace('App: batch.','App: probe.')
        native['snapshotId'] = snap['id'] = 'synthetic-initial'
        with self.assertRaisesRegex(ValueError,'画布焦点'):
            initial(a,*args)
        after = deepcopy(native)
        after['snapshotId'] = 'synthetic-selected'
        end = dict(qt,ms=500,changes=1,downs=1,ups=1,selected=True,panel=row['30045'])
        i = view['rows'].index(row)
        row['30045'] = native['elements'][i]['value'] = EMPTY
        native['treeLines'][i] = '\t'*row['depth']+str(i)+' '+visible_text(row)
        snap['treeText'] = '\n'.join(snap['treeText'].splitlines()[:3]+native['treeLines'])
        return args,after,end

    def test_initial(self):
        args,_,_ = self.synthetic()
        self.assertEqual(initial(self.audit,*args),(1010,579))
        for key,value in [('focus',False),('hwnd','2'),('revision','3'),('selected',True),('ups',1),
                          ('panel',EMPTY+'修改'),('x',1),('w',True),('front',False)]:
            bad = deepcopy(args)
            bad[3][key] = value
            with self.subTest(key=key),self.assertRaises(ValueError):
                initial(self.audit,*bad)

    def test_receipt(self):
        args,after,end = self.synthetic()
        before = args[6]['snapshot']
        xy = initial(self.audit,*args)
        hwnd = args[1]
        request = dict(tool='click',app=args[5]['app'],requestId=3,windowId=hwnd,noScreenshot=True,
                       restoreWindow=False,mouse_button='left',click_count=1,x=xy[0],y=xy[1],windowBounds=None)
        action = dict(path='synthetic',actionName=None,fallbackReason='actionUnsupported',delivery='foreground')
        reply = dict(ok=True,action=action,requestId=3,snapshot=after)
        cli = deepcopy(args[7])
        cli['_meta']['runtimeId'] = 'synthetic-only'
        cli['result']['action'] = dict(action,targetWindowId=hwnd,targetWindowIndex=None,
                                      verification=dict(state='unverified',reason='synthetic_input'))
        snap = cli['result']['snapshot']
        snap['id'] = after['snapshotId']
        snap['treeText'] = '\n'.join(snap['treeText'].splitlines()[:3]+after['treeLines'])
        def verify():
            receipt(self.audit,before,xy,request,reply,cli,'synthetic-only',args[3],end)
        verify()
        for obj,key,value in [(request,'click_count',True),(request,'restoreWindow',True),(request,'x',2),
                              (reply,'requestId',2),(cli['_meta'],'runtimeId','other'),(snap,'id','old'),
                              (cli['result']['action'],'targetWindowId',1),(end,'changes',0)]:
            old = obj[key]
            obj[key] = value
            with self.subTest(key=key),self.assertRaises(ValueError):
                verify()
            obj[key] = old

    def test_postcondition(self):
        args,after,end = self.synthetic()
        before = args[6]['snapshot']
        def check(snapshot,row):
            postcondition(self.audit,before,snapshot,args[3],row)
        check(after,end)
        for change in [dict(snapshotId=before['snapshotId']),dict(windowId=1),dict(elements=[]),
                       dict(screenshotBase64='x'),dict(windowBounds={})]:
            with self.assertRaises(ValueError):
                check(after|change,end)
        for change in [dict(changes=2),dict(ups=0),dict(downs=2),dict(selected=False),dict(ms=30),
                       dict(panel=end['panel'].replace('附加字段：42','附加字段：43'))]:
            with self.assertRaises(ValueError):
                check(after,end|change)


if __name__=='__main__':
    unittest.main()
