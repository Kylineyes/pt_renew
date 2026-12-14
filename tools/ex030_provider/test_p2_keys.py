"""键盘校准离线反例。无可见窗口或实际投递；自检证据不能充当 Windows 事件。"""
from copy import deepcopy
import os
from pathlib import Path
import subprocess as sp
import tempfile
import unittest
from unittest.mock import patch

from p2_keys import confirm_key_caps,check_end,events,windows,check_key_state,check_read,check_key_receipt,EXE,SHA
from p2_plan import KEYS,BASE,PRIOR,load_checks,HERE
from read_build import NODE_REL
from verify import run


class Keys(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audit = load_checks()[0]
        cls.p1 = PRIOR/'ex030-536700d3e1a744b984a8c98d9686adfa'

    def test_shape(self):
        with tempfile.TemporaryDirectory(dir=BASE) as tmp,patch.dict(os.environ,EX030_KEYS='m-t-tab'):
            os.environ.pop('EX030_PROBE_ONLY',None)
            source = r'''$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'runtime.ps1') -Serve
$env:EX030_TARGET_PID = '123'
$s = [pscustomobject]@{app=@{pid=123};windowId=45;truncation=@{truncated=$false}}
foreach ($i in 0..2) {
    $op = [pscustomobject]@{tool='press_key';app='pid:123';requestId=(3+2*$i);windowId=45;key=@('m','t','tab')[$i];noScreenshot=$true;restoreWindow=$false;windowBounds=$null}
    $script:keyStep=$i
    if ((Assert-KeyRequest $op $s) -ne $i) { throw '正确的键被拒绝' }
    foreach ($what in @('duplicate','key','windowId','restoreWindow','app','requestId','noScreenshot','tool')) {
        $script:keyStep=$i
        $bad=$op.PSObject.Copy()
        if ($what -eq 'duplicate') { $script:keyStep=-1 } else { $bad.$what=$null }
        $denied=$false
        try { $null=Assert-KeyRequest $bad $s } catch { $denied=$true }
        if (!$denied -or $script:keyStep -ne -1) { throw '未拒绝非法键请求' }
    }
}
Write-OrcaJson ([pscustomobject]@{ok=$true;requestId=1;capabilities=Get-CalibrationHandshake})
'''
            folder = Path(tmp)
            (folder/'runtime.ps1').write_bytes((KEYS/'runtime.ps1').read_bytes())
            (folder/'verify.ps1').write_bytes(source.encode('utf-8-sig'))
            native, = run(folder,folder/'verify.ps1')
            cli = dict(ok=True,_meta=dict(runtimeId='synthetic'),result=deepcopy(native['capabilities']))
            cli['result']['supports']['observation']['treeDiff'] = True
            confirm_key_caps(self.audit,cli,native,'synthetic')
            cli['result']['supports']['actions']['click'] = True
            with self.assertRaises(ValueError):
                confirm_key_caps(self.audit,cli,native,'synthetic')

    def test_owned_chrome(self):
        with tempfile.TemporaryDirectory(dir=BASE) as tmp:
            root = Path(tmp)
            (root/'runtime.ps1').write_bytes((KEYS/'runtime.ps1').read_bytes())
            checks = (HERE/'test-chrome.ps1').read_text('utf-8')
            branch = r'''
$type = [Windows.Automation.ControlType]
$fields = @{30002=123;30000=[int[]]@(42,88);30003=$type::Window;30004='窗口';30011='QApplication.mainWindow';30010=$false;30019=$false;30020=88}
$main = [Ex030Node]::FromFields($fields,123)
$fields[30020]=99; $fields[30010]=$true; $fields[30011]='QApplication.moveTrackDialog'
$fields[30012]='QDialog'; $fields[30005]='移动所选自由走线'
$dialog = [Ex030Node]::FromFields($fields,123)
$bar = @{30002=123;30000=[int[]]@(1,88);30003=$type::TitleBar;30004='标题栏';30011='TitleBar';30010=$true}
$main.Children.Add([Ex030Node]::FromFields($bar,123))
$dialog.Children.Add([Ex030Node]::FromFields($bar,123))
$main.Children.Add($dialog)
foreach ($id in @(0,101,99)) {
    $main.OwnedMove=$id
    $ok=$true
    try { $main.CheckChrome() } catch { $ok=$false }
    if ($ok -ne ($id -eq 99)) { throw '移动框标题栏归属检查失效' }
}
$main.Children.Add($dialog)
$ok=$true
try { $main.CheckChrome() } catch { $ok=$false }
if ($ok) { throw '不能接受重叠移动框' }
Write-OrcaJson ([pscustomobject]@{checked=$true})
'''
            script = root/'chrome.ps1'
            script.write_bytes(("$ErrorActionPreference='Stop'\n. (Join-Path $PSScriptRoot 'runtime.ps1') -Serve\n"+
                                checks+branch).encode('utf-8-sig'))
            self.assertEqual(run(root,script),[dict(checked=True)])

    def test_frames(self):
        check = """
const assert = require('node:assert/strict')
const ts = require('node:module').stripTypeScriptTypes(require('node:fs').readFileSync(process.argv[1],'utf8'))
const frame = new Function(ts+';return keyFrame')()
const guard = {target:'123', hwnd:456}
const read = {tool:'get_app_state',app:'pid:123',windowId:456,noScreenshot:true,restoreWindow:false}
for(const [i,key] of ['m','t','tab'].entries()) {
  const n = 3+i*2
  const op = {...read,tool:'press_key',requestId:n,windowBounds:null,key}
  const binding = {...guard,key}
  assert(frame({...read,requestId:n-1},guard,n-1))
  assert(frame(op,binding,n))
  for(const bad of [{key:'enter'},{key:'M'},{app:'pid:1'},{windowId:7},{restoreWindow:true},{noScreenshot:false},
      {element:0},{modifiers:'ctrl'},{requestId:n+2},{tool:'hotkey'}]) assert(!frame({...op,...bad},binding,n))
  assert(!frame(op,guard,n))
}
"""
        sp.run([KEYS/NODE_REL,'-e',check,HERE/'keys-frame.ts'],stdin=sp.DEVNULL,timeout=10,check=True,
               env=dict(SystemRoot=os.environ['SystemRoot'],EX030_KEYS='m-t-tab'),creationflags=sp.CREATE_NO_WINDOW)

    def test_events(self):
        rows = self.audit.marks((BASE/'keys-probe/verified/qt.jsonl').read_bytes())
        with self.assertRaises(ValueError):
            check_end(rows)
        keys = deepcopy(rows[-1]['keys'])
        for i,row in enumerate(keys):
            row.update(source='qt-window-system',nativeVirtualKey=(77,84,9)[i//2])
        events(keys)
        for i in range(6):
            for changes in [dict(autoRepeat=True),dict(spontaneous=False),dict(route='outside'),dict(modifiers=1),
                            dict(nativeVirtualKey=0),dict(key='Enter')]:
                bad = deepcopy(keys)
                bad[i].update(changes)
                with self.assertRaises(ValueError):
                    events(bad)

    def test_original_t_receipt(self):
        from p2_plan import ROOT
        a = self.audit
        slot = BASE/'ex030-ed945e7f5c3c4a5ea3c7d5221cbfbf96'
        trace = ROOT/slot.name/'trace'
        item = a.read(slot/'menu.json')
        before = a.read(trace/'response-4.raw')['snapshot']
        req = a.read(trace/'request-5.raw')
        res = a.read(trace/'response-5.raw')
        cli = a.read(slot/'menu.action.raw')
        runtime = a.read(slot/'route.json')['ready']['runtimeId']
        def check(response,post):
            check_key_receipt(a,'t',before,req,response,cli,runtime,item['before'],post,5)
        check(res,item['post'])
        bad = deepcopy(res)
        bad['snapshot']['elements'][1]['nativeWindowHandle'] += 1
        with self.assertRaises(ValueError):
            check(bad,item['post'])
        with self.assertRaises(ValueError):
            check(res,item['before'])
        with self.assertRaises(ValueError):
            check(a.read(ROOT/'ex030-30306f05f50047a79449cb17db5a3261/trace/response-5.raw'),item['post'])

    def test_read(self):
        a = self.audit
        rows = a.marks((BASE/'keys-probe/verified/qt.jsonl').read_bytes())
        for i,phase in enumerate(('main','menu','x')):
            stage = a.read(self.p1/(phase+'.json'))
            state = stage['before']
            ident = dict(state['target'],image=str(EXE),sha256=SHA)
            qt = state['qt']
            qt.update(ms=state['ms'],front=state['qtFront'],mode='external-keys',command='move.track' if i==2 else '',
                      ready=True,valid=True,preset=True,error='',redo=False,rejected=False,keyCount=2*i,
                      keys=deepcopy(rows[-1]['keys'][:2*i]))
            for index,row in enumerate(qt['keys']):
                row.update(source='qt-window-system',nativeVirtualKey=(77,84)[index//2])
            if phase=='menu':
                state['windows'][1]['title']='keys'
            check_key_state(a,phase,state,ident)
            self.assertEqual(windows(qt,phase,ident['pid'])[0],state['hwnd'])
            view,req,reply,cli = [a.read(self.p1/(phase+'.'+k+'.raw')) for k in ('reader','provider-request','provider','cli')]
            req['requestId'] = reply['requestId'] = 2+2*i
            cli['result']['snapshot']['app']['bundleId'] = reply['snapshot']['app']['bundleId'] = 'keys'
            check_read(a,phase,state,ident,self.p1/'A.PCB',view,req,reply,cli,2+2*i)
            qt['front'] = 'outside'
            with self.assertRaises(ValueError):
                check_key_state(a,phase,state,ident)
            req['restoreWindow'] = True
            with self.assertRaises(ValueError):
                check_read(a,phase,state,ident,self.p1/'A.PCB',view,req,reply,cli,2+2*i)


if __name__=='__main__':
    unittest.main()
