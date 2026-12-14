"""独立 P2 续行桥：只生成原图/整树及原双放弃协议，不执行续行或输入。"""
from build import ROOT,replace_once
from discard_build import discard_content,discard_script
from discard_sample import holder_image,host_source
from guest_runtime import digest,need
from p2_reader import reader_source
from read_build import HERE

EXE = ROOT/'build/ex030-p2-continuation/discard.exe'
SHA = '39c27a8efd6794f65f2fa8909f9df609aeffa92931c76eff08e6cb7fe16295f6'


def shell_reader(exe,sha,*,stages='{"business","exit"}'):
    # 与 discard_sample.context_source('shell') 共用同一探针绑定与管道入口。
    text = reader_source(exe,sha,keys=True).decode('utf-8')
    for old,new in [('{"main","menu","x"}',stages),
                    ('class Reader {','public class Reader {'),('static int Main','public static int Main')]:
        text = replace_once(text,old,new)
    return text.encode('utf-8')


def continuation_reader():
    need(SHA != '0'*64,'续行探针摘要尚未核定')
    return shell_reader(EXE,SHA)


def continuation_targets(dest):
    return shell_targets(dest,SHA,continuation_reader())


def shell_targets(dest,sha,expected,*,host_factory=host_source):
    host = dest/'discard-reader.ps1'
    need((dest/'KeyReader.cs').read_bytes()==expected and host.read_bytes()==host_factory(dest),
         '读取器或宿主改变')
    holder = holder_image()
    return dict(probe=sha,reader=digest(dest/'keys-read.exe'),reader_source=digest(dest/'KeyReader.cs'),
                reader_host=digest(host),holder=str(holder),holder_sha=digest(holder))


def continuation_script():
    return image_bridge_script(EXE,SHA)


