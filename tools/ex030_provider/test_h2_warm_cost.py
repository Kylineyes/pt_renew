"""只测原包与独立预热候选的纯字段和筛选成本。临时脚本仅在无目标握手 EOF 后计算。"""
from pathlib import Path
from statistics import median
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from build import replace_once
from h2_candidate import parse, pinned, read, require, sha
from h2_channel import section
from h2_dual import HZ
from h2_ownership import claim
from p2_check import HELLO_SHA
from test_h2_image_provider import render as prior_script
import test_h2_runtime
import test_h2_warm_build as warm

ORDER=[False,True,True,False]*4


def instrument(script,candidate):
    text=script.decode('utf-8-sig')
    prior=prior_script(False,move=True).decode('utf-8-sig')
    move=section(prior,'function Test-PriorFilter','    if ($script:h2Next -ne 2)')
    sample=section(prior,'$operation=[pscustomobject]','    $bitmap=[System.Drawing.Bitmap]')
    # 原包只抽取未预热的同一谓词；新包直接调用候选共享函数，不另外预热。
    selector='' if candidate else ('function Select-H2DiscardPair($s,$contract) {\n'+
        section(text,warm.FILTER,warm.SELECT)+'    @{cancel=$cancel[0]; drop=$drop[0]}\n}\n')
    body=selector+'''function Measure-OnlyAfterEof {
    if ($env:EX030_PROBE_ONLY -cne '1' -or $script:h2Dispatch -or $script:transitionLive -or
        $script:h2Next -ne 2 -or $script:h2Windows.Count -or $script:h2Snapshots.Count -or
        $script:transitionStage -or $script:transitionRoots.Count -or $script:lastRead -or
        $script:transitionSnapshots.Count) { throw '非原始无目标握手状态' }
'''+move+sample+'''
    $hz=[Diagnostics.Stopwatch]::Frequency
    $a=[Diagnostics.Stopwatch]::GetTimestamp()
    $request=Get-OrcaScreenshotRequest $operation
    $b=[Diagnostics.Stopwatch]::GetTimestamp()
    $pair=Select-H2DiscardPair $sample $contract
    $c=[Diagnostics.Stopwatch]::GetTimestamp()
    if ($request.format -cne 'png' -or $null -ne $request.maxScale -or $null -ne $request.maxEdge -or
        ![object]::ReferenceEquals($pair.cancel,$sample.elements[2]) -or
        ![object]::ReferenceEquals($pair.drop,$sample.elements[3])) { throw '没有返回本次合成样本对象' }
    [Console]::Out.WriteLine((@{hz=$hz;prepare=$script:cost;request=$b-$a;select=$c-$b;total=$c-$a} |
        ConvertTo-Json -Compress))
}
Measure-OnlyAfterEof
'''
    require(all(k not in body for k in ('Get-OrcaScreenshot ','Get-FinishFocus','Get-FinishThread','Invoke-',
            'CaptureWindow','AutomationElement','Get-Process','[IO.File]','[OrcaDesktopWin32]')),'计时片段带有外部调用')
    prep='    Initialize-H2ImageMemory\n' if candidate else ''
    serve='    Invoke-OrcaServeLoop\n'
    before='    $script:cost=[Diagnostics.Stopwatch]::GetTimestamp()\n'
    after='    $script:cost=[Diagnostics.Stopwatch]::GetTimestamp()-$script:cost\n'
    return replace_once(text,prep+serve,before+prep+after+serve+body).encode('utf-8-sig')


def scripts():
    result={}
    for flag,dest,pin in [(False,warm.bound.DEST,warm.bound.RUNTIME_PIN),(True,warm.DEST,warm.PIN)]:
        info=parse(pinned(dest/'manifest.json',pin))
        result[flag]=instrument(pinned(dest/'runtime.ps1',info['script']),flag)
    return result


def summary(rows):
    require([r['candidate'] for r in rows]==ORDER and all(r['hz']==HZ and r['total']==r['request']+r['select']
            and min(r['prepare'],r['request'],r['select'])>=0 for r in rows),'对照数据或顺序变化')
    return {name:{key:median(r[key] for r in rows if r['candidate'] is flag)
            for key in ('prepare','request','select','total')} for name,flag in [('bound',False),('candidate',True)]}


if __name__=='__main__':
    out=warm.EVIDENCE/'timings.json'
    require(not out.exists(),'保留已测样本，不覆盖')
    warm.review()
    programs=scripts()
    harness=test_h2_runtime.Runtime()
    rows=[]
    for flag in ORDER:
        p=harness.run_ps(programs[flag],['-Serve'],b'{"tool":"handshake","requestId":1}\n',EX030_PROBE_ONLY='1')
        require(p.returncode==0 and not p.stderr,p.stderr.decode(errors='replace')[:1200])
        ready,hello,sample=p.stdout.splitlines(keepends=True)
        require(parse(ready)==dict(ready=True) and sha(hello)==HELLO_SHA,'不是唯一无目标握手')
        rows.append(dict(parse(sample),candidate=flag))
    record=dict(scope='warm-fields-only',dispatch_allowed=False,scripts=[sha(programs[k]) for k in (False,True)],
                rows=rows,medians=summary(rows))
    claim(out,record)
    print(record['medians'],sha(read(out)))
