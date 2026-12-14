"""串联边界离线反例。旧槽只提供单帧样本，不用作连续送达证据。"""
from copy import deepcopy
import json
import os
from pathlib import Path
import subprocess as sp
import tempfile
import unittest
from unittest.mock import patch

from chain_build import ROUTE,chain_script
from p2_live import caps,phases
from p2_plan import BASE,HERE,ROOT,VALUES,load_checks
from p2_port import following,stable
from p2_values import check_continuity,check_transition
from read_build import NODE_REL
from verify import run


class Chain(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audit = load_checks()[0]
        cls.values = BASE/'ex030-35dc3e5b329241278c4cbc2424ac341b'
        cls.frames = []
        for slot,offset,limit in [('ex030-cdb4a125fc2048fabb6b97d1960f095b',0,3),
                                  (cls.values.name,2,11),('ex030-0ea420a8e8c1431ea115fb949e090f82',12,3)]:
            trace = ROOT/slot/'trace'
            for n in range(2,limit+1):
                req = cls.audit.read(trace/f'request-{n}.raw')
                req['requestId'] += offset
                cls.frames.append(dict(req=req,snap=cls.audit.read(trace/f'response-{n}.raw')['snapshot']))

    def test_route(self):
        self.assertEqual(phases('chain'),list(zip(['select','m','t','set-x','tab','set-y','commit'],
                         ['initial','main','menu','x','filled','y','values'],range(2,16,2))))
        self.assertEqual([following('chain',a) for a,_,_ in ROUTE],[p for _,p,_ in ROUTE[1:]]+['moved'])

    def test_frames(self):
        script = """
const assert = require('node:assert/strict')
const fs = require('node:fs')
const ts = require('node:module').stripTypeScriptTypes(fs.readFileSync(process.argv[1],'utf8'))
const frame = new Function(ts+';return chainFrame')()
for (const op of JSON.parse(fs.readFileSync(0,'utf8'))) {
  const n = op.requestId
  const guard = {...op,target:op.app.slice(4),hwnd:op.windowId}
  assert(frame(op,guard,n))
  for(const bad of [{restoreWindow:true},{requestId:n+2},{windowId:1},{app:'pid:1'},{noScreenshot:false},
                    {key:'enter'},{element:{...op.element,runtimeId:[12,34]}},{click_count:2},{value:'99'},{x:-1}]) {
    assert(!frame({...op,...bad},guard,n))
  }
  if(n%2) for(let j=3;j<=15;j+=2) if(j!==n) assert(!frame({...op,requestId:j},guard,j))
  for(const name of ['EX030_PROBE_ONLY','EX030_KEYS','EX030_COMMIT','EX030_SELECT']) {
    process.env[name]='1'; assert(!frame(op,guard,n)); delete process.env[name]
  }
}
"""
        sp.run([VALUES/NODE_REL,'-e',script,HERE/'chain-frame.ts'],timeout=10,check=True,
               input=json.dumps([v['req'] for v in self.frames]).encode(),creationflags=sp.CREATE_NO_WINDOW,
               env=dict(SystemRoot=os.environ['SystemRoot'],EX030_CHAIN='move-seven'))

    def test_provider(self):
        script = r'''$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'runtime.ps1') -Serve
$frames = Get-Content (Join-Path $PSScriptRoot 'frames.json') -Encoding UTF8 -Raw | ConvertFrom-Json
$hello = Invoke-OrcaOperation ([pscustomobject]@{requestId=1;tool='handshake'})
if (!$hello.ok -or $script:nextFrame -ne 2) { throw '握手失败' }
foreach ($n in @(3,2)) {
    $rejected = $false
    try { $null = Invoke-OrcaOperation $frames[$n-2].req } catch { $rejected = $true }
    if (!$rejected -or $script:nextFrame -ne -1) { throw '越序未封闭' }
}
foreach ($n in @(3,5,7,9,11,13,15)) {
    $s = $frames[$n-3].snap
    $op = $frames[$n-2].req
    $env:EX030_TARGET_PID = $s.app.pid
    $script:keyStep = ($n-5)/2
    $script:commitStep = 1
    $fn = if ($n -eq 3) {'Assert-SelectionRequest'} elseif ($n -eq 15) {'Assert-CommitRequest'} elseif ($n -in @(9,13)) {'Assert-FieldRequest'} else {'Assert-KeyRequest'}
    $null = & $fn $op $s
    $rejected = $false
    try { $null = & $fn $op $s } catch { $rejected = $true }
    if (!$rejected) { throw '单帧重复未拒绝' }
}
Write-OrcaJson ([pscustomobject]@{ok=$true;requestId=1;capabilities=$hello.capabilities})
'''
        with tempfile.TemporaryDirectory(dir=BASE) as tmp,patch.dict(os.environ,EX030_CHAIN='move-seven'):
            p = Path(tmp)
            (p/'runtime.ps1').write_bytes(chain_script())
            (p/'check.ps1').write_bytes(script.encode('utf-8-sig'))
            (p/'frames.json').write_bytes(json.dumps(self.frames).encode())
            native, = run(p,p/'check.ps1')
            cli = dict(ok=True,_meta=dict(runtimeId='test'),result=deepcopy(native['capabilities']))
            cli['result']['supports']['observation']['treeDiff'] = True
            caps(self.audit,'chain',cli,native,'test')
            for mode in ('select','values','commit'):
                with self.assertRaises(ValueError):
                    caps(self.audit,mode,cli,native,'test')

    def test_seven_reads(self):
        from chain_build import EXE,SHA
        from p2_check import initial
        from p2_keys import check_read
        from p2_commit import commit_binding
        read = self.audit.read
        for action,p,n in ROUTE:
            name = {2:'ex030-cdb4a125fc2048fabb6b97d1960f095b',14:'ex030-0ea420a8e8c1431ea115fb949e090f82'}
            slot = BASE/name.get(n,self.values.name)
            item = read(slot/(p+'.json'))
            target = dict(read(slot/'route.json')['target'],image=str(EXE),sha256=SHA)
            state = item['before']
            qt = state['qt']
            qt['mode'] = 'external-chain'
            view = read(slot/(p+'.reader.raw'))
            cli = read(slot/(p+'.cli.raw'))
            req = self.frames[n-2]['req']
            reply = read(ROOT/slot.name/'trace'/f"response-{item['frame']}.raw")
            reply['requestId'] = n
            snap = cli['result']['snapshot']
            snap['treeText'] = snap['treeText'].replace(snap['app']['name'],'keys')
            snap['app'].update(name='keys',bundleId='keys')
            reply['snapshot']['app'].update(name='keys',bundleId='keys',bundleIdentifier='keys')
            def check():
                if action=='select':
                    return initial(self.audit,target,state['hwnd'],slot/'A.PCB',qt,view,req,reply,cli,chain=True)
                if action=='commit':
                    return commit_binding(self.audit,state,target,slot/'A.PCB',view,req,reply,cli,chain=True)
                check_read(self.audit,p,state,target,slot/'A.PCB',view,req,reply,cli,n,values=True,chain=True)
            check()
            for obj,bad in [(target,dict(sha256='0'*64)),(req,dict(requestId=n+2)),(view,dict(hwnd=1))]:
                with patch.dict(obj,bad),self.assertRaises(ValueError):
                    check()

    def test_transitions(self):
        for action,p,n in ROUTE[1:-1]:
            item = self.audit.read(self.values/(p+'.json'))
            cli = self.audit.read(self.values/(p+'.action.raw'))
            reply = self.audit.read(ROOT/self.values.name/'trace'/f'response-{n-1}.raw')
            reply['requestId'] += 2
            args = (self.audit,action,self.frames[n-2]['snap'],self.frames[n-1]['req'],reply,cli,
                    cli['_meta']['runtimeId'],item['before'],item['post'],n+1)
            check_transition(*args,chain=True)
            with self.assertRaises(ValueError):
                check_transition(*args)

    def test_cause(self):
        from p2_chain import check_cause
        for action,_,_ in ROUTE[:-1]:
            item = dict(action=action,issued=12,post=dict(qt=dict(qpc=14)),marks=dict(post=15))
            old = dict(qpc=9,downs=0,keyCount=0,writes=[])
            new = dict(qpc=13,downs=1,keyCount=6,writes=[{},{}])
            check_cause(item,[old,new])
            for bad in ([old],[dict(new,qpc=11),new],[old,dict(new,qpc=15)]):
                with self.assertRaises(ValueError):
                    check_cause(item,bad)

    def test_live_record(self):
        from p2_chain import check_chain,check_guard
        slot = BASE/'ex030-32a87d7f00d44039b58271c1b7b4d578'
        folder = ROOT/slot.name/'trace'
        records = self.audit.marks((slot/'qt.jsonl').read_bytes())
        check_chain(self.audit,records,slot,folder)
        for event in ('select-down','select-up','key','write','pressed','destroyed'):
            index = next(i for i,r in enumerate(records) if r['event']==event)
            with self.assertRaises(ValueError):
                check_chain(self.audit,records[:index]+records[index+1:],slot,folder)
        target = self.audit.read(slot/'route.json')['target']
        for _,phase,_ in ROUTE:
            state = self.audit.read(slot/(phase+'.json'))['before']
            check_guard(self.audit,phase,state,target)
            for bad in (dict(selfTest=True),dict(preset=True),dict(changes=3),dict(pid=1)):
                with patch.dict(state['qt'],bad),self.assertRaises(ValueError):
                    check_guard(self.audit,phase,state,target)

    def test_dialog_identity(self):
        state = self.audit.read(self.values/'y.json')['post']
        snap = deepcopy(self.frames[11]['snap'])
        ids = check_continuity(None,self.frames[6]['snap'],dict(phase='x',other=state['qt']['other'],x='0',y='0'))
        check_continuity(ids,snap,state['qt'])
        snap['elements'][6]['runtimeId'][1] += 1
        with self.assertRaises(ValueError):
            check_continuity(ids,snap,state['qt'])
        with self.assertRaises(ValueError):
            stable(self.audit,state,dict(state,stamp=state['stamp']+1))


if __name__=='__main__':
    unittest.main()
