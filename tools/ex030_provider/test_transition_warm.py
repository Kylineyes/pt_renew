"""首帧超时后的内存初始化：不读取窗口，真实提供方只允许一次能力握手。"""
import json
import os
from pathlib import Path
import statistics
import subprocess as sp
from tempfile import TemporaryDirectory
import unittest

from build import replace_once
from guest_runtime import digest,need
from p2_build import COLD_TRANSITION,HERE,P2,WARM_TRANSITION,TRANSITION,content
from p2_plan import BASE,BUILDS,fresh,load,load_checks
from pve_witness import SHELL

START = '    Invoke-OrcaServeLoop\n'
MEMORY = (HERE/'transition-warm.ps1').read_text('utf-8')
REQUEST = b'{"tool":"handshake","requestId":1}\n'


def serve(script):
    env = {k:v for k,v in os.environ.items() if not k.startswith('EX030_')}
    with TemporaryDirectory(dir=BASE) as tmp:
        path = Path(tmp)/'runtime.ps1'
        path.write_bytes(script)
        result = sp.run([SHELL,'-NoLogo','-NoProfile','-NonInteractive','-File',path,'-Serve'],
                        cwd=tmp,env=dict(env,EX030_PROBE_ONLY='1'),input=REQUEST,capture_output=True,
                        timeout=30,creationflags=sp.CREATE_NO_WINDOW)
        need(result.returncode==0 and not result.stderr,result.stderr.decode('utf-8',errors='replace')[:1500])
        return [json.loads(line) for line in result.stdout.splitlines()]


def measure(warm):
    # 两臂在相同位置只跑纯内存样本，计时点与正式提供方计时无关。
    data = content(WARM_TRANSITION,digest(P2/'read-clock.node'))[0].decode('utf-8-sig')
    pre = 'Initialize-TransitionCode\n'
    timed = '''$timer = [Diagnostics.Stopwatch]::StartNew()
    Initialize-TransitionMemory
    $timer.Stop()
    [Console]::Out.WriteLine($timer.ElapsedTicks)
    [Console]::Out.WriteLine([Diagnostics.Stopwatch]::Frequency)
'''
    data = replace_once(data,pre+START,(pre if warm else '')+timed+START)
    ticks,hz,ready,hello = serve(data.encode('utf-8-sig'))
    need(ready=={'ready':True} and hello['ok'] and hello['requestId']==1 and 0<ticks<hz*10,'无窗计时失败')
    return ticks*1000/hz


