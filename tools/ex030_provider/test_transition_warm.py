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
from p2_build import COLD_TRANSITION,HERE,P2,TRANSITION,content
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
    data = content(TRANSITION,digest(P2/'read-clock.node'))[0].decode('utf-8-sig')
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
        warm = content(TRANSITION,clock)[0]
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
