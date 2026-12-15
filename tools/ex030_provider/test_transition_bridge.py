"""转场桥离线合成验证；不启动桥、探针、读取器或实读，不访问桌面和管道。"""
import json
import os
from pathlib import Path
import re
import subprocess as sp
import tempfile
from types import ModuleType
import unittest
from unittest.mock import patch

from build import BASE as WAVE,ROOT
import continuation_build
import finish_build
from guest_runtime import digest
from p2_build import cli
from p2_port import arguments
from pve_build import ROOT as PVE
from pve_witness import SHELL
from read_build import P2
import transition_build as transition

BASE = WAVE/'pve/p2/transition/bridge'
PHASES = ('before-image','authorize','after-image','business','discard-original','control-image',
          'control','finish','exit-image','exit','discard-exit')
IMAGES = (2,4,7,10)
CLICKS = (6,9,12)
CONTROL = 'QApplication.finishControl'
PROMPT = 'QApplication.discardChangesDialog'


def run(argv,**kwargs):
    proc = sp.run(argv,stdin=sp.DEVNULL,capture_output=True,timeout=40,creationflags=sp.CREATE_NO_WINDOW,**kwargs)
    if proc.returncode or proc.stderr:
        raise AssertionError(f'离线命令失败 {proc.returncode}：{proc.stdout.decode("utf-8","replace")}'
                             f'\n{proc.stderr.decode("utf-8","replace")}')
    return proc.stdout


def compile_cs(dest,source,name,*,reader=False):
    sdk = Path(os.environ['SYSTEMROOT'])/'Microsoft.NET/Framework64/v4.0.30319'
    libs = ('WPF/UIAutomationClient','WPF/UIAutomationTypes','WPF/WindowsBase','System.Web.Extensions') if reader else ()
    cs = dest/(name+'.cs')
    out = dest/(name+('.exe' if reader else '.dll'))
    cs.write_bytes(source)
    run([sdk/'csc.exe','/nologo','/optimize+','/codepage:65001','/platform:x64',
         *([] if reader else ['/target:library']),*['/r:'+str(sdk/(lib+'.dll')) for lib in libs],
         '/out:'+str(out),cs],cwd=dest)
    return out


def rows(late=False):
    for n,phase in enumerate(PHASES,2):
        hwnd = 31 if n<7 else 41 if n<10 else 51
        click,image = n in CLICKS,n in IMAGES
        params = dict(app='pid:12',windowId=hwnd)
        op = dict(params,requestId=n,tool='click' if click else 'get_app_state',restoreWindow=False,noScreenshot=not image)
        guard = dict(main=22,control=0 if late and n<7 else 41,hwnd=hwnd,target='12',provider=321,sidecar=123,phase=phase,frame=n)
        if not image:
            params['noScreenshot'] = True
        if click:
            e = dict(name='正常收尾' if n==9 else '放弃更改',automationId=(CONTROL if n==9 else PROMPT+'.qt_msgbox_buttonbox')+'.QPushButton',
                     className='QPushButton',isDisabled=False,index=5,actions=['Invoke'],runtimeId=[1,5])
            op.update(element=e,windowBounds=None,mouse_button='left',click_count=1)
            guard['element'] = e
            params.update(elementIndex=5,mouseButton='left',clickCount=1)
        args = json.loads(arguments(phase if click else None,12,hwnd,(5,22) if click else None,image=image))
        yield dict(n=n,method='computer.click' if click else 'computer.getAppState',params=params,op=op,guard=guard,args=args)


