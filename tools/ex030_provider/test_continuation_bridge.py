"""续行桥离线测试：只求值参数和状态机，不发送 RPC、不查窗、不调用真实点击。"""
from hashlib import sha256
import json
from pathlib import Path
import subprocess as sp
import tempfile
import unittest
from unittest.mock import patch

from build import BASE as WAVE,ROOT
from continuation_build import EXE,continuation_reader,continuation_targets
from discard_sample import EXE as OLD_EXE,SHA as OLD_SHA,context_source,host_source
from p2_build import CONTINUATION,MODES,content
from p2_port import arguments
from pve_build import ROOT as PVE
from pve_witness import SHELL
from read_build import P2,REPO

BASE = WAVE/'pve/p2/continuation-bridge'
BUTTON = 'QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton'


def run(argv,**kwargs):
    if 'input' not in kwargs:
        kwargs['stdin'] = sp.DEVNULL
    return sp.run(argv,timeout=40,check=True,capture_output=True,
                  creationflags=sp.CREATE_NO_WINDOW,**kwargs).stdout


NODE_TEST = r'''
import assert from 'node:assert/strict'
const process = {env:{EX030_DISCARD:'continuation',EX030_READ:'1',EX030_ROOT:'slot',EX030_TARGET_PID:'12'},
  argv:[],stdin:[],stdout:{write: value => assert.equal(value,'p2-ready:no-query\n')},cwd: () => 'slot'}
async function loadRuntimeClientClass() {} // 不加载运行时客户端，也不连接管道
const a = ['computer','get-app-state','--environment','local','--app','pid:12','--window-id','31']
const b = ['--no-screenshot','--json']
const click = ['--full-tree','--element-index','5','--mouse-button','left','--click-count','1']
const cap = ['computer','capabilities','--environment','local','--json']
async function cli(args, warm = true) {
  process.argv = ['node','cli',...(warm ? ['--p2-once'] : args)]
  process.stdin = [JSON.stringify(args)]
  return await p2Arguments()
}
assert.deepEqual(await cli([...a,'--json']),[...a,'--json'])
assert.deepEqual(await cli([...a,...b]),[...a,...b])
const c = a.with(1,'click')
assert.deepEqual(await cli([...c,...b,...click]),[...c,...b,...click])
assert.deepEqual(await cli(cap,false),cap)
await assert.rejects(() => cli([...a,'--json'],false))
for (const argv of [[...a,'--screenshot-format','png','--json'],[...a,'--screenshot-scale','1','--json'],
    [...a,'--screenshot-max-edge','1280','--json'],[...a,'--restore-window','--json'],[...a,'--json','--no-screenshot'],
    [...a.with(6,'--window-index'),'--json'],[...a.with(5,'pid:123'),'--json'],[...c,'--json',...click],
    [...c,...b,...click.with(2,'0')],[...c,...b,...click.with(4,'right')]]) {
  await assert.rejects(() => cli(argv))
}
for (const [k,v] of [['EX030_DISCARD','two-dialogs'],['EX030_PROBE_ONLY','1'],['EX030_KEYS','x'],
    ['EX030_SELECT','x'],['EX030_CHAIN','x'],['EX030_COMMIT','x'],['ORCA_COMPUTER_SCREENSHOT_TMPDIR','x']]) {
  const old = process.env[k]
  process.env[k]=v
  await assert.rejects(() => cli([...a,'--json']))
  if (old === undefined) delete process.env[k]; else process.env[k]=old
}

assert(continuationRpc('computer.capabilities',{},1))
assert(!continuationRpc('computer.capabilities',{noScreenshot:false},1))
const e = {name:'放弃更改',automationId:'QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton',
  className:'QPushButton',isDisabled:false,index:5,actions:['Invoke'],runtimeId:[88,9]}
for (let n=2; n<=9; n++) {
  const img = [2,4,7].includes(n), action = [6,9].includes(n), windowId = n<7 ? 31 : 41
  const rpc = action ? 'computer.click' : 'computer.getAppState'
  const params = {app:'pid:12',windowId,...(!img && {noScreenshot:true}),
    ...(action && {elementIndex:5,mouseButton:'left',clickCount:1})}
  assert(continuationRpc(rpc,params,n))
  assert(!continuationRpc(rpc,params,10))
  assert(!continuationRpc('computer.capabilities',params,n))
  for (const bad of [{app:'pid:13'},{windowId:'31'},{windowIndex:0},{noScreenshot:img ? false : undefined},
      {restoreWindow:false},{screenshotFormat:'png'},{screenshotScale:1},{screenshotMaxEdge:500},
      {rootElementIndex:1},{worktree:'other'},{session:'other'},{treeDiff:true}]) {
    assert(!continuationRpc(rpc,{...params,...bad},n))
  }
  const op = {requestId:n,tool:action ? 'click' : 'get_app_state',app:'pid:12',windowId,
    restoreWindow:false,noScreenshot:!img,...(action && {element:e,windowBounds:null,mouse_button:'left',click_count:1})}
  const guard = {phase:continuationPhases[n-2],target:'12',frame:n,hwnd:windowId,provider:65,sidecar:66,
    ...(action && {element:e})}
  for (const bad of [{noScreenshot:img},{noScreenshot:undefined},{restoreWindow:true},{windowIndex:0},
      {screenshotFormat:'png'},{screenshotScale:1},{screenshotMaxEdge:500},{requestId:n+1},{tool:'handshake'},{app:'pid:99'}]) {
    assert(!continuationFrame({...op,...bad},guard,n))
  }
  assert(!continuationFrame(op,{...guard,phase:'错槽'},n))
  assert(!continuationFrame(op,{...guard,hwnd:77},n))
  if (n>2) {
    const other = [7,8,9].includes(n) ? 31 : 41
    assert(!continuationFrame({...op,windowId:other},{...guard,hwnd:other},n))
  }
  if (action) {
    for (const bad of [{mouse_button:'right'},{click_count:2},{windowBounds:{}},
        {element:{...e,name:'取消'}},{element:{...e,runtimeId:[99,9]}}]) {
      assert(!continuationFrame({...op,...bad},guard,n))
    }
  }
  assert(continuationFrame(op,guard,n))
}
'''