class TransitionWarm(unittest.TestCase):
    def test_only_pure_startup_changes(self):
        clock = digest(P2/'read-clock.node')
        cold = content(COLD_TRANSITION,clock)[0]
        warm = content(WARM_TRANSITION,clock)[0]
        self.assertEqual(cold,(COLD_TRANSITION/'runtime.ps1').read_bytes())
        self.assertEqual(warm,cold.replace(START.encode(),(MEMORY+START).encode()))
        self.assertEqual(warm.count(MEMORY.encode()),1)
        self.assertNotRegex(MEMORY,r'\$env:|\$script:|::Capture|::TransitionThread|::Before|\bInvoke\b|Get-Process|'
                                   r'Get-Finish|Get-OrcaRoot|Get-ContinuationRect|FocusedElement|FromHandle|PrintWindow')

    def test_cold_plan_stays_spent(self):
        run = 'ex030-53ca245f1f0241d5b8ec626e15dfab7a'
        sha = '411d91b0de16e538a1e46751c28f046f889b187199d1f94dce43d3ee75a2dc37'
        plan = load_checks()[0].read(BASE/(run+'.plan.json'))
        self.assertEqual(plan['build'],'e89b5f11cbb0fc46dddeff4f67a4a52a72b7ada5bdfdba0951d5ed7fe0f28634')
        self.assertNotEqual(plan['build'],BUILDS['transition'][1])
        with self.assertRaises(ValueError):
            fresh(plan)
        with self.assertRaises(ValueError):
            load('transition',run,sha)
        report = load_checks()[0].read(BASE/run/'route.json')
        self.assertFalse(report['passed'])
        self.assertFalse(report['dispatch_allowed'])
        self.assertEqual(report['target_wait'],10)
        step = load_checks()[0].read(BASE/run/'before-image.json')
        self.assertNotIn('checked',step['marks'])
        self.assertNotIn('after',step)
        self.assertGreaterEqual(step['marks']['cli_stdout_eof']-step['marks']['start'],report['qpc_hz']//2)
        self.assertFalse((BASE/run/'before-image.request.json').exists())

    def test_managed_focus_and_contract(self):
        clock = digest(P2/'read-clock.node')
        old = content(WARM_TRANSITION,clock)[0]
        self.assertEqual(old,(WARM_TRANSITION/'runtime.ps1').read_bytes())
        managed = content(TRANSITION,clock)[0]
        self.assertEqual(managed.split(b'function Assert-DiscardRequest(')[1].split(b'function Invoke-OrcaServeLoop')[0],
                         old.split(b'function Assert-DiscardRequest(')[1].split(b'function Invoke-OrcaServeLoop')[0])
        self.assertEqual(managed.count(b'$script:timing['),7)
        self.assertIn(b'[IO.FileMode]::CreateNew',managed)
        # 用实际编译的纯谓词核拒绝路径，不建 UIA 元素或窗口。
        cases = '''    $cases = @(
        @(17,17,'取消','取消',$false,'button','button','QPushButton',$true,$false,$true,$false),
        @(17,17,'正常收尾','正常收尾',$false,'finish','finish','QPushButton',$true,$false,$true,$false),
        @(17,17,'放弃更改','取消',$true,'button','button','QPushButton',$true,$false,$true,$false)
    )
    function Match-Fields($row) {
        [TransitionRead]::Matches($row[0],$row[1],$row[2],$row[3],$row[4],$row[5],$row[6],$row[7],
                                  $row[8],$row[9],$row[10],$row[11])
    }
    foreach ($row in $cases) {
        if (!(Match-Fields $row)) { throw '正确焦点被拒绝' }
        foreach ($index in @(0,2,5,7,8,9,10,11)) {
            $bad = $row.Clone()
            if ($index -eq 0) { $bad[0] = 18 }
            elseif ($index -lt 8) { $bad[$index] = '其他' }
            else { $bad[$index] = !$bad[$index] }
            if (Match-Fields $bad) { throw '错误焦点被接受' }
        }
    }
    $cases[2][4] = $false
    if (Match-Fields $cases[2]) { throw '错误允许了提前转焦' }
    $cases[1][2] = '放弃更改'; $cases[1][4] = $true
    if (Match-Fields $cases[1]) { throw '控制窗误接受了放弃' }
'''
        ready,hello = serve(managed.replace(START.encode(),(cases+START).encode()))
        self.assertEqual(ready,{'ready':True})
        self.assertTrue(hello['ok'])

    def test_warm_timeout_after_join(self):
        name = 'ex030-987b82a9d6a747b896752452abb722c8'
        slot = BASE/name
        step = load_checks()[0].read(slot/'before-image.json')
        marks = step['marks']
        self.assertLess(marks['joined']-marks['start'],5000000)
        self.assertGreaterEqual(marks['checked']-marks['start'],5000000)
        self.assertNotIn('request',marks)
        self.assertFalse((slot/'before-image.request.json').exists())
        with self.assertRaises(ValueError):
            fresh(load_checks()[0].read(BASE/(name+'.plan.json')))

    def test_only_handshake(self):
        warm = content(TRANSITION,digest(P2/'read-clock.node'))[0]
        ready,hello = serve(warm)
        self.assertEqual(ready,{'ready':True})
        self.assertTrue(hello['ok'])
        self.assertEqual(hello['requestId'],1)
        caps = hello['capabilities']['supports']
        self.assertFalse(caps['observation']['screenshot'])
        self.assertFalse(any(caps['actions'].values()))


if __name__=='__main__':
    pairs = []
    for index in range(5):
        order = (False,True) if index%2==0 else (True,False)
        pairs.append({'warm' if warm else 'cold':measure(warm) for warm in order})
    print(json.dumps(dict(samples_ms=pairs,median_ms={k:statistics.median(p[k] for p in pairs)
                                                     for k in ('cold','warm')}),indent=2))
