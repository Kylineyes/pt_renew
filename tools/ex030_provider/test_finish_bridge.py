"""收尾桥离线验证：只编译、握手及求值内存桩，不连接管道、不查窗、不调用输入。"""
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess as sp
import tempfile
import unittest
from unittest.mock import patch

from build import BASE as WAVE,ROOT
from continuation_build import EXE as OLD_EXE,SHA as OLD_SHA,continuation_reader
from finish_build import EXE,finish_reader
from p2_build import FINISH,MODES,content
from p2_port import arguments,grant
from pve_build import ROOT as PVE
from pve_witness import SHELL
from read_build import P2

BASE = WAVE/'pve/p2/finish-bridge'
BUTTONS = ('QApplication.finishControl.QPushButton',
           'QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton')
PHASES = ('control-image','business','finish','exit-image','exit','discard-exit')


def run(argv,**kwargs):
    if 'input' not in kwargs:
        kwargs['stdin'] = sp.DEVNULL
    p = sp.run(argv,timeout=40,capture_output=True,creationflags=sp.CREATE_NO_WINDOW,**kwargs)
    if p.returncode:
        raise AssertionError(f'离线命令退出 {p.returncode}：{p.stdout!r}；{p.stderr!r}')
    if p.stderr:
        raise AssertionError(f'离线命令错误流非空：{p.stderr!r}')
    return p.stdout


NODE_TEST = r'''
import assert from 'node:assert/strict'
const process = {env:{EX030_DISCARD:'finish',EX030_READ:'1',EX030_ROOT:'slot',EX030_TARGET_PID:'12'},
  argv:['node','cli','--p2-once'],stdin:[],stdout:{write: () => {}},cwd: () => 'slot'}
async function loadRuntimeClientClass() {} // 不加载客户端，也不连接管道
assert(finishRpc('computer.capabilities',undefined,1))
assert(finishRpc('computer.capabilities',{},1))
assert(!finishRpc('computer.capabilities',{windowId:31},1))
for (const {n,method,params,op,guard,args} of CASES) {
  process.stdin = [JSON.stringify(args)]
  assert.deepEqual(await p2Arguments(),args)
  for (const bad of [[...args,'--restore-window'],[...args,'--screenshot-format','png'],args.with(6,'--window-index')]) {
    process.stdin = [JSON.stringify(bad)]
    await assert.rejects(() => p2Arguments())
  }
  process.stdin = [JSON.stringify(args)]
  process.env.EX030_DISCARD = 'continuation'
  await assert.rejects(() => p2Arguments())
  assert(!finishFrame(op,guard,n))
  process.env.EX030_DISCARD = 'finish'
  assert(finishRpc(method,params,n))
  for (const bad of [{app:'pid:13'},{restoreWindow:false},{windowIndex:0},{windowId:'31'},
      {noScreenshot:op.noScreenshot ? false : true},{rootElementIndex:1},{screenshotMaxEdge:500}]) {
    assert(!finishRpc(method,{...params,...bad},n))
  }
  assert(!finishRpc(method,params,8))
  for (const bad of [{main:undefined},{main:'22'},{main:op.windowId},{hwnd:99},{phase:'错槽'}]) {
    assert(!finishFrame(op,{...guard,...bad},n))
  }
  if (n>2) assert(!finishFrame(op,{...guard,main:98},n))
  for (const bad of [{requestId:n+1},{noScreenshot:!op.noScreenshot},{restoreWindow:true},
      {windowIndex:0},{root:null},{screenshotScale:1}]) assert(!finishFrame({...op,...bad},guard,n))
  if (n===5) assert(!finishFrame({...op,windowId:31},{...guard,hwnd:31},n))
  if (op.element) {
    const e = op.element
    for (const bad of [{element:{...e,name:'同步探测 B'}},{element:{...e,isDisabled:true}},
        {element:{...e,runtimeId:[99]}},{click_count:2},{mouse_button:'right'},{windowBounds:{}}]) {
      assert(!finishFrame({...op,...bad},guard,n))
    }
  }
  assert(finishFrame(op,guard,n), '帧 '+n)
}
'''