def image_bridge_script(exe,sha,*,mode='continuation'):
    need(mode in ('continuation','finish','transition'),'非本批原图桥')
    text = discard_script(exe,sha).decode('utf-8-sig')
    start = text.index('function Invoke-DiscardRead($Operation) {')
    end = text.index('function Invoke-OrcaServeLoop {', start)
    text = replace_once(text,text[start:end],'')
    start = text.index('# 本次操作只有一个入口')
    end = text.index('function Assert-DiscardRequest(', start)
    state = (HERE/(mode+'.ps1')).read_text('utf-8')
    if mode in ('finish','transition'):
        # PNG 编码、像素矩形和上游截图器与续行严格共用。
        shared = (HERE/'continuation.ps1').read_text('utf-8')
        state += '\n'+shared[shared.index('function Get-ContinuationRect'):]
    clicks = {'continuation':(6,9),'finish':(4,7),'transition':(6,9,12)}[mode]
    first = clicks[0]
    text = replace_once(text,text[start:end],state+'\n')
    text = replace_once(text,'$n -notin @(3,5)',f'$n -notin @({",".join(map(str,clicks))})')
    text = replace_once(text,"$key = if ($n -eq 3)",f"$key = if ($n -eq {first})")
    text = replace_once(text,'if ($n -eq 3) { $script:firstMain = $main }',f'if ($n -eq {first}) {{ $script:firstMain = $main }}')
    if mode=='continuation':
        text = replace_once(text,'if ($main -ne $script:firstMain -or $start -gt $script:readStart -or',
                            'if ($main -ne $script:firstMain -or $main -ne $script:continuationMain -or $start -gt $script:readStart -or')

    marker = 'function Get-CalibrationHandshake {'
    live = '$script:'+mode+'Live'
    text = replace_once(text,marker,f'''{live} = (!$env:EX030_PROBE_ONLY -and $env:EX030_DISCARD -ceq '{mode}' -and
    !$env:EX030_KEYS -and !$env:EX030_COMMIT -and !$env:EX030_SELECT -and !$env:EX030_CHAIN)

'''+marker)
    text = replace_once(text,"(!$env:EX030_PROBE_ONLY -and $env:EX030_DISCARD -ceq 'two-dialogs')",live)
    text = replace_once(text,'$caps.supports.observation.screenshot = $false','$caps.supports.observation.screenshot = '+live)
    text = replace_once(text,'function Assert-CalibrationRequest($op) {','function Assert-CalibrationRequest($op,[bool]$image) {')
    text = replace_once(text,"    if ($op.tool -ceq 'handshake') { return }\n",'')
    text = replace_once(text,"'noScreenshot','windowIndex','root','restoreWindow'","'noScreenshot','restoreWindow'")
    text = replace_once(text,'''$op.noScreenshot -isnot [bool] -or !$op.noScreenshot -or
        ($null -ne $op.restoreWindow -and ($op.restoreWindow -isnot [bool] -or $op.restoreWindow)) -or
        $null -ne $op.root -or $null -ne $op.windowIndex) { throw '仅允许无图、无激活、指定窗口的整树读取' }''',
                        '''$op.noScreenshot -isnot [bool] -or $op.noScreenshot -ne (!$image) -or
        $op.restoreWindow -isnot [bool] -or $op.restoreWindow) { throw '图像意图、目标或无激活条件不符' }''')

    anchor = '    public static long Before(string key,IntPtr hwnd,IntPtr main,IntPtr popup,uint pid,uint thread,long start,uint tick) {'
    guard = '''    // 仅见证自然前景及原线程焦点，不改变窗口或输入。此类型与上游 Win32 类型分开编译。
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern IntPtr GetAncestor(IntPtr hwnd,uint flags);
    public static IntPtr ContinuationOwner(IntPtr hwnd,uint pid) {
        var main = GetWindow(hwnd,4);
        uint owner;
        var thread = GetWindowThreadProcessId(hwnd,out owner);
        var gui = new Gui { size=(uint)System.Runtime.InteropServices.Marshal.SizeOf(typeof(Gui)) };
        if (owner!=pid || thread==0 || GetAncestor(hwnd,2)!=hwnd ||
            main==IntPtr.Zero || GetAncestor(main,2)!=main || GetWindow(main,4)!=IntPtr.Zero ||
            OwnedDialog(main,pid)!=hwnd.ToInt32() || !GetGUIThreadInfo(thread,ref gui) ||
            gui.active!=hwnd || gui.focus!=hwnd || gui.capture!=IntPtr.Zero || gui.menu!=IntPtr.Zero ||
            gui.moving!=IntPtr.Zero || (gui.flags&30)!=0 || GetForegroundWindow()!=hwnd)
            throw new InvalidOperationException("原主窗、模态框或自然焦点改变");
        return main;
    }
'''
    if mode in ('finish','transition'):
        guard = (HERE/(mode+'-guard.cs')).read_text('utf-8')
    text = replace_once(text,anchor,guard+anchor)
    # 保留上游的 PrintWindow 原窗捕获和原生 PNG 编码；任何尺寸不符或失败均拒绝。
    start = text.index('            if (renderedWidth == width && renderedHeight == height) {')
    end = text.index('        } finally {',start)
    text = replace_once(text,text[start:end],'''            if (renderedWidth != width || renderedHeight != height) { return null; }
            var result = rendered;
            rendered = null;
            return result;
''')
    start = text.index('function Get-OrcaScreenshot($ScreenshotRequest,')
    end = text.index('function New-OrcaSnapshot(', start)
    screenshot = '''function Get-OrcaScreenshot($ScreenshotRequest,$WindowFrame,[IntPtr]$WindowHandle,$Process) {
    if ($null -eq $ScreenshotRequest) { return $null }
    if ($ScreenshotRequest.format -cne 'png' -or $null -ne $ScreenshotRequest.maxScale -or
        $null -ne $ScreenshotRequest.maxEdge) { throw '原图不接受截图参数' }
    $before = [Ex030KeyGuard]::ContinuationOwner($WindowHandle,$Process.Id)
    $bitmap = [OrcaDesktopWin32]::CaptureWindow($WindowHandle,$WindowFrame.width,$WindowFrame.height,$WindowResponseTimeoutMilliseconds)
    try {
        $now = Get-ContinuationRect $WindowHandle
        if ($now.x -ne $WindowFrame.x -or $now.y -ne $WindowFrame.y -or
            $now.width -ne $WindowFrame.width -or $now.height -ne $WindowFrame.height -or
            [Ex030KeyGuard]::ContinuationOwner($WindowHandle,$Process.Id) -ne $before) { throw '截图时原窗改变' }
        Encode-ContinuationPng $bitmap $WindowFrame
    } finally {
        if ($null -ne $bitmap) { $bitmap.Dispose() }
    }
}

'''
    if mode in ('finish','transition'):
        screenshot = screenshot.replace('[Ex030KeyGuard]::ContinuationOwner($WindowHandle,$Process.Id)',
                                        '(Get-FinishThread $Process $WindowHandle)')
    text = replace_once(text,text[start:end],screenshot)
    anchor = '    $windowFrame = Get-OrcaWindowFrame $handle $root\n    $walkRoot = $root'
    text = replace_once(text,anchor,'''    $windowFrame = if ($null -ne $ScreenshotRequest) { Get-ContinuationRect $handle } else { Get-OrcaWindowFrame $handle $root }
    $walkRoot = $root''')
    text = replace_once(text,'$screenshot = Get-OrcaScreenshot $ScreenshotRequest $windowFrame $handle',
                        '$screenshot = Get-OrcaScreenshot $ScreenshotRequest $windowFrame $handle $process')
    return text.encode('utf-8-sig')


def continuation_content(clock,src):
    return image_bridge_content(clock,src,continuation_script())


