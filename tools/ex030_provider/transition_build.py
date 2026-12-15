"""生成 EX-030 转场专用桥、三阶段独立读取器和宿主；不启动目标、不签发许可。"""
from build import ROOT,replace_once
from continuation_build import image_bridge_content,shell_targets
from discard_sample import host_source
from finish_build import guarded_image_script,guarded_shell_reader
from guest_runtime import need
from read_build import HERE

EXE = ROOT/'build/ex030-p2-transition/discard.exe'
SHA = '405f928c5c33be16c090a55c7197252d8d73b767d477218fd4e71b99677fbe37'


LATE_EXE = ROOT/'build/ex030-p2-late-control/discard.exe'
LATE_SHA = 'e82d36224cdff3db4127681f88ec0c58053b25702850f96e2aa089f03cca0034'


def transition_reader(*,late=False):
    if late:
        return guarded_shell_reader(LATE_EXE,LATE_SHA,mode='transition')
    need(SHA != '0'*64,'转场探针摘要尚未核定')
    return guarded_shell_reader(EXE,SHA,mode='transition')


def transition_host_source(dest):
    return replace_once(host_source(dest).decode('ascii'),"ValidateSet('business','exit')",
                        "ValidateSet('business','control','exit')").encode('ascii')


def transition_targets(dest,*,late=False):
    if late:
        return shell_targets(dest,LATE_SHA,transition_reader(late=True),host_factory=transition_host_source)
    return shell_targets(dest,SHA,transition_reader(),host_factory=transition_host_source)


def transition_script(*,late=False):
    exe,sha = (LATE_EXE,LATE_SHA) if late else (EXE,SHA)
    text = guarded_image_script(exe,sha,mode='transition').decode('utf-8-sig')
    finish = (HERE/'finish.ps1').read_text('utf-8')
    contract = finish[finish.index('function Assert-FinishControl'):finish.index('function Assert-FinishSnap')].rstrip()
    text = replace_once(text,'# @CONTROL_CONTRACT@',contract)
    text = replace_once(text,'''    $windowFrame = if ($null -ne $ScreenshotRequest) { Get-ContinuationRect $handle } else { Get-OrcaWindowFrame $handle $root }''',
                        '''    $windowFrame = Get-ContinuationRect $handle''')
    text = replace_once(text,"        !$root.Current.IsEnabled -or $root.Current.IsOffscreen) { throw '原点击根失效' }",
                        '''        $root.Current.Name -cne $contract.title -or !$root.Current.IsEnabled -or $root.Current.IsOffscreen -or
        !(Test-OrcaSameRuntimeId $root.GetRuntimeId() $s.elements[0].runtimeId)) { throw '原点击根失效' }''')
    return text.encode('utf-8-sig')


def managed_read(text):
    # 首次请求的分段时间只用于诊断，不能供动作授权或改变原时限。
    marker = 'public static class Ex030KeyGuard {'
    text = replace_once(text,marker,(HERE/'TransitionRead.cs').read_text('utf-8')+'\n'+marker)
    start = text.index('function Read-CalibrationTree(')
    end = text.index('# 四张原图',start)
    text = replace_once(text,text[start:end],'''function Read-CalibrationTree($target, [IntPtr]$handle, $root, $frame) {
    if ($null -eq $frame) { throw '校准矩形为空' }
    $contract = Get-FinishWindowContract
    $tree = [TransitionRead]::Tree($root,$target.Id,$handle,$contract.root,$contract.class,
                                 $MaxDepth,$MaxNodes,$frame.x,$frame.y)
    Assert-CalibrationProcess $target
    [TransitionRead]::Root($root,$target.Id,$handle,$contract.root,$contract.class)
    if ($tree.truncation.truncated -or (Resolve-OrcaTargetWindow $target $handle.ToInt64() $null) -ne $handle) {
        throw '树截断或窗口改变'
    }
    $tree
}

''')
    start = text.index('function Get-FinishUiaFocus')
    end = text.index('function Assert-FinishControl',start)
    text = replace_once(text,text[start:end],'''function Get-FinishFocus($target,$contract,[bool]$allowDrop=$false) {
    [TransitionRead]::Focus($target.Id,$contract.focus,$allowDrop,$contract.button)
}

''')
    text = replace_once(text,'    Initialize-TransitionMemory\n', '''    foreach ($entry in @('Root','Focus','Tree','Matches')) {
        [Runtime.CompilerServices.RuntimeHelpers]::PrepareMethod([TransitionRead].GetMethod($entry).MethodHandle)
    }
    Initialize-TransitionMemory
''')
    # 只在首图内计时；最后一项在完整验证之后写入，不替代侧车实际收发时间。
    points = ['        $g = Read-TransitionGuard $Operation $n $click',
              '            $thread = Get-FinishThread $target $handle',
              '            $request = if ($image) { Get-OrcaScreenshotRequest $Operation } else { $null }',
              '    $tree = Read-CalibrationTree $process $handle $walkRoot $windowFrame',
              '    $screenshot = Get-OrcaScreenshot $ScreenshotRequest $windowFrame $handle $process',
              '            Assert-FinishSnap $snapshot $target $handle $image']
    for i,point in enumerate(points):
        indent = point[:len(point)-len(point.lstrip())]
        text = replace_once(text,point,indent+'if ($script:timing) { $script:timing['+str(i)+
                            '] = [Diagnostics.Stopwatch]::GetTimestamp() }\n'+point)
    text = replace_once(text,'        $click = $n -in @(6,9,12)', '''        if ($n -eq 2) { $script:timing = [long[]]::new(7) }
        $click = $n -in @(6,9,12)''')
    text = replace_once(text,'        $script:transitionSnapshots[$id] = $true','''        $script:transitionSnapshots[$id] = $true
        if ($n -eq 2) {
            $script:timing[6] = [Diagnostics.Stopwatch]::GetTimestamp()
            $path = [IO.Path]::Combine($env:EX030_ROOT,'trace','first-read.qpc')
            $file = [IO.File]::Open($path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
            try {
                $bytes = [Text.Encoding]::ASCII.GetBytes(($script:timing -join ','))
                $file.Write($bytes,0,$bytes.Length)
            } finally { $file.Dispose() }
            $script:timing = $null
        }''')
    return text