PS_TEST = r'''
$ErrorActionPreference = 'Stop'
. (Join-Path $env:EX030_ROOT 'bin/runtime.ps1') -Serve

function Deny([scriptblock]$attempt) {
    try { $null = & $attempt } catch { return }
    throw '应拒绝离线反例'
}
function Start-Mock {
    $script:discardFrame=1
    $script:lastRead=$null
    $script:seen=0
    $script:focusMutation=$null
    $script:afterFocus=$null
    $script:replaceDropId=$false
    $null = Invoke-OrcaOperation ([pscustomobject]@{requestId=1;tool='handshake'})
}
function Element($index,$path,$class,$name,$disabled=$false) {
    [pscustomobject]@{index=$index;automationId=$path;className=$class;name=$name;isDisabled=$disabled;
        runtimeId=@(1,$index);actions=@('Invoke');nativeWindowHandle=0}
}
function Get-CalibrationProcess($app) { [pscustomobject]@{Id=12} }
function Assert-CalibrationProcess($target) {}
function Resolve-OrcaTargetWindow($target,$h,$index) { [IntPtr][long]$h }
function Get-FinishThread($target,$h) { 37 }
function Get-FinishUiaFocus {
    $c = Get-FinishWindowContract
    $name = $c.focus
    $value = if ($name -ceq '正常收尾') { @(1,4) } else { @(1,2) }
    if ($script:focusMutation -ceq 'drop') { $name='放弃更改'; $value=@(1,1) }
    if ($script:focusMutation -ceq 'wrong-id') { $name='放弃更改'; $value=@(1,99) }
    if ($script:focusMutation -ceq 'other') { $name='同步探测 B' }
    $now = [pscustomobject]@{Name=$name;ProcessId=12;AutomationId=$c.button;ClassName='QPushButton';
        IsEnabled=$true;IsOffscreen=$false;HasKeyboardFocus=$true;IsPassword=$false}
    $f = [pscustomobject]@{value=$value;Current=$now}; $f | Add-Member ScriptMethod GetRuntimeId {$this.value}; $f
}
function New-OrcaSnapshot($app,$request,$h,$index) {
    $script:seen++
    $c = Get-FinishWindowContract
    $root = Element 0 $c.root $c.class $c.title; $root.nativeWindowHandle=$h
    $box = [pscustomobject]@{width=3;height=2}
    $rows = if ($c.root -like '*finishControl') {
        $root
        Element 1 ($c.root+'.QLabel') 'QLabel' $c.title
        Element 2 ($c.root+'.QLabel') 'QLabel' "场景：P2 / 阶段：verified`nA.PCB 已修改，可撤销"
        Element 3 $c.button 'QPushButton' '同步探测 B' $true
        Element 4 $c.button 'QPushButton' '正常收尾'
    } else { $root; Element 1 $c.button 'QPushButton' '放弃更改'; Element 2 $c.button 'QPushButton' '取消' }
    $img = if ($request) {
        if ($request.format -cne 'png' -or $null -ne $request.maxScale -or $null -ne $request.maxEdge) { throw '原图参数变了' }
        $bmp = New-Object System.Drawing.Bitmap 3,2
        try { Encode-ContinuationPng $bmp $box } finally { $bmp.Dispose() }
    }
    if ($script:badRoot) { $root.className='不明类' }
    if ($script:badScale) { $img.scale=0.5 }
    [pscustomobject]@{app=[pscustomobject]@{pid=12};windowId=$h;windowTitle=$c.title;windowBounds=$box;
        snapshotId="代次-$script:seen";truncation=[pscustomobject]@{truncated=$false;maxDepthReached=$false};elements=@($rows);
        screenshotBase64=$img.base64;screenshotError=$null;screenshotFormat=$img.format;screenshotScale=$img.scale;
        screenshotWidth=$img.width;screenshotHeight=$img.height}
}
function Invoke-DiscardOnce($op,$s,$n) {
    $focus = Assert-DiscardRequest $op $s $n
    if ($s.snapshotId -cne "代次-$(if ($n -eq 4) {2} else {5})" -or
        $focus.name -cne $(if ($n -eq 4) {'正常收尾'} else {'取消'})) { throw '点击未使用独立新树' }
    $target = [pscustomobject]@{Id=12}
    $null = Get-FinishFocus $target (Get-FinishWindowContract)
    $after = New-OrcaSnapshot $op.app $null $op.windowId $null
    $script:focusMutation = $script:afterFocus
    if ($script:replaceDropId) { $after.elements[1].runtimeId=@(1,99) }
    Assert-FinishSnap $after $target ([IntPtr][long]$op.windowId) $false $focus $op.element
    [pscustomobject]@{ok=$true;snapshot=$after}
}
function Invoke-Step($n,$main=22,$h=0) {
    $image = $n -in @(2,5)
    if (!$h) { $h = if ($n -lt 5) {31} else {41} }
    $phase = $script:finishPhases[$n-2]
    $path = Join-Path $env:EX030_ROOT ('trace/'+$phase+'.sent')
    # 合成侧车回执，不创建点击许可。
    [IO.File]::WriteAllText($path,(ConvertTo-Json -Compress @{
        phase=$phase;frame=$n;provider=$PID;target='12';main=$main;hwnd=$h}))
    $op = @{requestId=$n; tool='get_app_state'; windowId=$h; app='pid:12'; restoreWindow=$false; noScreenshot=!$image}
    if ($n -in @(4,7)) {
        $op.tool='click'; $op.windowBounds=$null; $op.mouse_button='left'; $op.click_count=1
        $op.element=$script:lastRead.elements[$(if ($n -eq 4) {4} else {1})]
    }
    Invoke-OrcaOperation ([pscustomobject]$op)
}
Start-Mock
foreach ($n in 2..7) {
    if ($n -eq 7) { $script:afterFocus='drop' }
    $s = (Invoke-Step $n).snapshot
    if ([bool]$s.screenshotBase64 -ne ($n -in @(2,5))) { throw '截图混入无图代次' }
    if ($s.screenshotBase64) {
        $b=[Convert]::FromBase64String($s.screenshotBase64)
        if ([BitConverter]::ToString($b,0,8) -cne '89-50-4E-47-0D-0A-1A-0A' -or $b[19] -ne 3 -or $b[23] -ne 2) { throw '原图 PNG 或 IHDR 不符' }
    }
}
$script:afterFocus=$null
Deny { Invoke-OrcaOperation ([pscustomobject]@{requestId=8;tool='handshake'}) }
Start-Mock; foreach ($n in 2..6) { $null=Invoke-Step $n }; $null=Invoke-Step 7
Start-Mock; foreach ($n in 2..6) { $null=Invoke-Step $n }; $script:focusMutation='drop'; Deny { Invoke-Step 7 }
Start-Mock; foreach ($n in 2..6) { $null=Invoke-Step $n }; $script:afterFocus='wrong-id'; Deny { Invoke-Step 7 }
Start-Mock; foreach ($n in 2..6) { $null=Invoke-Step $n }
$script:afterFocus='wrong-id'; $script:replaceDropId=$true; Deny { Invoke-Step 7 }
Start-Mock; $script:afterFocus=$null; foreach ($n in 2..3) { $null=Invoke-Step $n }
$script:afterFocus='other'; Deny { Invoke-Step 4 }; $script:afterFocus=$null
Start-Mock; Deny { Invoke-Step 2 '22' }; Deny { Invoke-Step 2 }
Start-Mock; Deny { Invoke-Step 2 31 }
Start-Mock; $null=Invoke-Step 2; Deny { Invoke-Step 3 23 }
Start-Mock; foreach ($n in 2..4) { $null=Invoke-Step $n }; Deny { Invoke-Step 5 22 31 }
Start-Mock; $script:badRoot=$true; Deny { Invoke-Step 2 }; $script:badRoot=$false
Start-Mock; $script:badScale=$true; Deny { Invoke-Step 2 }; $script:badScale=$false
Start-Mock; foreach ($n in 2..3) { $null=Invoke-Step $n }
$script:lastRead.elements[3].isDisabled=$false
Deny { Invoke-Step 4 }; Deny { Invoke-Step 4 }
[Console]::WriteLine('finish-bridge-offline-ok')
'''