def image_bridge_content(clock,src,script,*,mode='continuation'):
    script,changes,src = discard_content(clock,src,script=script)

    def patch(suffix,old,new):
        path, = [k for k in changes if k.endswith('/'+suffix+'.ts')]
        changes[path] = replace_once(changes[path],old,new)

    rpc = 'runtime-rpc-request-admission'
    limit = {'continuation':9,'finish':7,'transition':12}[mode]
    label = {'continuation':'续行桥','finish':'收尾桥','transition':'转场桥'}[mode]
    for name in ('pipe-policy',rpc):
        patch(name,"process.env.EX030_DISCARD !== 'two-dialogs'",f"process.env.EX030_DISCARD !== '{mode}'")
    path, = [k for k in changes if k.endswith('/'+rpc+'.ts')]
    patch(rpc,"request.method !== ['computer.capabilities','computer.getAppState','computer.click','computer.getAppState','computer.click'][readCalls++]",
          f'!{mode}Rpc(request.method,request.params,++readCalls)')
    patch(rpc,'readCalls = 6',f'readCalls = {limit+1}')
    patch(rpc,'双放弃请求乱序或重复',label+'请求参数错误、乱序或重复')
    rpc_text = (HERE/('transition-rpc.ts' if mode=='transition' else 'continuation-rpc.ts')).read_text('utf-8')
    if mode=='finish':
        rpc_text = replace_once(rpc_text,'continuationRpc','finishRpc')
        rpc_text = replace_once(rpc_text,"'computer.getAppState','computer.getAppState','computer.click','computer.getAppState',",
                                "'computer.click','computer.getAppState',")
        rpc_text = replace_once(rpc_text,'n === 2 || n === 4 || n === 7','n === 2 || n === 5')
    changes[path] += '\n'+rpc_text
    # 无窗握手必须不用现场开关，现场仍拒绝组合模式。
    patch('pipe-policy','process.env.EX030_TARGET_BIRTH || process.env.EX030_SELECT)',
          'process.env.EX030_TARGET_BIRTH || process.env.EX030_SELECT || process.env.EX030_DISCARD ||\n'
          '        process.env.EX030_KEYS || process.env.EX030_CHAIN || process.env.EX030_COMMIT)')
    channel = 'desktop-script-serve-channel'
    patch(channel,"if (operation.tool !== 'handshake')", "if (operation.tool !== 'handshake' || Object.keys(operation).length !== 2)")
    patch(channel,"['business','discard-original','exit','discard-exit'][readFrames-2]",f'{mode}Phases[readFrames-2]')
    patch(channel,'++readFrames > 5',f'++readFrames > {limit}')
    patch(channel,(HERE/'discard-frame.ts').read_text('utf-8'),(HERE/(mode+'-frame.ts')).read_text('utf-8'))
    patch(channel,'!discardFrame(operation,guard,readFrames)',f'!{mode}Frame(operation,guard,readFrames)')
    patch(channel,'operation.windowId !== guard.hwnd || operation.noScreenshot !== true || operation.restoreWindow !== false ||',
          'operation.windowId !== guard.hwnd || operation.restoreWindow !== false ||')
    return script,changes,continuation_cli(src,mode=mode)


def continuation_cli(src,*,mode='continuation'):
    src = replace_once(src,"  if (args[0] !== '--p2-once') return args",'''  if (args[0] !== '--p2-once') {
    if (JSON.stringify(args) === '["computer","capabilities","--environment","local","--json"]') return args
    throw new Error('续行桥只允许预热入口或原能力查询')
  }''')
    if mode in ('finish','transition'):
        src = replace_once(src,'续行桥只允许预热入口',('收尾桥' if mode=='finish' else '转场桥')+'只允许预热入口')
    src = replace_once(src,"process.env.EX030_READ !== '1') {",'''process.env.EX030_READ !== '1' ||
      process.env.EX030_DISCARD !== '@MODE@' || process.env.EX030_CHAIN || process.env.EX030_KEYS ||
      process.env.EX030_SELECT || process.env.EX030_COMMIT || process.env.ORCA_COMPUTER_SCREENSHOT_TMPDIR !== undefined) {'''.replace('@MODE@',mode))
    src = replace_once(src," || argv[8] !== '--no-screenshot' || argv[9] !== '--json'",'')
    src = replace_once(src,"  if (argv[1] === 'get-app-state' && argv.length === 10) return argv",'''  const rest = JSON.stringify(argv.slice(8))
  if (argv[1] === 'get-app-state' && (rest === '["--json"]' || rest === '["--no-screenshot","--json"]')) return argv
  if (argv[8] !== '--no-screenshot' || argv[9] !== '--json') throw new Error('点击禁止截图')''')
    return replace_once(src,"  if (argv[1] === 'click' && process.env.EX030_DISCARD === 'two-dialogs' &&",
                        "  if (argv[1] === 'click' &&")
