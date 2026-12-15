"""独立候选等价测试。仅纯对象、拒绝路径和已消费的无窗资格原件，不发动作。"""
import unittest

from h2_candidate import parse, pinned, read, sha
from h2_channel import section
from h2_runtime import DEST as OLD, RUNTIME_PIN
from p2_check import HELLO_SHA
import test_h2_runtime
import h2_warm as warm
import test_h2_warm_cost as cost


def function(script,name):
    return section(script,'function '+name,'\n}')+'\n}\n'


def compare_script(old,new):
    # 除两套被测实现外只提取纯函数。原窗、原线程、焦点及进程调用均为本地记录桩。
    parts=["$ErrorActionPreference='Stop'\n[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)\n"]
    for name in ('Test-OrcaSameRuntimeId','Get-OrcaScreenshotRequest','Get-FinishWindowContract'):
        parts.append(function(old,name))
    parts.extend(function(new,name) for name in ('Select-H2DiscardPair','Initialize-H2ImageMemory'))
    parts.append(function(old,'Assert-FinishSnap').replace('function Assert-FinishSnap','function Assert-OldSnap'))
    parts.append(function(new,'Assert-FinishSnap').replace('function Assert-FinishSnap','function Assert-NewSnap'))
    parts.append(warm.source('test-h2-warm-equivalence.ps1'))
    return ''.join(parts).encode('utf-8-sig')