class FinishBridge(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.clock = sha256((P2/'read-clock.node').read_bytes()).hexdigest()
        cls.script,cls.changes = content(FINISH,cls.clock)
        BASE.mkdir(parents=True,exist_ok=True)

    def test_artifacts_and_shell_reader(self):
        self.assertEqual(MODES['finish'],PVE/'live-finish')
        self.assertEqual(EXE,ROOT/'build/ex030-p2-finish/discard.exe')
        with patch('finish_build.SHA','0'*64):
            with self.assertRaisesRegex(ValueError,'尚未核定'):
                finish_reader()
        # 只用既有已核探针映像生成并编译源码，不执行任何读取器。
        with patch('finish_build.EXE',OLD_EXE),patch('finish_build.SHA',OLD_SHA):
            source = finish_reader()
        self.assertIn(b'{"business","exit"}',source)
        self.assertIn(b'CheckRoot(tree,true,business);Visit(tree,0);',source)
        self.assertIn(b'parts.Length==4',source)
        self.assertEqual(continuation_reader(),(MODES['continuation']/'KeyReader.cs').read_bytes())
        sdk = Path(os.environ['SYSTEMROOT'])/'Microsoft.NET/Framework64/v4.0.30319'
        with tempfile.TemporaryDirectory(dir=BASE) as folder:
            dest = Path(folder)
            cs = dest/'KeyReader.cs'
            cs.write_bytes(source)
            run([sdk/'csc.exe','/nologo','/optimize+','/codepage:65001','/platform:x64',
                 *['/r:'+str(sdk/(name+'.dll')) for name in ('WPF/UIAutomationClient','WPF/UIAutomationTypes',
                   'WPF/WindowsBase','System.Web.Extensions')],'/out:'+str(dest/'keys-read.exe'),cs],cwd=dest)

    def test_old_build_inputs(self):
        for name,dest in MODES.items():
            if name=='finish':
                continue
            with self.subTest(mode=name):
                script,changes = content(dest,self.clock)
                self.assertEqual(script,(dest/'runtime.ps1').read_bytes())
                self.assertEqual(json.dumps(changes,sort_keys=True).encode(),(dest/'inputs.json').read_bytes())

    def test_cli_rpc_and_sidecar_offline(self):
        index,channel,rpc,policy = [next(s for p,s in self.changes.items() if p.endswith('/'+name+'.ts'))
            for name in ('index','desktop-script-serve-channel','runtime-rpc-request-admission','pipe-policy')]
        start = index.index('async function p2Arguments()')
        cli = index[start:index.index('if (require.main === module)',start)]
        self.assertIn('guard.frame !== readFrames || guard.provider !== this.child.pid',channel)
        self.assertIn('guard.sidecar !== process.pid || guard.target !== process.env.EX030_TARGET_PID',channel)
        self.assertIn("readSave(phase+'.sent', JSON.stringify(guard))",channel)
        self.assertIn('++readFrames > 7',channel)
        self.assertIn('readCalls = 8',rpc)
        rows = []
        for n,phase in enumerate(PHASES,2):
            h = 31 if n<5 else 41
            image,click = n in (2,5),n in (4,7)
            params = dict(app='pid:12',windowId=h)
            op = dict(params,requestId=n,tool='click' if click else 'get_app_state',
                      restoreWindow=False,noScreenshot=not image)
            guard = dict(phase=phase,frame=n,hwnd=h,main=22,target='12')
            if not image:
                params.update(noScreenshot=True)
            if click:
                e = dict(name='正常收尾' if n==4 else '放弃更改',automationId=BUTTONS[int(n==7)],
                         className='QPushButton',isDisabled=False,index=5,actions=['Invoke'],runtimeId=[1,2])
                params.update(elementIndex=5,mouseButton='left',clickCount=1)
                op.update(element=e,windowBounds=None,mouse_button='left',click_count=1)
                guard.update(element=e)
                self.assertEqual(grant(phase,'sample',dict(pid=12,birth=123),h,(5,22),37,1234,56),
                                 f'{phase}:sample:12:123:{h}:5:22:37:1234:56'.encode())
            args = json.loads(arguments(phase if click else None,12,h,(5,22) if click else None,image=image))
            rows.append(dict(n=n,method='computer.click' if click else 'computer.getAppState',params=params,op=op,guard=guard,args=args))
        with tempfile.TemporaryDirectory(dir=BASE) as folder:
            test = Path(folder)/'offline.mts'
            node = PVE/'bin/node.exe'
            for source in (index,channel,rpc,policy):
                test.write_text(source,encoding='utf-8')
                run([node,'--no-warnings','--experimental-transform-types','--check',test])
            test.write_text(cli+channel[channel.index('const finishPhases'):]+rpc[rpc.index('function finishRpc'):]+
                            '\nconst CASES='+json.dumps(rows)+'\n'+NODE_TEST,encoding='utf-8')
            self.assertEqual(run([node,'--no-warnings',test]),b'')

    def test_powershell_handshake_and_mock_sequence(self):
        env = {k:v for k,v in os.environ.items() if not k.startswith('EX030_')}
        arg = [SHELL,'-NoLogo','-NoProfile','-NonInteractive','-File']
        hello = b'{"tool":"handshake","requestId":1}\n'
        self.assertIn(b'PrintWindow(hwnd, hdc, 2)',self.script)
        self.assertNotIn(b'HighQualityBilinear',self.script)
        self.assertNotIn(b'CopyFromScreen',self.script)
        self.assertIn(b'now-start<System.Diagnostics.Stopwatch.Frequency/2',self.script)
        self.assertIn(b'$start -gt $script:readStart',self.script)
        self.assertIn(b"$key+'-pair.json'",self.script)
        with tempfile.TemporaryDirectory(dir=BASE) as folder:
            p = Path(folder)
            (p/'bin').mkdir(); (p/'trace').mkdir()
            provider = p/'bin/runtime.ps1'
            env.update(EX030_ROOT=folder,EX030_PROBE_ONLY='1')
            replies = []
            for script in (content(MODES['continuation'],self.clock)[0],self.script):
                provider.write_bytes(script)
                ready,raw = run(arg+[provider,'-Serve'],env=env,cwd=p,input=hello).splitlines()
                self.assertEqual(ready,b'{"ready":true}')
                replies.append(json.loads(raw))
                self.assertTrue(replies[-1]['ok'])
            self.assertEqual(*replies)
            del env['EX030_PROBE_ONLY']
            env['EX030_DISCARD']='finish'
            _,raw = run(arg+[provider,'-Serve'],env=env,cwd=p,input=hello).splitlines()
            expected = replies[-1]
            expected['capabilities']['supports']['actions']['click'] = True
            expected['capabilities']['supports']['observation']['screenshot'] = True
            self.assertEqual(json.loads(raw),expected)
            bad = hello.replace(b'"handshake"',b'"handshake","extra":true')
            _,denied,closed = run(arg+[provider,'-Serve'],env=env,cwd=p,input=bad+hello).splitlines()
            self.assertFalse(json.loads(denied)['ok'])
            self.assertFalse(json.loads(closed)['ok'])
            env['EX030_TARGET_PID']='12'
            test = p/'offline.ps1'
            test.write_text(PS_TEST,encoding='utf-8-sig')
            self.assertEqual(run(arg+[test],env=env,cwd=p).splitlines(),[b'{"ready":true}',b'finish-bridge-offline-ok'])


if __name__=='__main__':
    unittest.main()
