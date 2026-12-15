"""H2 统一通道的纯协议测试和真实无窗握手。模型窗口、原图和回执均不能作现场证据。"""
import json
import os
from pathlib import Path
import subprocess as sp
from tempfile import TemporaryDirectory
import unittest

from h2_channel import FRAMES, IMAGES, cli_args, section, source, typescript
from h2_channel_build import NODE_REL, P2, digest, transport
from p2_plan import BASE, ROOT
from pve_witness import SHELL
from test_transition_warm import serve

# 只借用历史输入的结构，换为固定虚构 PID、出生时间与窗口。绝不改写原帧或调用旧进程。
MOVE = ROOT/'ex030-32a87d7f00d44039b58271c1b7b4d578/trace'
LATE = ROOT/'ex030-05e22c47a13f4d549cc55381b48fc61a/trace'
BIRTH = '123456789012345678'


def samples():
    yield dict(op=dict(tool='handshake',requestId=1),guard={},params={})
    for n,step in enumerate(FRAMES[1:],2):
        trace,index = (MOVE,n) if n<=15 else (LATE,n-14)
        op = json.loads((trace/f'request-{index}.raw').read_bytes())
        h = dict(main=22,move=33,business=44,panel=55,exit=66)[step.role]
        op.update(windowId=h,app='pid:12',requestId=n)
        guard = dict(target='12',birth=BIRTH,hwnd=h,main=22,control=55 if n>=21 else 0,
                     frame=n,phase=step.label,provider=99,sidecar=98)
        params = dict(windowId=h,app=op['app'])
        if not step.image:
            params['noScreenshot']=True
        xy = None
        for k in ('x','y','key','value','element'):
            if k in op:
                guard[k]=op[k]
                if k!='element':
                    params[k]=op[k]
        if 'element' in op:
            params['elementIndex']=op['element']['index']
            xy=(params['elementIndex'],op.get('value',22))
        if n==3:
            xy=(op['x'],op['y'])
        if op['tool']=='click':
            params.update(clickCount=1,mouseButton='left')
        yield dict(op=op,guard=guard,params=params,argv=json.loads(cli_args(n,12,h,xy)))


NODE = r'''
import assert from 'node:assert/strict'
const process = {env:{EX030_H2:'unified',EX030_TARGET_PID:'12',EX030_TARGET_BIRTH:'123456789012345678'}}
const sequence = h2Sequence()
const warm = []
const loadRuntimeClientClass = async () => { warm.push('loaded') }
Object.assign(process.env,{EX030_READ:'1',EX030_ROOT:'slot'})
Object.assign(process,{cwd:()=> 'slot', argv:['node','cli','--p2-once'], stdout:{write:s=>warm.push(s)}})
const checkBad = (n,change) => {
  const run = h2Sequence()
  for (let i=1;i<n;i++) assert(run(rows[i-1].op,rows[i-1].guard,i))
  const altered = structuredClone(rows[n-1]); change(altered)
  assert(!run(altered.op,altered.guard,n),'未拒绝 '+n)
  assert(!run(rows[n-1].op,rows[n-1].guard,n),'拒绝后仍能重试 '+n)
}
for (const [i,row] of rows.entries()) {
  const n = i+1, step=h2Frames[i], {op,guard,params,argv} = row
  assert(h2Rpc(step.method,params,n),'RPC '+n)
  assert(sequence(op,guard,n),'侧车 '+n)
  assert(!h2Rpc(step.method,{...params,restoreWindow:true},n))
  assert(!h2Rpc('computer.launchApp',params,n))
  checkBad(n,r=>r.op.requestId++)
  if (n===1) continue
  process.env.EX030_H2_FRAME=String(n)
  process.stdin=[JSON.stringify(argv)]
  assert.deepEqual(await p2Arguments(),argv)
  assert.deepEqual(warm.splice(0),['loaded','p2-ready:no-query\n'])
  assert(h2Args(argv,n),'CLI '+n)
  assert(!h2Args([...argv,'--restore-window'],n))
  assert(!h2Args(argv.with(7,'9007199254740993'),n))
  assert(!h2Rpc(step.method,{...params,noScreenshot:step.image},n))
  checkBad(n,r=>r.guard.main++)
  checkBad(n,r=>r.guard.birth='1')
  checkBad(n,r=>r.guard.control++)
  checkBad(n,r=>r.op.noScreenshot=!r.op.noScreenshot)
  checkBad(n,r=>r.op.restoreWindow=true)
  if(n>2) checkBad(n,r=>r.guard.provider++)
  if(n>2) checkBad(n,r=>r.guard.hwnd=r.op.windowId=n<8?33:22)
  if(n>2) checkBad(n,r=>r.guard.sidecar++)
  if (op.element) checkBad(n,r=>r.op.element.runtimeId=[1])
  if (op.key) checkBad(n,r=>r.guard.key=r.op.key='enter')
  if (op.value) checkBad(n,r=>r.guard.value=r.op.value='999')
  if (n>=16) checkBad(n,r=>r.op.windowId=r.guard.hwnd=33)
}
assert(!sequence(rows[0].op,{},1))
assert(!h2Rpc('computer.capabilities',{},27))
for (const env of ['EX030_PROBE_ONLY','EX030_CHAIN','EX030_DISCARD','EX030_SELECT','EX030_KEYS','EX030_COMMIT']) {
  process.env[env]='1'
  assert(!h2Rpc(h2Frames[1].method,rows[1].params,2))
  assert(!h2Args(rows[1].argv,2))
  delete process.env[env]
}
'''