NODE_TEST = r'''
import assert from 'node:assert/strict'
const process = {env:{EX030_DISCARD:'transition',EX030_READ:'1',EX030_ROOT:'slot',EX030_TARGET_PID:'12'},
  argv:['node','cli','--p2-once'],stdin:[],stdout:{write: () => {}},cwd: () => 'slot'}
async function loadRuntimeClientClass() {} // 内存桩，禁止建管道
assert(transitionRpc('computer.capabilities',undefined,1))
assert(transitionRpc('computer.capabilities',{},1))
assert(!transitionRpc('computer.capabilities',{windowId:31},1))
assert(!transitionRpc('computer.getAppState',{},13))
for (const {n,method,params,op,guard,args} of CASES) {
  process.stdin = [JSON.stringify(args)]
  assert.deepEqual(await p2Arguments(),args)
  for (const bad of [[...args,'--restore-window'],[...args,'--screenshot-format','png'],args.with(6,'--window-index'),
    args.with(7,'9007199254740993'),args.with(1,'press-key')]) {
    process.stdin = [JSON.stringify(bad)]
    await assert.rejects(() => p2Arguments())
  }
  process.stdin = [JSON.stringify(args)]
  process.env.EX030_DISCARD = 'finish'
  await assert.rejects(() => p2Arguments())
  assert(!transitionFrame(op,guard,n))
  process.env.EX030_DISCARD = 'transition'
  assert(transitionRpc(method,params,n))
  for (const bad of [{app:'pid:13'},{restoreWindow:false},{windowIndex:0},{windowId:'31'},
      {noScreenshot:!op.noScreenshot},{rootElementIndex:1},{screenshotMaxEdge:500}]) {
    assert(!transitionRpc(method,{...params,...bad},n))
  }
  for (const bad of [{main:undefined},{main:'22'},{main:op.windowId},{hwnd:99},{phase:'错槽'},
      {control:'41'},{control:guard.control===0?41:0},{control:22},{control:undefined},{frame:n+1},{sidecar:'123'},{provider:0}]) {
    assert(!transitionFrame(op,{...guard,...bad},n))
  }
  if (n>2) assert(!transitionFrame(op,{...guard,control:98},n))
  for (const bad of [{requestId:n+1},{noScreenshot:!op.noScreenshot},{restoreWindow:true},
      {windowIndex:0},{root:null},{screenshotScale:1}]) assert(!transitionFrame({...op,...bad},guard,n))
  if (n===10) for (const hwnd of [22,31,41]) assert(!transitionFrame({...op,windowId:hwnd},{...guard,hwnd},n))
  if (op.element) for (const bad of [{element:{...op.element,name:'取消'}},{element:{...op.element,runtimeId:[99]}},
    {mouse_button:'right'},{click_count:2},{windowBounds:{}}]) assert(!transitionFrame({...op,...bad},guard,n))
  assert(transitionFrame(op,guard,n), '帧 '+n)
}
'''

# 提供方的 C# 守卫在此替换所有外部函数，包括高精度时钟；绝无原生调用。
NATIVE_MOCK = r'''
    public static int MockStage=0, MockFront=31, MockExtra=0, MockCapture=0, MockOwner=22;
    public static bool MockFirstAlive=true, MockCtrlVisible=true;
    public static long MockNow=1;
    static bool GetGUIThreadInfo(uint id,ref Gui gui) {
        gui.active=gui.focus=(IntPtr)MockFront; gui.capture=(IntPtr)MockCapture; return id==37;
    }
    static IntPtr GetForegroundWindow() { return (IntPtr)MockFront; }
    static IntPtr GetWindow(IntPtr hwnd,uint cmd) { return hwnd.ToInt64()==31 || hwnd.ToInt64()==51 ? (IntPtr)MockOwner : IntPtr.Zero; }
    static bool IsWindowEnabled(IntPtr hwnd) { return MockStage==1 || hwnd.ToInt64()==31 || hwnd.ToInt64()==51; }
    static bool IsWindowVisible(IntPtr hwnd) { return IsWindow(hwnd) && (hwnd.ToInt64()!=41 || MockCtrlVisible); }
    static uint GetDpiForWindow(IntPtr hwnd) { return 96; }
    static uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid) { pid=12; return IsWindow(hwnd) ? 37u : 0u; }
    static bool GetLastInputInfo(ref Input input) { input.tick=56; return true; }
    static short GetAsyncKeyState(int key) { return 0; }
    static IntPtr GetAncestor(IntPtr hwnd,uint flags) { return hwnd; }
    static bool IsWindow(IntPtr hwnd) { return hwnd.ToInt64()==22 || hwnd.ToInt64()==41 ||
        (hwnd.ToInt64()==31 && MockFirstAlive) || (hwnd.ToInt64()==51 && MockStage==2); }
    static bool EnumThreadWindows(uint thread,TransitionWindowCallback cb,IntPtr data) {
        return MockExtra==0 && cb((IntPtr)22,data) && cb((IntPtr)41,data) && cb((IntPtr)MockFront,data);
    }
'''

