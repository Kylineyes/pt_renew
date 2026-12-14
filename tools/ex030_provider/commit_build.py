"""提交专槽：只打包一代 20/15 整窗读数和一次原元素 Invoke。"""
from hashlib import sha256

from build import ROOT,TARGET,TARGET_SHA,replace_once
from guest_runtime import digest,need
from p2_reader import reader_source
from read_build import HERE,inputs,read_script

EXE = ROOT/'build/ex030-p2-submit-focus/submit.exe'
SHA = '79e7547d350e7e8da84323f59d63930e6892823e2edabad185eef8be21c86e3c'


def commit_reader():
    return replace_once(reader_source(EXE,SHA).decode(),'args[0]!="initial"','args[0]!="values"').encode()


def commit_targets(dest):
    need(digest(EXE)==SHA and (dest/'KeyReader.cs').read_bytes()==commit_reader(),'提交探针或读数源码改变')
    return dict(probe=SHA,reader=digest(dest/'keys-read.exe'),reader_source=digest(dest/'KeyReader.cs'))


def commit_script():
    text = replace_once(read_script().decode('utf-8-sig'),str(TARGET),str(EXE))
    text = replace_once(text,TARGET_SHA,SHA)
    anchor = 'public sealed partial class Ex030Node {\n    // 仅声明上游'
    guard = replace_once((HERE/'KeyGuard.cs').read_text('utf-8'),'if (key=="tab")','if (key=="commit")')
    text = replace_once(text,anchor,guard+'\n'+anchor)
    anchor = '    $caps.supports.windows.list = $false'
    text = replace_once(text,anchor,"    $caps.supports.actions.click = (!$env:EX030_PROBE_ONLY -and $env:EX030_COMMIT -ceq 'move-once')\n"+anchor)
    anchor = 'function Invoke-OrcaOperation($Operation) {'
    text = replace_once(text,anchor,(HERE/'commit.ps1').read_text('utf-8')+'\n'+anchor+'''
    if ($Operation.tool -ceq 'click') { return Invoke-Commit $Operation }
    $script:lastMove = $null''')
    expr = 'New-OrcaSnapshot $Operation.app $screenshotRequest $Operation.windowId $Operation.windowIndex ([bool]$Operation.restoreWindow) $Operation.root'
    text = replace_once(text,'        return [pscustomobject]@{ ok = $true; snapshot = '+expr+' }','''        if ($Operation.requestId -ne 2 -or $script:commitStep -ne 0 -or $env:EX030_COMMIT -cne 'move-once') {
            throw '提交前读数已消费或未授权'
        }
        $script:commitStep = -1
        $script:readStart = [Diagnostics.Stopwatch]::GetTimestamp()
        $script:lastMove = '''+expr+'''
        $script:commitStep = 1
        return [pscustomobject]@{ok=$true; snapshot=$script:lastMove}''')
    anchor = 'if ($Serve) {\n    $null = [Ex030Node]::NewRequest()'
    return replace_once(text,anchor,"if (!$Serve) { throw '仅限常驻桥' }\n"+anchor).encode('utf-8-sig')


def commit_content(clock,src):
    script = commit_script()
    changes = inputs(clock,sha256(script).hexdigest(),p1=True,selection=True)
    def patch(suffix,old,new):
        path, = [k for k in changes if k.endswith('/'+suffix+'.ts')]
        changes[path] = replace_once(changes[path],old,new)
    for name in ('pipe-policy','runtime-rpc-request-admission'):
        patch(name,"process.env.EX030_SELECT !== 'select-ft-once'",
              "(process.env.EX030_COMMIT !== 'move-once' || !!process.env.EX030_KEYS || !!process.env.EX030_SELECT)")
    channel = 'desktop-script-serve-channel'
    patch(channel,"['initial','select']","['values','commit']")
    patch(channel,(HERE/'selection-frame.ts').read_text('utf-8'),(HERE/'commit-frame.ts').read_text('utf-8'))
    patch(channel,'!selectionFrame(operation,guard,readFrames)','!commitFrame(operation,guard,readFrames)')
    return script,changes,click_cli(src)


def click_cli(src):
    start = src.index("  if (argv[10] === '--full-tree' && argv[1] === 'click'")
    end = src.index("  throw new Error('不是限定的首次选线或键盘参数')",start)
    src = replace_once(src,src[start:end],"""  if (argv[1] === 'click' && process.env.EX030_COMMIT === 'move-once' &&
      argv[10] === '--full-tree' && argv[11] === '--element-index' && /^[1-9][0-9]*$/.test(argv[12]) &&
      JSON.stringify(argv.slice(13)) === '["--mouse-button","left","--click-count","1"]') return argv
""")
    return src