# 只提取分帧、守卫、路由函数。没有桌面 API、UIA、真实进程或输入方法。
MOCK = r'''
$ErrorActionPreference='Stop'
$env:EX030_H2='unified'; $env:EX030_TARGET_PID='12'; $env:EX030_TARGET_BIRTH='123456789012345678'
$env:EX030_ROOT=$PSScriptRoot
function Get-CalibrationHandshake { 'mock' }
function Reply($h,$id) { [pscustomobject]@{ok=$true;snapshot=[pscustomobject]@{windowId=$h;snapshotId="sim-$id"}} }
function Invoke-ChainRead($op) {
    $script:lastRead = (Reply $op.windowId $op.requestId).snapshot
    [pscustomobject]@{ok=$true;snapshot=$script:lastRead}
}
function Check-Action($op,$prior,$allowed) {
    if ($op.requestId -notin $allowed -or $prior.snapshotId -cne ('sim-'+($op.requestId-1))) { throw '移动动作没有独立前帧' }
    Reply $op.windowId $op.requestId
}
function Invoke-Selection($op) { Check-Action $op $script:lastRead @(3) }
function Invoke-CalibrationKey($op) { Check-Action $op $script:lastRead @(5,7,11) }
function Invoke-CalibrationValue($op) { Check-Action $op $script:lastRead @(9,13) }
function Invoke-Commit($op) { Check-Action $op $script:lastMove @(15) }
function Assert-CalibrationRequest($op,$image) {}
function Get-CalibrationProcess($app) { [pscustomobject]@{Id=12} }
function Resolve-OrcaTargetWindow($t,$h,$idx) { [IntPtr][long]$h }
function Get-FinishThread($t,$h) { 987 }
function Get-FinishWindowContract { 'mock' }
function Get-FinishFocus($t,$contract) {}
function Get-OrcaScreenshotRequest($op) { 'mock' }
function New-OrcaSnapshot($app,$image,$h,$idx) { (Reply $h $script:frame).snapshot }
function Assert-FinishSnap($s,$t,$h,$image) {
    if ($image -ne ($script:frame -in @(16,18,21,24))) { throw '错误的原图帧' }
}
function Invoke-DiscardOnce($op,$s,$n) {
    if ($s.snapshotId -cne ('sim-'+($n-1)) -or $n -notin @(20,23,26)) { throw '非新代次或错误动作' }
    Reply $op.windowId $n
}
function Frame($item) {
    $script:frame=$item.op.requestId
    if ($script:frame -gt 1) {
        $item.guard.provider=$PID
        [IO.File]::WriteAllText((Join-Path $PSScriptRoot ('trace/'+$item.guard.phase+'.sent')),
            (ConvertTo-Json -InputObject $item.guard -Depth 20 -Compress))
    }
    $null=Invoke-OrcaOperation $item.op
}
$cases=ConvertFrom-Json ([IO.File]::ReadAllText((Join-Path $PSScriptRoot 'cases.json')))
. (Join-Path $PSScriptRoot 'bin/mock.ps1')
Frame $cases[0]
try { Frame $cases[1] } catch { if ($_.Exception.Message -ne '未核准 H2 动作') { throw } }
if ($script:h2Next -ne -1) { throw '未封闭' }
. (Join-Path $PSScriptRoot 'bin/mock.ps1')
$script:h2Dispatch=$true
foreach ($item in $cases) { Frame $item }
if ($script:h2Next -ne 27 -or $script:h2Snapshots.Count -ne 25 -or $script:lastRead) { throw 'H2 计数或授权残留' }
try { Frame $cases[0] } catch {}
if ($script:h2Next -ne -1) { throw '第二次握手未拒绝' }
'''


