"""生成 EX-030 转场专用桥、三阶段独立读取器和宿主；不启动目标、不签发许可。"""
from build import ROOT,replace_once
from continuation_build import image_bridge_content,shell_targets
from discard_sample import host_source
from finish_build import guarded_image_script,guarded_shell_reader
from guest_runtime import need
from read_build import HERE

EXE = ROOT/'build/ex030-p2-transition/discard.exe'
SHA = '405f928c5c33be16c090a55c7197252d8d73b767d477218fd4e71b99677fbe37'


def transition_reader():
    need(SHA != '0'*64,'转场探针摘要尚未核定')
    return guarded_shell_reader(EXE,SHA,mode='transition')


def transition_host_source(dest):
    return replace_once(host_source(dest).decode('ascii'),"ValidateSet('business','exit')",
                        "ValidateSet('business','control','exit')").encode('ascii')


def transition_targets(dest):
    return shell_targets(dest,SHA,transition_reader(),host_factory=transition_host_source)


def transition_script():
    text = guarded_image_script(EXE,SHA,mode='transition').decode('utf-8-sig')
    finish = (HERE/'finish.ps1').read_text('utf-8')
    contract = finish[finish.index('function Assert-FinishControl'):finish.index('function Assert-FinishSnap')].rstrip()
    text = replace_once(text,'# @CONTROL_CONTRACT@',contract)
    text = replace_once(text,'''    $windowFrame = if ($null -ne $ScreenshotRequest) { Get-ContinuationRect $handle } else { Get-OrcaWindowFrame $handle $root }''',
                        '''    $windowFrame = Get-ContinuationRect $handle''')
    text = replace_once(text,"        !$root.Current.IsEnabled -or $root.Current.IsOffscreen) { throw '原点击根失效' }",
                        '''        $root.Current.Name -cne $contract.title -or !$root.Current.IsEnabled -or $root.Current.IsOffscreen -or
        !(Test-OrcaSameRuntimeId $root.GetRuntimeId() $s.elements[0].runtimeId)) { throw '原点击根失效' }''')
    return text.encode('utf-8-sig')


def transition_content(clock,src,*,warm=False):
    script = transition_script()
    if warm:
        start = '    Invoke-OrcaServeLoop\n'
        memory = (HERE/'transition-warm.ps1').read_text('utf-8')
        script = replace_once(script.decode('utf-8-sig'),start,memory+start).encode('utf-8-sig')
    script,changes,src = image_bridge_content(clock,src,script,mode='transition')
    src = replace_once(src,"!/^[1-9][0-9]*$/.test(argv[7])",
                       "(!/^[1-9][0-9]*$/.test(argv[7]) || !Number.isSafeInteger(Number(argv[7])))")
    src = replace_once(src,"/^[1-9][0-9]*$/.test(argv[12]) &&",
                       "/^[1-9][0-9]*$/.test(argv[12]) && Number.isSafeInteger(Number(argv[12])) &&")
    src = replace_once(src,"  throw new Error('不是限定的首次选线或键盘参数')",
                       "  throw new Error('不是限定的转场整树读取或元素单击')")
    return script,changes,src