PS_TEST = r'''
$ErrorActionPreference = 'Stop'
$env:EX030_TARGET_PID = '12'
$env:EX030_DISCARD = 'continuation'
Remove-Item Env:EX030_PROBE_ONLY -ErrorAction SilentlyContinue
$dir = $env:EX030_OFFLINE_BRIDGE_TEST
. (Join-Path $dir 'runtime.ps1') -Serve

function Deny([scriptblock]$attempt) {
    $rejected = $false
    try { $null = & $attempt } catch { $rejected = $true }
    if (!$rejected) { throw '应拒绝离线反例' }
}
function Start-Mock($live=$true) {
    $script:continuationLive=$live
    $script:discardFrame=1
    $script:lastRead=$null
    $script:seen=0
    $c = (Invoke-OrcaOperation ([pscustomobject]@{requestId=1;tool='handshake'})).capabilities.supports
    if ($c.observation.screenshot -ne $live -or $c.actions.click -ne $live -or
        $c.observation.annotatedScreenshot -or $c.actions.pressKey -or $c.windows.list) { throw '握手能力过宽' }
}
function Make-Read($n,$h) {
    [pscustomobject]@{requestId=$n;windowId=$h;tool='get_app_state';app='pid:12';restoreWindow=$false;
        noScreenshot=($n -notin @(2,4,7))}
}
$drop = [pscustomobject]@{index=5;automationId='QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton';
    name='放弃更改';isDisabled=$false;className='QPushButton';actions=@('Invoke');runtimeId=@(1,2)}
$cancel = $drop.PSObject.Copy()
$cancel.index=6; $cancel.name='取消'; $cancel.runtimeId=@(1,3)
function Make-Click($n,$h) {
    [pscustomobject]@{requestId=$n;tool='click';windowId=$h;windowBounds=$null;app='pid:12';restoreWindow=$false;
        noScreenshot=$true;click_count=1;mouse_button='left';element=$drop}
}
# 模拟所有外部边界；保留真实 Assert-CalibrationRequest 和 Assert-DiscardRequest。
function Get-CalibrationProcess($app) { [pscustomobject]@{Id=12} }
function Resolve-OrcaTargetWindow($target,$h,$index) { [IntPtr][int64]$h }
function Get-ContinuationWindow($target,$h) { [IntPtr]22 }
function Assert-CalibrationProcess($target) {}
function New-OrcaSnapshot($app,$request,$h,$index) {
    $script:seen++
    if ($request -and ($request.format -cne 'png' -or $null -ne $request.maxScale -or $null -ne $request.maxEdge)) { throw 'PNG 默认值改变' }
    $s = [pscustomobject]@{snapshotId="snapshot-$script:seen";app=[pscustomobject]@{pid=12};windowId=$h;
        windowTitle='放弃工作副本更改？';elements=@($drop,$cancel);truncation=[pscustomobject]@{truncated=$false;maxDepthReached=$false};
        windowBounds=[pscustomobject]@{width=3;height=2};screenshotError=$null;screenshotBase64=$null;
        screenshotFormat=$null;screenshotScale=$null;screenshotWidth=$null;screenshotHeight=$null}
    if ($request) {
        $bmp = New-Object System.Drawing.Bitmap 3,2
        try {
            $bmp.SetPixel(0,0,[System.Drawing.Color]::Red)
            $p = Encode-ContinuationPng $bmp $s.windowBounds
            $bytes = [Convert]::FromBase64String($p.base64)
            if ([BitConverter]::ToString($bytes,0,8) -cne '89-50-4E-47-0D-0A-1A-0A' -or $bytes[19] -ne 3 -or $bytes[23] -ne 2) { throw 'PNG 签名或 IHDR 错误' }
            $s.screenshotBase64 = $p.base64; $s.screenshotFormat = $p.format; $s.screenshotScale = $p.scale
            $s.screenshotWidth = $p.width; $s.screenshotHeight = $p.height
        } finally { $bmp.Dispose() }
    }
    if ($env:EX030_TEST_BAD_BITMAP -eq 'scale') { $s.screenshotScale=0.5 }
    if ($env:EX030_TEST_BAD_BITMAP -eq 'empty') { $s.screenshotBase64=$null }
    $s
}
function Invoke-DiscardOnce($op,$snapshot,$n) {
    $c = Assert-DiscardRequest $op $snapshot $n
    if ($c.name -cne '取消' -or $snapshot.snapshotId -cne "snapshot-$(if ($n -eq 6) {4} else {6})") { throw '使用了非点击前快照' }
    [pscustomobject]@{ok=$true;snapshot=[pscustomobject]@{windowId=$op.windowId;snapshotId="click-$n"}}
}
Start-Mock
foreach ($n in 2..9) {
    $h = if ($n -lt 7) {31} else {41}
    $reply = Invoke-OrcaOperation $(if ($n -in @(6,9)) { Make-Click $n $h } else { Make-Read $n $h })
    if ([bool]$reply.snapshot.screenshotBase64 -ne ($n -in @(2,4,7))) { throw '截图帧与业务帧混用' }
}
Deny { Invoke-OrcaOperation (Make-Read 10 41) }
Start-Mock $false
Deny { Invoke-OrcaOperation (Make-Read 2 31) }
foreach ($bad in @('noScreenshot','restoreWindow','requestId','format','root','scale','empty')) {
    Start-Mock
    $op = Make-Read 2 31
    if ($bad -eq 'format') { $op | Add-Member screenshotFormat 'png' }
    elseif ($bad -eq 'root') { $op | Add-Member root $null }
    elseif ($bad -in @('scale','empty')) { $env:EX030_TEST_BAD_BITMAP=$bad }
    else { $op.$bad = 'false' }
    try { Deny { Invoke-OrcaOperation $op } } finally { Remove-Item Env:EX030_TEST_BAD_BITMAP -ErrorAction SilentlyContinue }
    if ($script:discardFrame -ne -1) { throw '失败后未封闭' }
    Deny { Invoke-OrcaOperation (Make-Read 2 31) }
}
Start-Mock
$null = Invoke-OrcaOperation (Make-Read 2 31)
Deny { Invoke-OrcaOperation (Make-Read 3 41) }
Start-Mock
foreach ($n in 2..5) { $null = Invoke-OrcaOperation (Make-Read $n 31) }
$null = Invoke-OrcaOperation (Make-Click 6 31)
Deny { Invoke-OrcaOperation (Make-Read 7 31) }
foreach ($n in @(6,9)) {
    $s = New-OrcaSnapshot 'pid:12' $null 31 $null
    $op = Make-Click $n 31
    $op.element=$cancel
    Deny { Assert-DiscardRequest $op $s $n }
    $op.element=$drop; $op.noScreenshot=$false
    Deny { Assert-DiscardRequest $op $s $n }
}
[Console]::WriteLine('离线状态机和原生 PNG 编码通过')
'''


