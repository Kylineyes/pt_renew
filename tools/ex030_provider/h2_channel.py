"""EX-030 H2 单运行时线协议。生成候选，不签发计划，不启动宿主。"""
from dataclasses import asdict, dataclass
import json
import re

from build import replace_once
from chain_build import ROUTE
from guest_runtime import need
from p2_build import HERE, CHAIN, LATE, content
from p2_port import arguments
from transition_build import LATE_EXE, LATE_SHA


@dataclass(frozen=True)
class Frame:
    label: str
    role: str
    tool: str = 'get_app_state'
    image: bool = False
    argument: str = ''
    path: str = ''

    @property
    def method(self):
        return 'computer.'+{'handshake':'capabilities','get_app_state':'getAppState','set_value':'setValue',
                            'press_key':'pressKey','click':'click'}[self.tool]


MOVE = 'QApplication.moveTrackDialog.'
DISCARD = 'QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton'
PANEL = 'QApplication.finishControl.QPushButton'


def sequence():
    yield Frame('hello','none','handshake')
    for action,phase,n in ROUTE:
        role = 'main' if n<8 else 'move'
        yield Frame(phase,role)
        if action=='select':
            yield Frame(action,role,'click')
        elif action=='commit':
            yield Frame(action,role,'click',argument='移动',path=MOVE+'QDialogButtonBox.QPushButton')
        elif action in ('set-x','set-y'):
            yield Frame(action+'-key',role,'set_value',argument='20' if action=='set-x' else '15',
                        path=MOVE+'moveDelta'+action[-1].upper())
        else:
            need(action in ('m','t','tab'),'未知移动动作')
            yield Frame(action+'-key',role,'press_key',argument=action)
    yield Frame('before-image','business',image=True)
    yield Frame('authorize','business')
    yield Frame('after-image','business',image=True)
    yield Frame('business','business')
    yield Frame('discard-original','business','click',argument='放弃更改',path=DISCARD)
    yield Frame('control-image','panel',image=True)
    yield Frame('control','panel')
    yield Frame('finish','panel','click',argument='正常收尾',path=PANEL)
    yield Frame('exit-image','exit',image=True)
    yield Frame('exit','exit')
    yield Frame('discard-exit','exit','click',argument='放弃更改',path=DISCARD)


FRAMES = tuple(sequence())
need(len(FRAMES)==len(set(f.label for f in FRAMES))==26,'H2 帧数量或标签冲突')
TABLE = json.dumps([dict(asdict(f),method=f.method) for f in FRAMES],ensure_ascii=False,separators=(',',':'))
IMAGES = {n:f.label for n,f in enumerate(FRAMES,1) if f.image}


def cli_args(n,pid,hwnd,xy=None):
    need(type(n) is int and 2<=n<=len(FRAMES) and type(pid) is int and 0<pid<10**9 and
         type(hwnd) is int and 0<hwnd<2**53,'非法 H2 帧、进程或窗口')
    step = FRAMES[n-1]
    need((xy is not None)==(step.tool in ('click','set_value')),'本帧有没有元素参数与动作不符')
    action = None if step.tool=='get_app_state' else step.label.removesuffix('-key')
    if xy is not None:
        need(len(xy)==2 and type(xy[0]) is int and 0<xy[0]<2**53 and
             (xy[1]==step.argument if step.tool=='set_value' else type(xy[1]) is int and 0<xy[1]<2**53),
             '索引、坐标或值不符')
    return arguments(action,pid,hwnd,xy,image=step.image)


def source(name):
    return (HERE/name).read_text('utf-8')


def section(text,start,end):
    lo = text.index(start)
    return text[lo:text.index(end,lo+len(start))]


def typescript(part):
    return 'const h2Frames = '+TABLE+'\n'+r'''
function h2Integer(v: unknown): v is number { return Number.isSafeInteger(v) && Number(v)>0 }
function h2Mode(): boolean {
  const env = process.env
  return env.EX030_H2 === 'unified' && /^[1-9]\d{0,8}$/.test(env.EX030_TARGET_PID ?? '') &&
    /^[1-9]\d{15,18}$/.test(env.EX030_TARGET_BIRTH ?? '') && !env.EX030_PROBE_ONLY &&
    !env.EX030_CHAIN && !env.EX030_DISCARD && !env.EX030_KEYS && !env.EX030_SELECT && !env.EX030_COMMIT
}
'''+source('h2-'+part+'.ts')