PS_TEST = r'''
$ErrorActionPreference = 'Stop'
$env:EX030_ROOT = $PSScriptRoot
$env:EX030_TARGET_PID = '12'
$env:EX030_DISCARD = 'transition'
Add-Type -Path (Join-Path $PSScriptRoot 'mock-guard.dll')
. (Join-Path $PSScriptRoot 'bin/mock-runtime.ps1')

function Deny([scriptblock]$attempt) {
    try { $null = & $attempt } catch { return }
    throw '应拒绝纯模拟反例'
}
function Test-OrcaSameRuntimeId($a,$b) { ($a -join ':') -ceq ($b -join ':') }
function Get-CalibrationProcess($app) { [pscustomobject]@{Id=12} }
function Resolve-OrcaTargetWindow($target,$h,$idx) { [IntPtr][long]$h }
function Assert-CalibrationProcess($target) {}
function Get-OrcaScreenshotRequest($op) { [pscustomobject]@{format='png'} }
function Get-CalibrationHandshake { 'memory-only' }

class MockFocus {
    [object]$Current
    [int[]]$rid
    [int[]] GetRuntimeId() { return $this.rid }
}
function Get-FinishUiaFocus {
    $c = Get-FinishWindowContract
    $f = [MockFocus]::new()
    $f.Current = [pscustomobject]@{ProcessId=12;Name=$c.focus;AutomationId=$c.button;ClassName='QPushButton';
        IsEnabled=$true;IsOffscreen=$false;HasKeyboardFocus=$true;IsPassword=$false}
    $f.rid = @(1,6)
    if ($script:badFocus) { $f.Current.Name = '别的按钮' }
    $f
}
function Element($index,$path,$class,$name,$disabled=$false,$hwnd=0) {
    if ($class -ceq 'QPushButton' -and $name -ceq '正常收尾') { $rid=@(1,6) } else { $rid=@(1,$index) }
    [pscustomobject]@{index=$index;automationId=$path;className=$class;name=$name;isDisabled=$disabled;
        runtimeId=$rid;actions=@('Invoke');nativeWindowHandle=$hwnd}
}
function New-OrcaSnapshot($app,$request,$h,$idx) {
    $script:seen++
    $c = Get-FinishWindowContract
    $root = Element 0 $c.root $c.class $c.title $false $h
    if ($script:badRoot) { $root.runtimeId=@(1,44) }
    $drop = Element 5 $c.button 'QPushButton' $(if ($script:transitionStage -ceq 'control') {'正常收尾'} else {'放弃更改'})
    $extra = if ($script:transitionStage -ceq 'control') {
        (Element 1 ($c.root+'.QLabel') 'QLabel' '诊断宿主，非发行EXE')
        (Element 2 ($c.root+'.QLabel') 'QLabel' $(if ($script:badText) {'状态错误'} else {"场景：P2 / 阶段：verified`nA.PCB 已修改，可撤销"}))
        (Element 3 $c.button 'QPushButton' '同步探测 B' $true)
    } else {
        Element 6 $c.button 'QPushButton' '取消'
    }
    $s = [pscustomobject]@{snapshotId="fake-$script:seen"; app=[pscustomobject]@{pid=12};windowId=$h;
        windowTitle=$c.title;elements=(@($root)+@($extra)+@($drop));
        truncation=[pscustomobject]@{truncated=$false;maxDepthReached=$false};
        windowBounds=[pscustomobject]@{width=3;height=2};screenshotError=$null;screenshotBase64=$null;
        screenshotFormat=$null;screenshotScale=$null;screenshotWidth=$null;screenshotHeight=$null}
    if ($request) {
        if ($request.format -cne 'png') { throw '不是 PNG 请求' }
        $s.screenshotBase64='cG5n'; $s.screenshotFormat='png'; $s.screenshotScale=1
        $s.screenshotWidth=3; $s.screenshotHeight=2
    }
    if ($script:badImage) { $s.screenshotScale=0.5 }
    $s
}
function Invoke-DiscardOnce($op,$s,$n) {
    # 不创建或消费 .once，不调用 Invoke，只验证本代请求并合成回执。
    $expect = switch ($n) {6 {'fake-4'} 9 {'fake-7'} 12 {'fake-10'}}
    if ($s.snapshotId -cne $expect) { throw '复用了授权帧或其他代次' }
    $focusRecord = Assert-DiscardRequest $op $s $n
    $after = New-OrcaSnapshot $op.app $null $op.windowId $null
    Assert-FinishSnap $after ([pscustomobject]@{Id=12}) ([IntPtr][long]$op.windowId) $false $focusRecord $op.element
    [pscustomobject]@{ok=$true;snapshot=$after}
}
function Start-Mock {
    $script:discardFrame=1; $script:lastRead=$null; $script:transitionThread=0; $script:transitionSnapshots=@{};
    $script:transitionRoots=@{}; $script:badRoot=$false; $script:transitionLive=$true; $script:seen=0;
    $script:badFocus=$false; $script:badImage=$false; $script:badText=$false
    [Ex030KeyGuard]::MockOwner=22; [Ex030KeyGuard]::MockCtrlVisible=$true; [Ex030KeyGuard]::MockCapture=0;
    [Ex030KeyGuard]::MockExtra=0; [Ex030KeyGuard]::MockFirstAlive=$true;
    $reply = Invoke-OrcaOperation ([pscustomobject]@{requestId=1;tool='handshake'})
    if ($reply.capabilities -cne 'memory-only') { throw '握手未使用内存桩' }
}
function Frame($n,$mutation='') {
    $source = $script:cases[$n-2]
    $r = ConvertFrom-Json (ConvertTo-Json $source -Depth 12 -Compress)
    $row = $r.op
    $g = $r.guard
    $g.provider = $PID
    if ($n -in @(6,9,12)) {
        $row.element = Element 5 $r.op.element.automationId 'QPushButton' $r.op.element.name
        $g.element = $row.element.PSObject.Copy()
    }
    if ($mutation -ceq 'control') { $g.control = 87 }
    if ($mutation -ceq 'control-type') { $g.control = '41' }
    if ($mutation -ceq 'missing-control') { $g.PSObject.Properties.Remove('control') }
    if ($mutation -ceq 'main') { $g.main = 87 }
    if ($mutation -ceq 'sidecar') { $g.sidecar++ }
    if ($mutation -ceq 'element') { $g.element.runtimeId=@(1,99) }
    if ($mutation -ceq 'exit-reused') { $g.hwnd=31; $row.windowId=31 }
    if ($mutation -ceq 'image-intent') { $row.noScreenshot = !$row.noScreenshot }
    if ($mutation -ceq 'restore') { $row.restoreWindow=$true }
    if ($mutation -ceq 'repeat') { $row.requestId-- }
    [Ex030KeyGuard]::MockStage = if ($n -lt 7) { 0 } elseif ($n -lt 10) { 1 } else { 2 }
    [Ex030KeyGuard]::MockFirstAlive = ($n -lt 7 -or $mutation -ceq 'not-destroyed')
    [Ex030KeyGuard]::MockFront = if ($mutation -ceq 'no-front') { 22 } else { $row.windowId }
    if ($mutation -ceq 'no-control') { [Ex030KeyGuard]::MockCtrlVisible=$false }
    if ($mutation -ceq 'wrong-owner') { [Ex030KeyGuard]::MockOwner=41 }
    if ($mutation -ceq 'captured') { [Ex030KeyGuard]::MockCapture=32 }
    if ($mutation -ceq 'unexpected-window') { [Ex030KeyGuard]::MockExtra=99 }
    $script:badFocus = $mutation -ceq 'no-focus'
    $script:badRoot = $mutation -ceq 'root-replaced'
    $script:badImage = $mutation -ceq 'scale'
    $script:badText = $mutation -ceq 'wrong-status'
    [IO.File]::WriteAllText((Join-Path $PSScriptRoot ('trace/'+$g.phase+'.sent')), (ConvertTo-Json $g -Depth 12 -Compress))
    $reply = Invoke-OrcaOperation $row
    if ([bool]$reply.snapshot.screenshotBase64 -ne ($n -in @(2,4,7,10))) { throw '原图与无图帧混用' }
    if (($n -in @(2,3,4,6,7,9,10,12)) -and $script:lastRead) { throw '非授权代次进入一次动作槽' }
}
$script:cases = ConvertFrom-Json ([IO.File]::ReadAllText((Join-Path $PSScriptRoot 'cases.json')))
Start-Mock
foreach ($n in 2..12) { Frame $n }
Deny { Invoke-OrcaOperation ([pscustomobject]@{requestId=13;tool='get_app_state'}) }
foreach ($case in @(@(2,'control-type'),@(2,'missing-control'),@(2,'image-intent'),@(2,'repeat'),@(2,'restore'),
    @(2,'scale'),@(2,'no-focus'),@(3,'control'),@(3,'main'),@(3,'sidecar'),@(4,'root-replaced'),
    @(5,'no-control'),@(5,'wrong-owner'),@(5,'captured'),
    @(5,'unexpected-window'),@(6,'element'),@(7,'no-front'),@(7,'not-destroyed'),@(7,'wrong-status'),@(10,'exit-reused'))) {
    Start-Mock
    for ($n=2;$n -lt $case[0];$n++) { Frame $n }
    Deny { Frame $case[0] $case[1] }
    if ($script:discardFrame -ne -1) { throw '反例未封闭' }
    Deny { Frame $case[0] }
}
# 同一真实守卫源码配内存时钟，证明严格半秒界线及禁止错误输入标记。
Start-Mock
Frame 2
$start=1234L
[Ex030KeyGuard]::MockNow = $start + [Diagnostics.Stopwatch]::Frequency / 2 - 1
if ([Ex030KeyGuard]::Before('discard-original',31,22,41,31,12,37,$start,56) -le 0) { throw '未满半秒却拒绝' }
if ([Ex030KeyGuard]::Before('discard-original',31,22,41,31,12,37,$start,55) -ne 0) { throw '输入标记变更未拒绝' }
[Ex030KeyGuard]::MockNow++
if ([Ex030KeyGuard]::Before('discard-original',31,22,41,31,12,37,$start,56) -ne 0) { throw '达到半秒仍允许' }
[Console]::WriteLine('transition-simulation-ok')
'''


