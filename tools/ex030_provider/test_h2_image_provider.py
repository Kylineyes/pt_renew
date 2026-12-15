"""提供方启动环境对照。仅将临时副本限制为无目标握手，握手 EOF 后测内存样本。"""
from pathlib import Path
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from build import replace_once
from h2_candidate import parse, pinned, read, require, sha
from h2_channel import section
from h2_dual import HZ
from h2_ownership import claim
from h2_runtime import DEST, RUNTIME_PIN
from test_h2_image_memory import memory_script, summarize
from test_h2_image_tail import ROOT
import test_h2_runtime


def render(warm,*,move=False):
    manifest=parse(pinned(DEST/'manifest.json',RUNTIME_PIN))
    code=pinned(DEST/'runtime.ps1',manifest['script']).decode('utf-8-sig')
    pure=memory_script().decode('utf-8-sig')
    select=section(pure,'function Select-MemoryPair','\n}')+'\n}'
    sample=section(pure,'$operation=[pscustomobject]','\n$bitmap=')
    # 预热使用合成合同；不能写 transitionStage、根、焦点、快照或任何动作许可。
    start=select+'''\nfunction Measure-LocalOnly([bool]$Warm,[bool]$Prepare) {
    if ($env:EX030_PROBE_ONLY -cne '1' -or $script:h2Dispatch -or $script:transitionLive -or
        $script:h2Windows.Count -or $script:h2Snapshots.Count -or $script:transitionRoots.Count -or
        $script:transitionStage -or $script:lastRead -or $script:transitionSnapshots.Count) { throw '非空查询环境' }
'''+sample+'''
    $contract=@{button=$button}
    $bitmap=[System.Drawing.Bitmap]::new(383,158,[System.Drawing.Imaging.PixelFormat]::Format32bppRgb)
    try {
        $bitmap.SetPixel(1,1,[System.Drawing.Color]::Blue)
        $frame=New-OrcaFrame 0 0 383 158
        $hz=[Diagnostics.Stopwatch]::Frequency
        if ($Prepare) {
            $t=[Diagnostics.Stopwatch]::GetTimestamp()
            if ($Warm) {
                $null=Get-OrcaScreenshotRequest $operation
                $null=Encode-ContinuationPng $bitmap $frame
                $null=Select-MemoryPair $sample $contract
            }
            $script:memoryCost=[Diagnostics.Stopwatch]::GetTimestamp()-$t
            return
        }
        $t=0
'''
    tail=pure[pure.index('    $a=[Diagnostics.Stopwatch]::GetTimestamp()'):]
    tail=replace_once(tail,'$sample (Get-FinishWindowContract)','$sample $contract')
    tail=replace_once(tail,'prepare=$a-$t','prepare=$script:memoryCost')
    flag='$true' if warm else '$false'
    block=start+tail+'}\n'
    require(all(k not in block for k in ('Get-FinishThread','Get-FinishFocus','Get-Process','AutomationElement',
            'Get-OrcaScreenshot ','Invoke-','[OrcaDesktopWin32]','[IO.File]')),'内存片段带外部调用')
    code=replace_once(code,'function Invoke-OrcaServeLoop {',block+'function Invoke-OrcaServeLoop {')
    anchor='    Invoke-OrcaServeLoop\n'
    code=replace_once(code,anchor,'    Measure-LocalOnly '+flag+' $true\n'+anchor+
                      '    if ($script:h2Next -ne 2) { throw \'不是唯一握手\' }\n    Measure-LocalOnly '+flag+' $false\n')
    if move:
        # 两臂在握手后均先做与第 15 帧相同的纯对象筛选；不能调用移动或使用真实树。
        snippet=section(code,"    $path = 'QApplication.moveTrackDialog.QDialogButtonBox.QPushButton'",
                        '    if ($buttons.Count -ne 2 -or $move.Count')
        require(snippet.count('Where-Object')==3 and len(snippet.splitlines())==4,'移动筛选片段有变化')
        block='''function Test-PriorFilter {
    $id='QApplication.moveTrackDialog.QDialogButtonBox.QPushButton'
    $s=[pscustomobject]@{elements=@(
        [pscustomobject]@{name='移动';automationId=$id},
        [pscustomobject]@{name='取消';automationId=$id}
    )}
'''+snippet+'''    if ($move.Count -ne 1 -or $cancel.Count -ne 1) { throw '内存筛选失败' }
}
Test-PriorFilter
'''
        code=replace_once(code,anchor,anchor+block)
    return code.encode('utf-8-sig')


def run(*,move=False):
    # 只用现有核验端的隔离临时目录与 -Serve 参数，不在任何包内编辑或创建现场槽。
    harness=test_h2_runtime.Runtime()
    scripts={warm:render(warm,move=move) for warm in (True,False)}
    rows=[]
    handshakes=set()
    for warm in [False,True,True,False]*3:
        proc=harness.run_ps(scripts[warm],['-Serve'],b'{"tool":"handshake","requestId":1}\n',EX030_PROBE_ONLY='1')
        require(proc.returncode==0 and not proc.stderr,proc.stderr.decode(errors='replace')[:1300])
        ready,hello,timing=proc.stdout.splitlines()
        reply=parse(hello)
        caps=reply['capabilities']['supports']
        require(parse(ready)=={'ready':True} and reply['ok'] is True and reply['requestId']==1 and
                not any(caps['actions'].values()) and caps['observation']['screenshot'] is False,'握手能力不符')
        handshakes.add(sha(hello))
        item=parse(timing)
        require(item['hz']==HZ and item['warm'] is warm and item['total']==sum(item[k] for k in ('request','png','select'))
                and item['total']>0,'内存计时异常')
        rows.append(item)
    require(len(handshakes)==1,'握手响应漂移')
    return dict(scope='prior-filter-only' if move else 'provider-memory-only',dispatch_allowed=False,hello=handshakes.pop(),
                scripts=[sha(scripts[arm]) for arm in (False,True)],rows=rows,medians=summarize(rows))


if __name__=='__main__':
    require(sys.argv[1:] in ([],['--prior-filter']),'未知对照项')
    move=bool(sys.argv[1:])
    dest=ROOT/('prior.json' if move else 'provider.json')
    require(not dest.exists(),'不覆盖原提供方对照')
    result=run(move=move)
    claim(dest,result)
    print(result['medians'],sha(read(dest)))