class Unified(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.script,cls.sources=transport(digest(P2/'read-clock.node'))
        cls.text=cls.script.decode('utf-8-sig')
        cls.rows=json.dumps(list(samples()),ensure_ascii=False)

    def test_protocol(self):
        self.assertEqual(IMAGES,{16:'before-image',18:'after-image',21:'control-image',24:'exit-image'})
        self.assertEqual([n for n,f in enumerate(FRAMES,1) if f.tool=='click'],[3,15,20,23,26])
        for n in (1,0,True,27,3,9,13,15,20,23,26):
            with self.assertRaises(ValueError):
                cli_args(n,12,22)
        for n in (*IMAGES,17):
            with self.assertRaises(ValueError):
                cli_args(n,12,22,(1,22))
        self.assertNotIn('场景：P2 /',self.text)
        self.assertEqual(self.text.count('function Invoke-OrcaOperation('),1)
        self.assertIn('$script:h2Dispatch = $false',self.text)
        self.assertNotIn('function Invoke-DiscardRead',self.text)
        self.assertNotIn('Invoke-OrcaLaunchApp $Operation',self.text)
        self.assertIn('H2 资格包仅允许无目标握手',str(self.sources))
        for part in ('cli','rpc','frame'):
            self.assertEqual(sum(typescript(part) in s for s in self.sources.values()),1)

    def test_node(self):
        # 运行和实际打包输入相同的三个谓词，共享一张不可变帧表。
        cli = section(self.sources['src/cli/index.ts'],'async function p2Arguments()', 'if (require.main === module)')
        body = '\n'.join((typescript('cli'),cli,source('h2-rpc.ts'),source('h2-frame.ts')))
        with TemporaryDirectory(dir=BASE) as tmp:
            script=Path(tmp)/'test.mts'
            script.write_text(body+'\nconst rows='+self.rows+'\n'+NODE,encoding='utf8')
            sp.run([P2/NODE_REL,'--no-warnings',script],check=True,timeout=20,creationflags=sp.CREATE_NO_WINDOW)

    def test_provider_model(self):
        move=section(self.text,'function Invoke-H2Move(', '# H2 同一提供方')
        move=move.replace('[H2MoveGuard]::OwnedDialog([IntPtr][long]$script:chainMain,[uint32]$env:EX030_TARGET_PID)','33')
        self.assertNotIn('::',move)
        late=section(self.text,'function Invoke-H2Late(', 'function Get-ContinuationRect(')
        dispatcher=section(self.text,'$script:h2Next = 1\n','function Invoke-OrcaServeLoop {')
        init=section(self.text,'$script:transitionStage = $null','function Get-FinishWindowContract')
        with TemporaryDirectory(dir=BASE) as tmp:
            root=Path(tmp)
            (root/'bin').mkdir(); (root/'trace').mkdir()
            (root/'bin/mock.ps1').write_text(init+move+late+dispatcher,encoding='utf-8-sig')
            (root/'cases.json').write_text(self.rows,encoding='utf8')
            path=root/'model.ps1'
            path.write_text(MOCK,encoding='utf-8-sig')
            sp.run([SHELL,'-NoProfile','-NonInteractive','-File',path],env={k:v for k,v in os.environ.items()
                   if not k.startswith('EX030_')},check=True,timeout=20,creationflags=sp.CREATE_NO_WINDOW)

    def test_pinned_handshake(self):
        from h2_channel_build import review_hello
        self.assertEqual(review_hello(),dict(files=301,children=17,remaining=0,dispatch_allowed=False))

    def test_external_object(self):
        from h2_external_core import BASE as evidence, inspect, check_source, parse, pinned
        self.assertEqual(inspect(),parse(pinned(evidence/'core.json',
                         '71c14a8387389f970e05f0c46a7ee0ff3caf60692544bc66ea030eb1b780543e')))
        from h2_external_core import external_source, WITNESS
        text=external_source().decode()+WITNESS.read_text('utf8')
        for bad in ('->click(', 'driveMove', 'SetForegroundWindow', '->trigger(', 'focusPrimitive'):
            with self.subTest(bad=bad),self.assertRaises(ValueError):
                check_source(text+bad)
        with self.assertRaises(ValueError):
            check_source(text.replace('movement->complete()','true'))

    def test_handshake_only(self):
        ready,hello=serve(self.script)
        self.assertTrue(ready['ready'] and hello['ok'])
        caps=hello['capabilities']['supports']
        self.assertFalse(caps['observation']['screenshot'])
        self.assertFalse(any(caps['actions'].values()))


if __name__=='__main__':
    unittest.main()