class TransitionBridge(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.clock = digest(P2/'read-clock.node')
        _,cls.upstream = cli()
        cls.script,cls.changes,cls.cli = transition.transition_content(cls.clock,cls.upstream)
        BASE.mkdir(parents=True,exist_ok=True)

    def test_legacy_generation_matches_git(self):
        previous = {}
        for module in (continuation_build,finish_build):
            old = ModuleType(module.__name__)
            source = run(['git','show','HEAD:tools/ex030_provider/'+module.__name__+'.py'],cwd=ROOT)
            with patch.dict('sys.modules',previous):
                exec(compile(source,module.__file__,'exec'),old.__dict__)
            previous[module.__name__] = old
            build = module.__name__.replace('_build','_content')
            self.assertEqual(getattr(old,build)(self.clock,self.upstream),getattr(module,build)(self.clock,self.upstream))
        # 读取器旧路径也保持逐字节一致，使用合成映像而非实际探针。
        with tempfile.TemporaryDirectory(dir=BASE) as folder:
            exe = Path(folder)/'sample.bin'
            exe.write_bytes(b'transition-offline')
            for module in (continuation_build,finish_build):
                old = previous[module.__name__]
                reader = module.__name__.replace('_build','_reader')
                with patch.object(old,'EXE',exe),patch.object(old,'SHA',digest(exe)),\
                     patch.object(module,'EXE',exe),patch.object(module,'SHA',digest(exe)):
                    self.assertEqual(getattr(old,reader)(),getattr(module,reader)())

    def test_reader_source_host_and_manifest(self):
        self.assertEqual(transition.EXE,ROOT/'build/ex030-p2-transition/discard.exe')
        with patch.object(transition,'SHA','0'*64),self.assertRaisesRegex(ValueError,'尚未核定'):
            transition.transition_reader()
        with tempfile.TemporaryDirectory(dir=BASE) as folder:
            dest = Path(folder)
            fake = dest/'sample.bin'
            fake.write_bytes(b'not-a-probe')
            with patch.object(transition,'EXE',fake),patch.object(transition,'SHA',digest(fake)),\
                 patch('continuation_build.holder_image',return_value=fake):
                source = transition.transition_reader()
                self.assertIn(b'{"business","control","exit"}',source)
                self.assertIn(b'bool business=args[0]=="control";',source)
                self.assertIn(b'parts.Length==4',source)
                self.assertIn(b'CheckRoot(tree,true,business);Visit(tree,0);',source)
                self.assertIn(b'start==end',source)
                reader = compile_cs(dest,source,'keys-read',reader=True)
                (dest/'KeyReader.cs').write_bytes(source)
                host = dest/'discard-reader.ps1'
                host.write_bytes(transition.transition_host_source(dest))
                self.assertIn(b"ValidateSet('business','control','exit')",host.read_bytes())
                self.assertIn(digest(reader).encode(),host.read_bytes())
                manifest = transition.transition_targets(dest)
                self.assertEqual(manifest['reader_host'],digest(host))
                self.assertEqual(manifest['probe'],digest(fake))
                host.write_bytes(host.read_bytes()+b'changed')
                with self.assertRaises(ValueError):
                    transition.transition_targets(dest)

    def test_late_guards(self):
        # 独立生成新布局的守卫。内存桩不进行预热，实包的托管读取由专项覆盖。
        self.script,self.changes,self.cli = transition.transition_content(self.clock,self.upstream,late=True)
        self.test_rpc_cli_channel_offline(late=True)
        self.test_provider_mock_sequence_and_native_guard(late=True)

    def test_rpc_cli_channel_offline(self,late=False):
        src = {Path(k).stem:v for k,v in self.changes.items()}
        rpc = src['runtime-rpc-request-admission']
        channel = src['desktop-script-serve-channel']
        policy = src['pipe-policy']
        self.assertIn('readCalls = 13',rpc)
        self.assertIn('++readFrames > 12',channel)
        self.assertIn('guard.frame !== readFrames || guard.provider !== this.child.pid',channel)
        self.assertIn('guard.sidecar !== process.pid || guard.target !== process.env.EX030_TARGET_PID',channel)
        self.assertLess(channel.index("readSave(phase+'.sent', JSON.stringify(guard))"),channel.index('this.child.stdin.write(payload'))
        start = self.cli.index('async function p2Arguments()')
        body = self.cli[start:self.cli.index('if (require.main === module)',start)]
        pieces = (body,channel[channel.index('const transitionPhases'):],rpc[rpc.index('function transitionRpc'):])
        with tempfile.TemporaryDirectory(dir=BASE) as folder:
            tmp = Path(folder)/'offline.mts'
            node = PVE/'bin/node.exe'
            for code in (self.cli,rpc,channel,policy):
                tmp.write_text(code,encoding='utf-8')
                run([node,'--no-warnings','--experimental-transform-types','--check',tmp])
            tmp.write_text('\n'.join(pieces)+'\nconst CASES='+json.dumps(list(rows(late)))+'\n'+NODE_TEST,encoding='utf-8')
            self.assertEqual(run([node,'--no-warnings',tmp]),b'')

    def test_provider_mock_sequence_and_native_guard(self,late=False):
        script = self.script.decode('utf-8-sig')
        self.assertIn('PrintWindow(hwnd, hdc, 2)',script)
        for text in ('CopyFromScreen','HighQualityBilinear','Invoke-DiscardRead'):
            self.assertNotIn(text,script)
        self.assertIn("$key+'-pair.json'",script)
        self.assertIn("$key+'.observe'",script)
        self.assertIn('$start -gt $script:readStart',script)
        self.assertIn('now-start<System.Diagnostics.Stopwatch.Frequency/2',script)
        actions = script[script.index('function Invoke-DiscardOnce('):script.index('function Invoke-OrcaServeLoop')]
        self.assertEqual(actions.count('$pattern.Invoke()'),1)
        self.assertNotRegex(actions,r'Restore-OrcaWindow|Activate|SendInput|mouse_event|Start-Sleep')
        self.assertIn('$after = New-OrcaSnapshot $op.app $null $op.windowId $null',actions)
        start = script.index('public static class Ex030KeyGuard')
        native = 'using System;\n'+script[start:script.index('public sealed partial class Ex030Node {\n    // 仅声明上游',start)]
        mocked = re.sub(r'^    \[System\.Runtime\.InteropServices\.DllImport[^\n]+(?:\n    static extern[^\n]+)?\n','',native,flags=re.M)
        self.assertNotIn('DllImport',mocked)
        mocked = mocked[:mocked.rindex('}')]+NATIVE_MOCK+'}\n'
        mocked = mocked.replace('System.Diagnostics.Stopwatch.GetTimestamp()','MockNow')
        # 只加载合成验证所需的函数定义；原脚本不会被执行，甚至不运行它的握手。
        anchors = ('function Assert-CalibrationRequest(', 'function Assert-CalibrationProcess(')
        read_assert = script[script.index(anchors[0]):script.index(anchors[1])]
        click_assert = script[script.index('function Assert-DiscardRequest('):script.index('function Invoke-DiscardOnce(')]
        state = script[script.index('# 四张原图'):script.index('function Get-ContinuationRect(')]
        with tempfile.TemporaryDirectory(dir=BASE) as folder:
            dest = Path(folder)
            (dest/'bin').mkdir(); (dest/'trace').mkdir()
            (dest/'cases.json').write_text(json.dumps(list(rows(late))),encoding='utf-8')
            (dest/'bin/mock-runtime.ps1').write_text(state+read_assert+click_assert,encoding='utf-8-sig')
            full = dest/'parse-only.ps1'
            full.write_bytes(self.script)
            compile_cs(dest,native.encode(),'parse-native')
            compile_cs(dest,mocked.encode(),'mock-guard')
            scenario = PS_TEST
            if late:
                scenario = scenario.replace('[Ex030KeyGuard]::MockFirstAlive = ($n',
                    '[Ex030KeyGuard]::MockCtrlVisible = ($n -ge 7 -or $mutation -ceq \'early-control\')\n    [Ex030KeyGuard]::MockFirstAlive = ($n')
                scenario = scenario.replace("@(5,'no-control')", "@(5,'early-control'),@(7,'no-control'),@(7,'control'),@(8,'control')")
                scenario = scenario.replace("'discard-original',31,22,41,31", "'discard-original',31,22,0,31")
            ps = dest/'offline.ps1'
            ps.write_text("$t=$null; $e=$null\n$null=[System.Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot 'parse-only.ps1'),[ref]$t,[ref]$e)\nif ($e.Count) { throw ($e -join '; ') }\n"+scenario,encoding='utf-8-sig')
            env = {k:v for k,v in os.environ.items() if not k.startswith('EX030_')}
            self.assertEqual(run([SHELL,'-NoLogo','-NoProfile','-NonInteractive','-File',ps],cwd=dest,env=env).strip(),
                             b'transition-simulation-ok')


if __name__=='__main__':
    unittest.main()