def late_provider(script):
    # 旧批生成内容必须逐字节可回放。仅新批允许 2–6 帧严格为零，第 7 帧首次绑定。
    text = script.decode('utf-8-sig')
    text = replace_once(text,'-or $g.$k -le 0)',
                        "-or $(if ($k -ceq 'control' -and $n -lt 7) { $g.$k -ne 0 } else { $g.$k -le 0 }))")
    text = replace_once(text,'        if ($n -eq 2) {\n            $script:transitionMain = $main', '''        if ($n -eq 7) {
            if ($script:transitionControl -ne [IntPtr]::Zero -or $control -ne $h -or $h -eq $script:transitionFirst) {
                throw '首次控制窗身份不符'
            }
            $script:transitionControl = $control
        }
        if ($n -eq 2) {
            $script:transitionMain = $main''')
    text = replace_once(text,'if (stage<0 || stage>2 || main==control',
                        'if ((stage==0)!=(control==IntPtr.Zero) || stage<0 || stage>2 || main==control')
    for expr in ('!Bound(control,pid,thread)','GetAncestor(control,2)!=control',
                 'GetWindow(control,4)!=IntPtr.Zero','IsWindowEnabled(control)==modal'):
        text = replace_once(text,expr,'(stage!=0 && '+expr+')')
    return text.encode('utf-8-sig')


def late_channel(changes):
    channel, = [p for p in changes if p.endswith('/desktop-script-serve-channel.ts')]
    code = replace_once(changes[channel],'guard.control <= 0', '(n < 7 ? guard.control !== 0 : guard.control <= 0)')
    code = replace_once(code,'guard.control !== transitionControl',
                        '(n === 7 ? transitionControl !== 0 : guard.control !== transitionControl)')
    code = replace_once(code,'n < 10 ? hwnd !== transitionControl :',
                        'n < 10 ? hwnd !== guard.control || hwnd === transitionFirst :')
    changes[channel] = replace_once(code,'    if (n === 10) transitionExit = hwnd',
                                    '    if (n === 7) transitionControl = hwnd\n    if (n === 10) transitionExit = hwnd')


def transition_content(clock,src,*,warm=False,managed=False,late=False):
    script = transition_script(late=late)
    if warm:
        start = '    Invoke-OrcaServeLoop\n'
        memory = (HERE/'transition-warm.ps1').read_text('utf-8')
        text = replace_once(script.decode('utf-8-sig'),start,memory+start)
        script = (managed_read(text) if managed else text).encode('utf-8-sig')
    if late:
        script = late_provider(script)  # 先生成实际提供方，再将其摘要绑定到侧车。
    script,changes,src = image_bridge_content(clock,src,script,mode='transition')
    src = replace_once(src,"!/^[1-9][0-9]*$/.test(argv[7])",
                       "(!/^[1-9][0-9]*$/.test(argv[7]) || !Number.isSafeInteger(Number(argv[7])))")
    src = replace_once(src,"/^[1-9][0-9]*$/.test(argv[12]) &&",
                       "/^[1-9][0-9]*$/.test(argv[12]) && Number.isSafeInteger(Number(argv[12])) &&")
    src = replace_once(src,"  throw new Error('不是限定的首次选线或键盘参数')",
                       "  throw new Error('不是限定的转场整树读取或元素单击')")
    if late:
        late_channel(changes)
    return script,changes,src