def move_provider(chain):
    # 只取原七步专用方法。不得引入旧通用入口的恢复、回落、粘贴等动作。
    native = section(chain,'public static class Ex030Foreground {',"\n'@")
    capture = section(chain,'function New-OrcaSnapshot(', '\nfunction ')
    tree = section(chain,'function Read-CalibrationTree(', 'function Invoke-OrcaOperation(')
    tree = replace_once(tree,'$script:nextFrame = 1\n','')
    keys = section(chain,'function Send-OrcaKey(', '\nfunction ')
    mouse = section(chain,'function Send-OrcaMouseClick(', '\nfunction ')
    route = section(chain,'        if ($n -eq 2) { $script:chainMain', '    if ($reply.ok -ne $true -or $script:nextFrame')
    read = section(chain,'    if ($Operation.tool -eq "get_app_state") {\n        if ($Operation.requestId -ne 2',
                   '    $process = Find-OrcaProcess')
    parts = [capture,keys,mouse,tree,'''function Invoke-ChainRead($Operation) {
    Assert-CalibrationRequest $Operation $false
    $screenshotRequest = $null
'''+read+'''    throw '移动阶段仅允许本帧独立无图整树'
}
function Invoke-H2Move($Operation,$n) {
'''+route.rstrip().removesuffix('}').rstrip()+'''
    $reply
}
''']
    move = '\n'.join(parts)
    native = native.replace('Ex030Node','H2MoveNode').replace('Ex030KeyGuard','H2MoveGuard')
    for old,new in [('Ex030Node','H2MoveNode'),('Ex030KeyGuard','H2MoveGuard'),('New-OrcaSnapshot','New-H2MoveSnapshot'),
                    ('Read-CalibrationTree','Read-H2MoveTree'),('Send-OrcaKey','Send-H2Key'),
                    ('Send-OrcaMouseClick','Send-H2MouseClick'),("$env:EX030_CHAIN -cne 'move-seven'","$env:EX030_H2 -cne 'unified'")]:
        need(move.count(old)>=(1 if old=='Ex030Node' else 2),'移动专用派生点改变：'+old)
        move = move.replace(old,new)
    move = replace_once(move,'if ($RestoreWindow) { [void](Restore-OrcaWindow $handle $root) }',
                        "if ($RestoreWindow -or $null -ne $ScreenshotRequest) { throw '移动帧禁止还原和取图' }")
    return native,move


def provider(chain,late,exe,sha):
    # 复用实际校准过的窗口读取、按钮回执和时间守卫，不拼接两套循环或伪造局部 requestId。
    late = replace_once(late,str(LATE_EXE),str(exe))
    late = replace_once(late,LATE_SHA,sha)
    late = replace_once(late,'场景：P2 / 阶段：verified','场景：H2 / 阶段：verified')
    mode = section(late,'$script:transitionLive =','function Get-CalibrationHandshake')
    late = replace_once(late,mode,'$script:transitionLive = $false\n')
    late = replace_once(late,'$script:discardFrame = 1\n','')
    late = replace_once(late,section(late,'$script:transitionPhases =','$script:transitionStage ='),'')
    late = replace_once(late,section(late,'function Read-TransitionGuard(', 'function Get-FinishWindowContract'),'')
    entry = section(late,'function Invoke-OrcaOperation(', 'function Get-ContinuationRect(')
    body = section(entry,'        if ($n -eq 2) { $script:timing', '    if (!$reply.ok -or $script:discardFrame')
    body = replace_once(body,'        $g = Read-TransitionGuard $Operation $n $click\n','')
    body = body.rstrip().removesuffix('}').rstrip()
    late = replace_once(late,entry,'function Invoke-H2Late($Operation,$n,$g) {\n'+body+'\n    $reply\n}\n\n')
    # 旧转场的 2..12 对应全局 16..26。只改帧谓词，不触碰时钟、元素索引或真实原帧。
    for old,new in [('6,9,12','20,23,26'),('2,4,7,10','16,18,21,24'),('5,8,11','19,22,25')]:
        need(late.count('@('+old+')')==(2 if old=='6,9,12' else 1),'旧帧集合变化')
        late = late.replace('@('+old+')','@('+new+')')
    late = re.sub(r'(\$n -(?:lt|eq|ge) )(2|6|7|9|10)\b',lambda m:m[1]+str(int(m[2])+14),late)
    late = replace_once(late,'    $null = [Ex030Node]::NewRequest()',
                        '    $null = [H2MoveNode]::NewRequest()\n    $null = [Ex030Node]::NewRequest()')
    late = replace_once(late,'if ($RestoreWindow) { [void](Restore-OrcaWindow $handle $root) }',
                        "if ($RestoreWindow) { throw 'H2 禁止还原' }")
    # 两组 C# 放入同一编译单元，避免 Windows PowerShell 两次注册同名匿名类型。
    native,move = move_provider(chain)
    late = replace_once(late,'public static class TransitionRead {',native+'\npublic static class TransitionRead {')
    block = move+'\n'+replace_once(source('h2-channel.ps1'),'@H2_STEPS@',TABLE)
    late = replace_once(late,'function Invoke-OrcaServeLoop {',block+'\nfunction Invoke-OrcaServeLoop {')
    late = replace_once(late,'            $response = [pscustomobject]@{ ok = $false; error = [string]$_.Exception.Message }',
                        '            $script:h2Next = -1\n            $response = [pscustomobject]@{ ok = $false; error = [string]$_.Exception.Message }')
    need(late.count('function Invoke-OrcaOperation(')==1 and '$script:discardFrame' not in late and
         '$script:nextFrame' not in late and 'move-seven' not in late,'仍有旧入口或混合模式')
    return late.encode('utf-8-sig')
