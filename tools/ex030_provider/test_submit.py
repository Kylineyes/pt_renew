"""提交专槽只读反例：字段实测树和离屏事件只在内存构造，不连接桌面。"""
from copy import deepcopy
import json
import os
from pathlib import Path
import subprocess as sp
import tempfile
import unittest
from unittest.mock import patch

from commit_build import EXE,SHA
from p2_commit import AFTER,check_commit_frame,check_events,check_state,commit_binding
from p2_live import caps,phases
from p2_plan import BASE,ROOT,COMMIT,HERE,load_checks
from p2_port import arguments,grant
from read_build import NODE_REL
from verify import run


class Submit(unittest.TestCase):
    def setUp(self):
        self.a = load_checks()[0]
        self.slot = BASE/'ex030-35dc3e5b329241278c4cbc2424ac341b'
        self.trace = ROOT/self.slot.name/'trace'
        self.snap = self.a.read(self.trace/'response-11.raw')['snapshot']
        self.records = self.a.marks((BASE/'commit-probe/live-dry/qt.jsonl').read_bytes())
        self.original = self.a.read(self.slot/'y.json')['post']

    def sample(self):
        state = deepcopy(self.original)
        qt = state['qt']
        target = self.a.read(self.slot/'route.json')['target']
        target.update(image=str(EXE),sha256=SHA)
        rows = deepcopy(self.records)
        for i,r in enumerate(rows):
            r.update(main=qt['main'],other=qt['other'],mode='external-commit',platform='windows',pid=qt['pid'],thread=qt['thread'])
            if i>=6:
                r.update(focus='canvas',gone=True)
        state.update(qt=rows[0],dialog_exists=True)
        post = deepcopy(state)
        main = post['windows'][0]
        main.update(enabled=True,title=main['title'].replace('A.PCB','A.PCB * 已修改'))
        post.update(qt=rows[-2],dialog_exists=False,hwnd=main['hwnd'],windows=[main],threads=[qt['thread']])
        return state,post,rows,target

    def test_binding(self):
        state,_,_,target = self.sample()
        req = self.a.read(self.trace/'request-10.raw')
        req['requestId'] = 2
        reply = dict(snapshot=self.snap,ok=True,requestId=2)
        raw = self.a.read(self.slot/'y.action.raw')
        del raw['result']['action']
        tree = raw['result']['snapshot']
        tree['treeText'] = tree['treeText'].replace('keys','submit')
        tree['app'].update(name='submit',bundleId='submit')
        self.snap['app'].update(name='submit',bundleId='submit',bundleIdentifier='submit')
        view = self.a.read(self.slot/'y.reader.raw')
        view['stage'] = 'values'
        view['rows'][6]['30045'] = '15'
        def check():
            return commit_binding(self.a,state,target,self.slot/'A.PCB',view,req,reply,raw)
        xy,extra = check()
        self.assertEqual(phases('commit'),[('commit','values',2)])
        self.assertEqual(xy,(extra['element']['index'],int(state['qt']['main'])))
        args = json.loads(arguments('commit',target['pid'],state['hwnd'],xy))
        self.assertEqual(args[-6:],['--element-index',str(xy[0]),'--mouse-button','left','--click-count','1'])
        self.assertEqual(grant('commit','new',dict(pid=1,birth=2),3,(4,5),6,7,8),b'commit:new:1:2:3:4:5:6:7:8')
        for obj,bad in [(target,dict(sha256='0'*64)),(req,dict(requestId=4)),(view,dict(stage='y')),
                        (view['rows'][6],{'30045':'0'}),(state,dict(dialog_exists=False)),(state['qt'],dict(focus='x')),
                        (state['windows'][1],dict(owner=0))]:
            with patch.dict(obj,bad),self.assertRaises(ValueError):
                check()

    def test_events(self):
        before,post,rows,ident = self.sample()
        check_state(self.a,'moved',post,ident,True)
        with self.assertRaises(ValueError):
            check_state(self.a,'values',dict(before,qt=self.records[0]),ident,False)
        item = dict(before=before,after=before,final=before,post=post,issued=rows[1]['qpc']-1,
                    action_qpc=dict(provider_sent=rows[0]['qpc'],provider_received=rows[2]['qpc']),
                    marks=dict(post=rows[-2]['qpc']+1))
        with tempfile.TemporaryDirectory(dir=BASE) as tmp:
            folder = Path(tmp)
            obs = folder/'commit.observe'
            def check():
                check_events(self.a,rows,item,folder)
            obs.write_text(f"{rows[1]['qpc']},{rows[1]['qpc']+1}",encoding='ascii')
            check()
            for obj,changes in [(rows[1],dict(event='clicked')),(rows[2],dict(down=True)),(rows[3],dict(revision=2)),
                                (rows[5],dict(other='999')),(rows[-1],dict(gone=False)),(rows[-1],dict(tracks=[])),
                                (post,dict(stamp=1)),(post,dict(dialog_exists=True)),(item,dict(issued=rows[1]['qpc']+2))]:
                with patch.dict(obj,changes),self.assertRaises(ValueError):
                    check()
            obs.write_text(f"{rows[1]['qpc']},{rows[2]['qpc']}",encoding='ascii')
            with self.assertRaises(ValueError):
                check()

    def test_focus_handoff(self):
        self.records = self.a.marks((BASE/'commit-probe/focus-dry/qt.jsonl').read_bytes())
        before,post,rows,ident = self.sample()
        check_state(self.a,'moved',post,ident,True)
        focus,pressed = rows[1:3]
        self.assertEqual(focus['event'],'button-focus')
        item = dict(before=before,after=before,final=before,post=post,issued=focus['qpc']-1,
                    action_qpc=dict(provider_sent=rows[0]['qpc'],provider_received=rows[3]['qpc']),
                    marks=dict(post=rows[-2]['qpc']+1))
        with tempfile.TemporaryDirectory(dir=BASE) as tmp:
            folder = Path(tmp)
            (folder/'commit.observe').write_text(f"{pressed['qpc']},{pressed['qpc']+1}",encoding='ascii')
            check_events(self.a,rows,item,folder)
            for obj,changes in [(item,dict(issued=focus['qpc']+1)),(focus,dict(ready=True)),
                                (focus,dict(focus='other')),(pressed,dict(focus='y'))]:
                with patch.dict(obj,changes),self.assertRaises(ValueError):
                    check_events(self.a,rows,item,folder)
            with self.assertRaises(ValueError):
                check_events(self.a,[rows[0],*rows[2:]],item,folder)

    def test_pair(self):
        from p2_commit import check_pair
        snap = dict(windowId=17,app=dict(pid=1),snapshotId='before')
        res = dict(snapshot=dict(snapshotId='after'))
        req = dict(element=dict(index=2),requestId=3)
        pair = dict(pid=1,window=17,before='before',after='after',index=2,request=3,issued=20,returned=25,observed=30)
        with tempfile.TemporaryDirectory(dir=BASE) as tmp:
            folder = Path(tmp)
            (folder/'commit.observe').write_text('25,30',encoding='ascii')
            path = folder/'commit-pair.json'
            path.write_bytes(json.dumps(pair).encode())
            check_pair(self.a,folder,snap,req,res,20)
            for key in pair:
                path.write_bytes(json.dumps(dict(pair,**{key:None})).encode())
                with self.assertRaises(ValueError):
                    check_pair(self.a,folder,snap,req,res,20)

    def test_full_commit_review(self):
        from review_p2 import review
        from p2_plan import load
        name = 'ex030-0ea420a8e8c1431ea115fb949e090f82'
        sha = '579e6a4a2fb1cc2bc52e242e1495eeb8156985f7e235c2b5e74eb2c0d5686611'
        result = review('commit',name,sha)
        self.assertEqual(result['remaining'],0)
        self.assertFalse(result['dispatch_allowed'])
        self.assertEqual([r['action'] for r in result['stages']],['commit'])
        # 已消费的历史源码例外只用于读证，不能签入新的现场。
        with self.assertRaises(ValueError):
            load('commit',name,sha)

    def test_initial_refusal(self):
        slot = BASE/'ex030-a2c58b9f24064c1c92a430f5b3fbe010'
        trace = ROOT/slot.name/'trace'
        rows = self.a.marks((slot/'qt.jsonl').read_bytes())
        report = self.a.read(slot/'route.json')
        self.assertFalse(report['passed'])
        self.assertEqual((report['target_wait'],report['remaining']),(8,0))
        self.assertEqual([r['event'] for r in rows],['ready']*129+['lost','destroyed','failed'])
        self.assertTrue(all(r['revision']==2 and not r['dirty'] for r in rows))
        self.assertIn('0x8000FFFF',self.a.read(trace/'response-3.raw')['error'])
        self.assertLess(int((trace/'commit.qpc').read_bytes()),rows[-3]['qpc'])
        self.assertLess(rows[-2]['qpc'],self.a.read(trace/'received-3.json')['provider_received'])

    def test_normalized_receipt_not_whole_run(self):
        # 原始外部提交已送达，但旧校验器在独立主窗守卫前停止；只能复核原帧，不补 post。
        slot = BASE/'ex030-310d2abce28e4ca9976d62370f075691'
        trace = ROOT/slot.name/'trace'
        read = self.a.read
        item,report = read(slot/'values.json'),read(slot/'route.json')
        self.assertFalse(report['passed'])
        self.assertNotIn('post',item)
        self.assertEqual((report['remaining'],report['target_wait']),(0,0))
        check_commit_frame(self.a,read(trace/'response-2.raw')['snapshot'],item['before']['qt'],
                           read(trace/'request-3.raw'),read(trace/'response-3.raw'),read(slot/'values.action.raw'),
                           report['ready']['runtimeId'],3)
        rows = self.a.marks((slot/'qt.jsonl').read_bytes())
        self.assertEqual([r['event'] for r in rows[-8:]],['button-focus','pressed','released','accepted','clicked',
                                                         'destroyed','verified','end'])
        returned,observed = map(int,(trace/'commit.observe').read_text('ascii').split(','))
        self.assertTrue(item['issued']<=rows[-8]['qpc']<=rows[-7]['qpc']<=returned<=observed<rows[-6]['qpc'])
        self.assertTrue(rows[-1]['gone'])
        self.assertEqual(rows[-1]['tracks'],AFTER)

    def test_provider(self):
        source = r'''$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'runtime.ps1') -Serve
$s = Get-Content (Join-Path $PSScriptRoot 'frame.json') -Encoding UTF8 -Raw | ConvertFrom-Json
$env:EX030_TARGET_PID = $s.app.pid
$op = [pscustomobject]@{app=('pid:'+$s.app.pid);requestId=3;windowId=$s.windowId;tool='click';
    element=$s.elements[11];click_count=1;mouse_button='left';noScreenshot=$true;restoreWindow=$false;windowBounds=$null}
$script:commitStep=1
Assert-CommitRequest $op $s
foreach ($k in @('duplicate','element','click_count','restoreWindow','windowId','requestId','extra')) {
    $bad=$op.PSObject.Copy()
    if ($k -ne 'duplicate') { $script:commitStep=1 }
    if ($k -eq 'element') { $bad.element=$s.elements[12] }
    elseif ($k -eq 'extra') { $bad | Add-Member x 1 }
    elseif ($k -ne 'duplicate') { $bad.$k=$null }
    $denied=$false
    try { Assert-CommitRequest $bad $s } catch { $denied=$true }
    if (!$denied -or $script:commitStep -ne -1) { throw '未拒绝非法提交' }
}
Write-OrcaJson ([pscustomobject]@{ok=$true;requestId=1;capabilities=Get-CalibrationHandshake})
'''
        with tempfile.TemporaryDirectory(dir=BASE) as tmp,patch.dict(os.environ,EX030_COMMIT='move-once'):
            p = Path(tmp)
            (p/'runtime.ps1').write_bytes((COMMIT/'runtime.ps1').read_bytes())
            (p/'check.ps1').write_bytes(source.encode('utf-8-sig'))
            (p/'frame.json').write_bytes(json.dumps(self.snap).encode())
            native, = run(p,p/'check.ps1')
            cli = dict(ok=True,_meta=dict(runtimeId='test'),result=deepcopy(native['capabilities']))
            cli['result']['supports']['observation']['treeDiff'] = True
            caps(self.a,'commit',cli,native,'test')

    def test_reader(self):
        for name,expected in [('values',24),('initial',2),('x',2)]:
            p = sp.run([COMMIT/'keys-read.exe',name,'batch'],input=b'',capture_output=True,
                       creationflags=sp.CREATE_NO_WINDOW,timeout=5)
            self.assertEqual((p.returncode,p.stderr),(expected,b''))

    def test_frames(self):
        script = """
const assert = require('node:assert/strict')
const ts = require('node:module').stripTypeScriptTypes(require('node:fs').readFileSync(process.argv[1],'utf8'))
const frame = new Function(ts+';return commitFrame')()
const element = JSON.parse(process.argv[2])
const read = {requestId:2,tool:'get_app_state',app:'pid:77',windowId:43,noScreenshot:true,restoreWindow:false}
const guard = {target:'77',hwnd:43,element,phase:'commit'}
const op = {...read,tool:'click',requestId:3,element,mouse_button:'left',click_count:1,windowBounds:null}
assert(frame(read,{...guard,phase:'values'},2))
assert(frame(op,guard,3))
for(const bad of [{key:'enter'},{windowId:4},{click_count:2},{x:1},{requestId:5},{restoreWindow:true},
                   {element:{...element,name:'取消'}},{element:{...element,runtimeId:[1,2]}}]) {
  assert(!frame({...op,...bad},guard,3))
}
"""
        sp.run([COMMIT/NODE_REL,'-e',script,HERE/'commit-frame.ts',json.dumps(self.snap['elements'][11])],
               stdin=sp.DEVNULL,timeout=10,check=True,creationflags=sp.CREATE_NO_WINDOW,
               env=dict(SystemRoot=os.environ['SystemRoot'],EX030_COMMIT='move-once'))


if __name__=='__main__':
    unittest.main()