class Candidate(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data=warm.verify(warm.RUNTIME_PIN)
        cls.old=pinned(OLD/'runtime.ps1',parse(pinned(OLD/'manifest.json',RUNTIME_PIN))['script']).decode('utf-8-sig')
        cls.new=pinned(warm.DEST/'runtime.ps1',cls.data['script']).decode('utf-8-sig')
        cls.runner=test_h2_runtime.Runtime()

    def test_frozen_hello(self):
        self.assertEqual(warm.review(),dict(files=301,children=17,remaining=0,dispatch_allowed=False,binding=warm.binding()))
        self.assertNotEqual(warm.RUNTIME_PIN,RUNTIME_PIN)
        self.assertNotEqual(warm.HELLO,warm.bound.HELLO)
        with self.assertRaises(ValueError):
            warm.verify(RUNTIME_PIN)

    def test_exact_change(self):
        self.assertNotEqual(OLD,warm.DEST)
        self.assertFalse(self.data['dispatch_allowed'])
        self.assertEqual(self.data['prior'],RUNTIME_PIN)
        self.assertEqual(self.new.count('Initialize-H2ImageMemory'),2)
        self.assertEqual(self.new.count('Select-H2DiscardPair'),3)
        self.assertEqual(function(self.new,'Get-OrcaScreenshotRequest'),function(self.old,'Get-OrcaScreenshotRequest'))
        helper=section(self.new,'# 直接复用原放弃框的两条谓词',warm.ANCHOR)
        self.assertNotRegex(helper,r'(?i)(\$script:|\$global:|\$env:|Invoke-|Start-|\.exe|\[IO\.|AutomationElement|Get-Process|Get-FinishFocus|Get-FinishThread|CaptureWindow)')
        self.assertEqual(sha(helper.rstrip().encode()),'2566af278fcc89f538e6e7d861c7163548608de50470e0c1c2839225dbaf748f')
        original=section(self.old,warm.FILTER,warm.SELECT)
        self.assertEqual(helper.count(original),1)
        restored=self.new.replace(helper,'').replace(warm.CALL,original+warm.SELECT)
        restored=restored.replace('$e = $pair.drop','$e = $drop[0]').replace('    Initialize-H2ImageMemory\n','')
        self.assertEqual(restored,self.old)

    def test_request_and_buttons(self):
        script=compare_script(self.old,self.new)
        self.assertNotRegex(script.decode('utf-8-sig'),r'Get-Process|Get-OrcaScreenshot |CaptureWindow|AutomationElement|Invoke-Orca')
        result=self.runner.run_ps(script,[])
        self.assertEqual(result.returncode,0,result.stderr.decode(errors='replace'))
        self.assertFalse(result.stderr)
        report=parse(result.stdout)
        self.assertEqual(report['requests'],10)
        self.assertEqual(report['accepted'],6)
        self.assertEqual(report['rejected'],25)
        self.assertEqual(report['calls'],31)
        self.assertFalse(report['dispatch_allowed'])

    def test_no_target_only(self):
        hello=b'{"tool":"handshake","requestId":1}\n'
        denied=b'{"tool":"get_app_state","requestId":2}\n'
        proc=self.runner.run_ps(self.new.encode('utf-8-sig'),['-Serve'],hello+denied+hello,EX030_PROBE_ONLY='1')
        self.assertEqual(proc.returncode,0,proc.stderr)
        self.assertFalse(proc.stderr)
        ready,response,blocked,replay=proc.stdout.splitlines(keepends=True)
        self.assertEqual(parse(ready),{'ready':True})
        self.assertEqual(sha(response),HELLO_SHA)
        self.assertEqual(parse(blocked),dict(ok=False,requestId=2,error='未核准 H2 动作'))
        self.assertEqual(parse(replay),dict(ok=False,requestId=1,error='H2 帧重复、乱序或已封闭'))
        for extra in (dict(EX030_PROBE_ONLY='1',EX030_TARGET_PID='15'),dict(EX030_H2='unified')):
            bad=self.runner.run_ps(self.new.encode('utf-8-sig'),['-Serve'],hello,**extra)
            self.assertNotEqual(bad.returncode,0)
            self.assertNotIn(b'"ready":true',bad.stdout)

    def test_bad_selftest(self):
        for text in (self.new.replace('$request.format -cne \'png\' -or $null -ne $request.maxScale',
                                     '$request.format -cne \'invalid\' -or $null -ne $request.maxScale'),
                     self.new.replace('ReferenceEquals($pair.cancel,$cancel)','ReferenceEquals($pair.cancel,$drop)')):
            self.assertNotEqual(text,self.new)
            proc=self.runner.run_ps(text.encode('utf-8-sig'),['-Serve'],EX030_PROBE_ONLY='1')
            self.assertNotEqual(proc.returncode,0)
            self.assertIn('首图请求或按钮内存自检失败'.encode(),proc.stderr)
            self.assertFalse(proc.stdout)

    def test_candidate_cost_evidence(self):
        record=parse(pinned(warm.EVIDENCE/'timings.json','464af11c8be41407ff66e317b09ffccf670892f9b5412f19cafb542f1d608ea7'))
        scripts=cost.scripts()
        self.assertEqual([sha(scripts[arm]) for arm in (False,True)],record['scripts'])
        self.assertEqual(record['scope'],'warm-fields-only')
        self.assertFalse(record['dispatch_allowed'])
        self.assertEqual(record['medians'],cost.summary(record['rows']))
        self.assertEqual([record['medians'][k]['total'] for k in ('bound','candidate')],[134161.5,4378.5])
        with self.assertRaises(ValueError):
            cost.summary(record['rows'][:-1])

    def test_current_binding(self):
        import h2_live_gate as gate
        import h2_live_owner as owner
        import review_h2 as review
        for module in (gate,owner,review):
            self.assertEqual(module.RUNTIME_PIN,warm.RUNTIME_PIN)
        self.assertEqual(owner.DEST,warm.DEST)
        self.assertEqual(review.DEST,warm.DEST)
        with self.assertRaises(ValueError):
            gate.pins()

    def test_recipe_drift(self):
        for key in (warm.FILTER,warm.START,warm.ANCHOR):
            with self.subTest(key=key),self.assertRaises(ValueError):
                warm.render(self.old.replace(key,'').encode('utf-8-sig'))
        with self.assertRaises(ValueError):
            warm.render(self.new.encode('utf-8-sig'))
