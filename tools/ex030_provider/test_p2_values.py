"""基于已封存的 0/0 窗口树做内存回放；绝不投递、发布许可或生成现场证据。"""
from copy import deepcopy
import json
import os
from pathlib import Path
import subprocess as sp
import tempfile
import unittest
from unittest.mock import patch

from p2_keys import check_read,check_key_state,check_end
from p2_live import caps,phases
from p2_plan import BASE,HERE,ROOT,VALUES,load_checks
from p2_port import arguments,following,grant
from p2_values import EXE,SHA,STATES,binding,check_continuity,check_transition,check_write_log
from read_build import NODE_REL
from verify import run


class Values(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.a = load_checks()[0]
        cls.slot = BASE/'ex030-ed945e7f5c3c4a5ea3c7d5221cbfbf96'
        cls.trace = ROOT/cls.slot.name/'trace'
        cls.ident = dict(cls.a.read(cls.slot/'route.json')['target'],image=str(EXE),sha256=SHA)

    def state(self,phase):
        focus,x,y,count,writes = STATES[phase]
        state = self.a.read(self.slot/'x.json')['before' if count==4 else 'post']
        q = state['qt']
        if count==6:
            q['keys'][4]['before'] = 'filled'
        changes = [dict(field='x',before='x',keyCount=4,value='20',ms=7500),
                   dict(field='y',before='y',keyCount=6,value='15',ms=8000)]
        q.update(mode='external-values',phase=phase,focus=focus,x=x,y=y,writes=changes[:writes],
                 ms=dict(x=7445,filled=7550,y=7900,values=8100)[phase])
        check_key_state(self.a,phase,state,self.ident,values=True)
        return state

    def sample(self,phase):
        state = self.state(phase)
        qt = state['qt']
        view = self.a.read(self.slot/'x.reader.raw')
        view['stage'] = phase
        reply = self.a.read(self.trace/'response-6.raw')
        snap = reply['snapshot']
        cli = self.a.read(self.slot/'x.cli.raw')
        for i,axis in ((5,'x'),(6,'y')):
            item = view['rows'][i]
            item['30045'] = snap['elements'][i]['value'] = qt[axis]
            item['30008'] = qt['focus']==axis
            if item['30008']:
                view['start'] = view['end'] = item['30000']
            snap['treeLines'][i] = snap['treeLines'][i].replace('Value: 0','Value: '+qt[axis])
        tree = cli['result']['snapshot']
        tree['id'] = snap['snapshotId'] = 'synthetic-'+phase
        tree['treeText'] = '\n'.join(tree['treeText'].splitlines()[:3]+snap['treeLines'])
        return state,view,reply,cli

    def test_read(self):
        for action,phase,n in phases('values')[2:]:
            state,view,reply,cli = self.sample(phase)
            req = self.a.read(self.trace/'request-6.raw')
            req['requestId'] = reply['requestId'] = n
            def check():
                check_read(self.a,phase,state,self.ident,self.slot/'A.PCB',view,req,reply,cli,n,values=True)
            check()
            params,_,_ = binding(action,reply['snapshot'],state['qt'])
            pid,hwnd = self.ident['pid'],state['hwnd']
            args = json.loads(arguments(action,pid,hwnd,params))
            if action=='tab':
                self.assertNotIn('--element-index',args)
            else:
                self.assertEqual(args[-4:],['--element-index',str(params[0]),'--value',params[1]])
                self.assertIn(f':{params[0]}:{params[1]}:',grant(action,'new',self.ident,hwnd,params,1,2,3).decode())
            for k,v in [('stage','values'),('start','1:2'),('birth',1)]:
                with patch.dict(view,{k:v}),self.assertRaises(ValueError):
                    check()
            with patch.dict(view['rows'][5],{'30045':'999'}),self.assertRaises(ValueError):
                check()

    def test_continuity(self):
        prior = None
        for phase in ('x','filled','y'):
            state,_,reply,_ = self.sample(phase)
            snap = reply['snapshot']
            new = check_continuity(prior,snap,state['qt'])
            if prior:
                with patch.dict(snap['elements'][6],runtimeId=[99,42]),self.assertRaises(ValueError):
                    check_continuity(prior,snap,state['qt'])
            prior = new

    def test_reader(self):
        for stage in ('main','menu','x','filled','y','values','initial'):
            run_reader = sp.run([VALUES/'keys-read.exe',stage,'batch'],input=b'',capture_output=True,
                                creationflags=sp.CREATE_NO_WINDOW,timeout=5)
            expected = 2 if stage in ('values','initial') else 24
            self.assertEqual(run_reader.returncode,expected)
            self.assertEqual(run_reader.stderr,b'')
            self.assertEqual(b'query=false' in run_reader.stdout,expected==24)

    def test_transition(self):
        for action,phase,n in phases('values')[2:]:
            before,_,read,_ = self.sample(phase)
            post,_,res,cli = self.sample(following('values',action))
            snap = read['snapshot']
            _,extra,_ = binding(action,snap,before['qt'])
            key = action=='tab'
            hwnd = before['hwnd']
            req = dict(tool='press_key' if key else 'set_value',app='pid:'+str(self.ident['pid']),windowId=hwnd,
                       windowBounds=None,requestId=n+1,noScreenshot=True,restoreWindow=False,**extra)
            meta = self.a.read(self.trace/'response-7.raw')['action'] if key else dict(
                path='accessibility',actionName='setValue',fallbackReason=None,delivery='foreground')
            res.update(action=meta,requestId=n+1)
            cli['result']['action'] = dict(meta,targetWindowId=hwnd,targetWindowIndex=None)
            if not key:
                cli['result']['action']['verification'] = dict(state='verified',property='value')
            def check():
                check_transition(self.a,action,snap,req,res,cli,cli['_meta']['runtimeId'],before,post,n+1)
            check()
            for changes in [dict(snapshotId=snap['snapshotId']),dict(windowId=1),dict(windowTitle='主窗')]:
                with patch.dict(res['snapshot'],changes),self.assertRaises(ValueError):
                    check()
            with patch.dict(res['snapshot']['elements'][6],runtimeId=[1,2]),self.assertRaises(ValueError):
                check()
            if not key:
                for changes in [dict(value='16'),dict(element=dict(req['element'],index=8)),dict(restoreWindow=True)]:
                    with patch.dict(req,changes),self.assertRaises(ValueError):
                        check()
                with patch.dict(cli['result']['action'],verification=None),self.assertRaises(ValueError):
                    check()
                with patch.dict(post,stamp=0),self.assertRaises(ValueError):
                    check()

    def test_log(self):
        rows = self.a.marks((BASE/'values-probe/normal/qt.jsonl').read_bytes())
        check_write_log(rows)
        with self.assertRaises(ValueError):
            check_end(rows,values=True)
        for i in (0,1):
            bad = deepcopy(rows)
            bad[-1]['writes'][i]['value'] = '0'
            with self.assertRaises(ValueError):
                check_write_log(bad)
            bad = deepcopy(rows)
            del bad[next(k for k,r in enumerate(bad) if len(r['writes'])==i+1)]
            with self.assertRaises(ValueError):
                check_write_log(bad)

    def test_provider(self):
        check = r'''$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'runtime.ps1') -Serve
foreach ($i in @(2,4)) {
    $s = (Get-Content (Join-Path $PSScriptRoot "$i.json") -Encoding UTF8 -Raw | ConvertFrom-Json)
    $env:EX030_TARGET_PID = $s.app.pid
    $op = [pscustomobject]@{tool='set_value';app=('pid:'+$s.app.pid);requestId=(3+2*$i);windowId=$s.windowId;
        value=@('20','15')[($i/2-1)];element=$s.elements[($i/2+4)];noScreenshot=$true;restoreWindow=$false;windowBounds=$null}
    $script:keyStep = $i
    if ((Assert-FieldRequest $op $s) -ne $i -or $script:keyStep -ne -1) { throw '未消费' }
    foreach ($k in @('duplicate','element','requestId','windowId','restoreWindow','app','value','extra')) {
        $bad = $op | ConvertTo-Json -Depth 9 | ConvertFrom-Json
        $script:keyStep = $i
        if ($k -eq 'duplicate') { $script:keyStep = -1 }
        elseif ($k -eq 'element') { $bad.element.runtimeId[1]++ }
        elseif ($k -eq 'extra') { $bad | Add-Member key tab }
        else { $bad.$k = $null }
        $denied = $false
        try { $null = Assert-FieldRequest $bad $s } catch { $denied = $true }
        if (!$denied -or $script:keyStep -ne -1) { throw '错误字段未拒绝' }
    }
}
Write-OrcaJson ([pscustomobject]@{ok=$true;requestId=1;capabilities=Get-CalibrationHandshake})
'''
        with tempfile.TemporaryDirectory(dir=BASE) as tmp,patch.dict(os.environ,EX030_KEYS='values'):
            os.environ.pop('EX030_PROBE_ONLY',None)
            p = Path(tmp)
            (p/'runtime.ps1').write_bytes((VALUES/'runtime.ps1').read_bytes())
            (p/'check.ps1').write_bytes(check.encode('utf-8-sig'))
            for i,phase in ((2,'x'),(4,'y')):
                (p/f'{i}.json').write_bytes(json.dumps(self.sample(phase)[2]['snapshot']).encode())
            native, = run(p,p/'check.ps1')
            cli = dict(ok=True,_meta=dict(runtimeId='test'),result=deepcopy(native['capabilities']))
            cli['result']['supports']['observation']['treeDiff'] = True
            caps(self.a,'values',cli,native,'test')
            with self.assertRaises(ValueError):
                caps(self.a,'keys',cli,native,'test')

    def test_frames(self):
        script = """
const assert = require('node:assert/strict')
const ts = require('node:module').stripTypeScriptTypes(require('node:fs').readFileSync(process.argv[1],'utf8'))
const frame = new Function(ts+';return keyFrame')()
const read = {tool:'get_app_state',app:'pid:123',windowId:456,noScreenshot:true,restoreWindow:false}
for(const [i,key] of ['m','t','X','tab','Y'].entries()) {
  const n = 3+i*2
  const field = key==='X'||key==='Y'
  const element = {index:i+2,automationId:'QApplication.moveTrackDialog.moveDelta'+key,
                   className:'QLineEdit',value:'0',isDisabled:false,runtimeId:[42,12]}
  const data = field?{element,value:key==='X'?'20':'15'}:{key}
  const guard = {target:'123',hwnd:456,...data}
  const op = {...read,requestId:n,tool:field?'set_value':'press_key',windowBounds:null,...data}
  assert(frame({...read,requestId:n-1},guard,n-1))
  assert(frame(op,guard,n))
  for(const bad of [{key:'enter'},{value:'99'},{requestId:n+2},{restoreWindow:true},{tool:'click'},
                     {windowId:0},{element:{...element,runtimeId:[42,13]}},{modifiers:'ctrl'}]) {
    assert(!frame({...op,...bad},guard,n))
  }
}
"""
        sp.run([VALUES/NODE_REL,'-e',script,HERE/'values-frame.ts'],stdin=sp.DEVNULL,timeout=10,check=True,
               env=dict(SystemRoot=os.environ['SystemRoot'],EX030_KEYS='values'),creationflags=sp.CREATE_NO_WINDOW)


if __name__=='__main__':
    unittest.main()
