# 在纯对象进程内比较整段 Assert-FinishSnap；只用本地桩记录检查顺序，不构造原生窗口。
function Get-FinishFocus($target,$contract,$allowDrop) {
    $script:sequence += "F$allowDrop"
    $focus=[pscustomobject]@{Current=@{Name=$script:focused};Id=$script:runtime}
    $focus | Add-Member -MemberType ScriptMethod -Name GetRuntimeId -Value {return ,$this.Id}
    $focus
}
function Get-FinishThread($target,$h) { $script:sequence += 'T'; 1 }
function Assert-CalibrationProcess($target) { $script:sequence += 'P' }
function Assert-FinishControl($s) { $script:sequence += 'C'; $s.elements[1] }
function New-Sample {
    $script:sequence=''
    $script:transitionRoots=@{}
    $script:transitionStage='business'
    $script:focused='取消'
    $script:runtime=[int[]]@(1,2)
    $contract=Get-FinishWindowContract
    $root=[pscustomobject]@{index=0;name=$contract.title;className=$contract.class;automationId=$contract.root;
        isDisabled=$false;nativeWindowHandle=101;runtimeId=[int[]]@(1,1)}
    $cancel=[pscustomobject]@{className='QPushButton';name='取消';automationId=$contract.button;
        isDisabled=$false;runtimeId=[int[]]@(1,2);actions=@('Invoke')}
    $drop=[pscustomobject]@{className='QPushButton';name='放弃更改';automationId=$contract.button;
        isDisabled=$false;runtimeId=[int[]]@(1,3);actions=@('Invoke')}
    [pscustomobject]@{snapshotId='model';app=@{pid=100};windowId=101;windowTitle=$contract.title;
        truncation=@{truncated=$false;maxDepthReached=$false};elements=@($root,$cancel,$drop);
        screenshotBase64='model';screenshotFormat='png';screenshotScale=1;screenshotError=$null;
        screenshotWidth=383;screenshotHeight=158;windowBounds=@{width=383;height=158}}
}
function Compare-One($fn,$case) {
    $s=New-Sample
    $cancel=$s.elements[1]; $drop=$s.elements[2]
    $prior=$null; $issued=$null; $image=$true
    switch ($case) {
        'normal' {}
        'reverse' { $s.elements=@($s.elements[0],$drop,$cancel) }
        'exit' { $script:transitionStage='exit' }
        'post-cancel' { $prior=$cancel; $issued=$drop }
        'post-drop' { $prior=$cancel; $issued=$drop; $script:focused=$drop.name; $script:runtime=$drop.runtimeId }
        'control' {
            $script:transitionStage='control'; $contract=Get-FinishWindowContract
            $s.elements[0].name=$s.windowTitle=$contract.title
            $s.elements[0].className=$contract.class; $s.elements[0].automationId=$contract.root
        }
        'missing-cancel' { $s.elements=@($s.elements[0],$drop) }
        'missing-drop' { $s.elements=@($s.elements[0],$cancel) }
        'duplicate-cancel' { $s.elements+=$cancel }
        'duplicate-drop' { $s.elements+=$drop }
        'cancel-name' { $cancel.name='取消 ' }
        'drop-name' { $drop.name='放弃' }
        'cancel-id' { $cancel.automationId='other' }
        'drop-id' { $drop.automationId='other' }
        'cancel-class' { $cancel.className='qpushbutton' }
        'drop-class' { $drop.className='QLabel' }
        'cancel-disabled' { $cancel.isDisabled=$true }
        'drop-disabled' { $drop.isDisabled=$true }
        'cancel-runtime' { $cancel.runtimeId=$null }
        'drop-runtime' { $drop.runtimeId=$null }
        'equal-runtime' { $drop.runtimeId=$cancel.runtimeId }
        'missing-invoke' { $drop.actions=@('invoke') }
        'focus' { $script:runtime=$drop.runtimeId }
        'prior' { $prior=$drop; $issued=$cancel }
        'wrong-issued' { $prior=$cancel; $issued=$cancel; $script:focused=$drop.name; $script:runtime=$drop.runtimeId }
        'root' { $script:transitionRoots.business=[int[]]@(2,1) }
        'truncated' { $s.truncation.truncated=$true }
        'size' { $s.screenshotWidth++ }
        'format' { $s.screenshotFormat='jpeg' }
        'scale' { $s.screenshotScale=2 }
        'unexpected-image' { $image=$false }
        default { throw '未知对照' }
    }
    $reason=''
    try {
        $out=@(& $fn $s @{Id=100} ([IntPtr]101) $image $prior $issued)
        if ($out.Count) { throw '断言泄漏流水线输出' }
    } catch { $reason=$_.Exception.Message }
    [pscustomobject]@{reason=$reason;sequence=$script:sequence;roots=$script:transitionRoots}
}
$ok=@('normal','reverse','exit','post-cancel','post-drop','control')
$bad=@('missing-cancel','missing-drop','duplicate-cancel','duplicate-drop','cancel-name','drop-name','cancel-id',
       'drop-id','cancel-class','drop-class','cancel-disabled','drop-disabled','cancel-runtime','drop-runtime',
       'equal-runtime','missing-invoke','focus','prior','wrong-issued','root','truncated','size','format','scale','unexpected-image')
$cases=$ok+$bad
$before=foreach ($case in $cases) { Compare-One Assert-OldSnap $case }
$requests=@(@{},@{screenshotFormat='jpeg'},@{screenshotFormat='png'},@{screenshotScale=0},@{screenshotScale=0.5},
            @{screenshotMaxEdge=1000},@{screenshotMaxEdge=-1},@{screenshotScale=[double]::PositiveInfinity},
            @{screenshotScale='1'},@{screenshotFormat='jpeg';screenshotMaxEdge=300;screenshotScale=2})
$fields=foreach ($req in $requests) { Get-OrcaScreenshotRequest ([pscustomobject]$req) | ConvertTo-Json -Compress }
$script:sequence=''; $script:transitionStage=$null; $script:transitionRoots=@{}
if (@(Initialize-H2ImageMemory).Count -or $script:sequence -or $script:transitionRoots.Count -or $script:transitionStage) {
    throw '预热触发了额外操作或污染现场状态'
}
for ($i=0;$i -lt $requests.Count;$i++) {
    $req=Get-OrcaScreenshotRequest ([pscustomobject]$requests[$i])
    if (($req | ConvertTo-Json -Compress) -cne $fields[$i]) { throw '请求解析变化' }
}
for ($i=0;$i -lt $cases.Count;$i++) {
    $case=$cases[$i]; $a=$before[$i]; $b=Compare-One Assert-NewSnap $case
    if (($a | ConvertTo-Json -Depth 8 -Compress) -cne ($b | ConvertTo-Json -Depth 8 -Compress) -or
        ($case -in $ok) -ne (!$b.reason) -or ($case -in $ok -and $b.sequence -cnotmatch '^C?F(True|False)TP$')) {
        throw "断言结果或后验检查变化：$case / $($a.reason) / $($b.reason) / $($b.sequence)"
    }
}
@{requests=$requests.Count;accepted=$ok.Count;rejected=$bad.Count;calls=$cases.Count;dispatch_allowed=$false} | ConvertTo-Json -Compress