class ContinuationBridge(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.clock = sha256((P2/'read-clock.node').read_bytes()).hexdigest()
        cls.script,cls.changes = content(CONTINUATION,cls.clock)
        BASE.mkdir(parents=True,exist_ok=True)

    def test_existing_modes_byte_identical(self):
        from p2_plan import BUILDS
        for name in ('discard','chain','select','keys','values','commit'):
            with self.subTest(mode=name):
                dest,manifest,_ = BUILDS[name]
                self.assertEqual(dest,MODES[name])
                raw = (dest/'manifest.json').read_bytes()
                self.assertEqual(sha256(raw).hexdigest(),manifest)
                hashes = json.loads(raw)
                original = (dest/'inputs.json').read_bytes()
                self.assertEqual(sha256(original).hexdigest(),hashes['inputs'])
                script,overlay = content(dest,self.clock)
                self.assertEqual(sha256(script).hexdigest(),hashes['script'])
                self.assertEqual(overlay,json.loads(original))

    def test_reader_and_manifest(self):
        self.assertEqual(MODES['continuation'],PVE/'live-continuation')
        self.assertEqual(EXE,ROOT/'build/ex030-p2-continuation/discard.exe')
        with patch('continuation_build.SHA','0'*64):
            with self.assertRaisesRegex(ValueError,'尚未核定'):
                continuation_reader()
        # 不编译、不运行读取器；绑定已知旧映像后，输出须逐字节相同。
        with patch('continuation_build.EXE',OLD_EXE),patch('continuation_build.SHA',OLD_SHA):
            source = continuation_reader()
            self.assertEqual(source,context_source('shell'))
            with tempfile.TemporaryDirectory(dir=BASE) as folder:
                dest = Path(folder)
                (dest/'keys-read.exe').write_bytes(b'\x00')  # 无法执行的摘要样本
                (dest/'KeyReader.cs').write_bytes(source)
                host = dest/'discard-reader.ps1'
                host.write_bytes(host_source(dest))
                holder = dest/'holder.exe'
                holder.write_bytes(b'\x00')
                with patch('continuation_build.holder_image',return_value=holder):
                    self.assertEqual(continuation_targets(dest)['reader_host'],sha256(host.read_bytes()).hexdigest())
                    host.write_bytes(b'changed')
                    with self.assertRaises(ValueError):
                        continuation_targets(dest)

    def test_argv_rpc_sidecar_offline(self):
        def overlay(suffix):
            return next(text for path,text in self.changes.items() if path.endswith('/'+suffix+'.ts'))
        cli_index = overlay('index')
        cli = cli_index[cli_index.index('async function p2Arguments()'):
                        cli_index.index('if (require.main === module) {',cli_index.index('async function p2Arguments()'))]
        channel = overlay('desktop-script-serve-channel')
        rpc = overlay('runtime-rpc-request-admission')
        self.assertIn('!continuationRpc(request.method,request.params,++readCalls)',rpc)
        self.assertIn('readCalls = 10',rpc)
        self.assertIn('++readFrames > 9',channel)
        self.assertIn('guard.frame !== readFrames || guard.provider !== this.child.pid',channel)
        self.assertIn('guard.sidecar !== process.pid || guard.target !== process.env.EX030_TARGET_PID',channel)
        self.assertIn("readSave(phase+'.sent', JSON.stringify(guard))",channel)
        image = json.loads(arguments(None,12,31))
        image.remove('--no-screenshot')
        self.assertEqual(image,['computer','get-app-state','--environment','local','--app','pid:12','--window-id','31','--json'])
        with tempfile.TemporaryDirectory(dir=BASE) as folder:
            test = Path(folder)/'offline.mts'
            for source in (cli_index,channel,rpc,overlay('pipe-policy')):
                test.write_text(source,encoding='utf-8')
                run([PVE/'bin/node.exe','--no-warnings','--experimental-transform-types','--check',test])
            test.write_text(cli+channel[channel.index('const continuationPhases'):]+rpc[rpc.index('function continuationRpc'):]+NODE_TEST,
                            encoding='utf-8')
            self.assertEqual(run([PVE/'bin/node.exe','--no-warnings',test]),b'')

    def test_powershell_mock_sequence_and_png(self):
        text = self.script.decode('utf-8-sig')
        self.assertIn('PrintWindow(hwnd, hdc, 2)',text)
        self.assertNotIn('CopyFromScreen',text)
        self.assertNotIn('HighQualityBilinear',text)
        self.assertNotIn('Invoke-DiscardRead',text)
        self.assertIn('$after = New-OrcaSnapshot $op.app $null $op.windowId $null',text)
        self.assertIn('now-start<System.Diagnostics.Stopwatch.Frequency/2',text)
        self.assertIn("$start -gt $script:readStart",text)
        import os
        env = {k:v for k,v in os.environ.items() if not k.startswith('EX030_')}
        with tempfile.TemporaryDirectory(dir=BASE) as folder:
            p = Path(folder)
            (p/'runtime.ps1').write_bytes(self.script)
            (p/'test.ps1').write_text(PS_TEST,encoding='utf-8-sig')
            env['EX030_OFFLINE_BRIDGE_TEST'] = folder
            output = run([SHELL,'-NoLogo','-NoProfile','-NonInteractive','-File',p/'test.ps1'],cwd=p,env=env)
            self.assertEqual(output.decode('utf-8').splitlines(),['{"ready":true}','离线状态机和原生 PNG 编码通过'])

    def test_powershell_handshake_without_target(self):
        import os
        env = {k:v for k,v in os.environ.items() if not k.startswith('EX030_')}
        arg = [SHELL,'-NoLogo','-NoProfile','-NonInteractive','-File']
        request = b'{"tool":"handshake","requestId":1}\n'
        with tempfile.TemporaryDirectory(dir=BASE) as folder:
            p = Path(folder)
            replies = []
            env['EX030_PROBE_ONLY'] = '1'
            for provider in [content(MODES['discard'],self.clock)[0],self.script,self.script]:
                (p/'runtime.ps1').write_bytes(provider)
                if len(replies)==2:
                    del env['EX030_PROBE_ONLY']
                    env['EX030_DISCARD'] = 'continuation'
                ready,raw = run(arg+[p/'runtime.ps1','-Serve'],cwd=p,env=env,input=request).splitlines()
                self.assertEqual(ready,b'{"ready":true}')
                replies.append(json.loads(raw))
        old,hello,live = replies
        self.assertEqual(hello,old)
        self.assertFalse(hello['capabilities']['supports']['actions']['click'])
        self.assertFalse(hello['capabilities']['supports']['observation']['screenshot'])
        hello['capabilities']['supports']['actions']['click'] = True
        hello['capabilities']['supports']['observation']['screenshot'] = True
        self.assertEqual(live,hello)

    def test_fixed_upstream_cli_mapping(self):
        def source(relative):
            return (REPO/'src'/relative).read_text('utf-8')
        self.assertIn("noScreenshot: flags.has('no-screenshot') ? true : undefined",source('cli/computer/computer-action-flags.ts'))
        self.assertIn('noScreenshot: params.noScreenshot === true',source('main/computer/desktop-script/desktop-script-provider-params.ts'))
        fmt = source('cli/computer/computer-format.ts')
        self.assertIn('writeCliScreenshotTempFile(',fmt)
        self.assertIn('dataOmitted: true',fmt)
        self.assertIn('return response',fmt[fmt.index('// Preserve inline screenshot data'):])
        self.assertIn('JSON.stringify(prepareComputerCliJsonResult(response), null, 2)',source('cli/output/command-result-output.ts'))
        transport = source('cli/runtime/connection/transport.ts')
        self.assertIn('params: requestedParams,',transport)
        self.assertIn('statusRequestId ? undefined : params',transport)
        client = source('cli/runtime/client.ts')
        self.assertIn('fence: this.runtimeSourceFence,\n      restartWait: this.restartWait,\n      method,\n      params,',client)
        self.assertIn('request.method,\n        request.params,',source('cli/runtime/connection/local-runtime-send.ts'))

        # 运行固定上游 flag 函数和两条 CLI handler，只以纯内存桩截获 client.call 的 JSON 参数。
        flags = source('cli/arguments/flags.ts')
        actions = source('cli/computer/computer-action-flags.ts')
        target = source('cli/computer/computer-command-target.ts')
        handlers = source('cli/computer/computer.ts')
        snapshot = handlers[handlers.index("  'computer get-app-state':"):handlers.index("  'computer wait':")]
        click = handlers[handlers.index("  'computer click':"):handlers.index("  'computer perform-secondary-action':")]
        capture = r'''
import assert from 'node:assert/strict'
let wire
const fakeClient = { call: async (method,params) => { wire=JSON.parse(JSON.stringify({method,params})); return {} } }
const getBrowserWorktreeSelector = async () => undefined // 本槽经管道验证两个目录均为空
const validateExclusiveWindowTarget = () => {}, validateElementOrCoordinates = () => {}, validateMouseButton = () => {}
const assertComputerAppFlag = () => {}, formatGetAppState = () => {}, printResult = () => {}
const common = [['app','pid:12'],['window-id','31'],['environment','local'],['json',true]]
const handlers = { __HANDLERS__ }
for (const [command,extras,method,params] of [
  ['get-app-state',[],'computer.getAppState',{}],
  ['get-app-state',[['no-screenshot',true]],'computer.getAppState',{noScreenshot:true}],
  ['click',[['no-screenshot',true],['full-tree',true],['element-index','5'],['mouse-button','left'],['click-count','1']],
    'computer.click',{elementIndex:5,mouseButton:'left',clickCount:1,noScreenshot:true}]
]) {
  await handlers['computer '+command]({flags:new Map([...common,...extras]),client:fakeClient,cwd:'slot',json:true})
  assert.deepEqual(wire,{method,params:{app:'pid:12',windowId:31,...params}})
}
'''
        with tempfile.TemporaryDirectory(dir=BASE) as folder:
            test = Path(folder)/'upstream-offline.mts'
            test.write_text(flags[flags.index('export function getOptionalRepoKind'):]
                            +actions[actions.index('export function getComputerWindowTargetFlags'):]
                            +target[target.index('export type ComputerCliTarget'):]
                            +capture.replace('__HANDLERS__',snapshot+click),encoding='utf-8')
            self.assertEqual(run([PVE/'bin/node.exe','--no-warnings',test]),b'')


if __name__=='__main__':
    unittest.main()
