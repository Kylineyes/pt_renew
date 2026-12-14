"""只生成两个不同放弃框依次单击的构建，不派发输入。"""
from hashlib import sha256

from build import HERE,TARGET,TARGET_SHA,replace_once
from commit_build import click_cli
from discard_sample import EXE,SHA
from read_build import inputs,read_script


def discard_script(exe=EXE,sha=SHA):
    text = replace_once(read_script().decode('utf-8-sig'),str(TARGET),str(exe))
    text = replace_once(text,TARGET_SHA,sha)
    # 实时根和缓存根都只认本探针的 QMessageBox；标题栏和敏感字段拒绝不变。
    text = replace_once(text,"$path -cnotin @('QApplication.mainWindow','QApplication.moveTrackDialog')",
                        "$path -cne 'QApplication.discardChangesDialog' -or $root.Current.ClassName -cne 'QMessageBox'")
    text = replace_once(text,'(AutomationId == "QApplication.mainWindow" || AutomationId == "QApplication.moveTrackDialog")',
                        '(AutomationId == "QApplication.discardChangesDialog" && ClassName == "QMessageBox")')
    anchor = 'public sealed partial class Ex030Node {\n    // 仅声明上游'
    text = replace_once(text,'{50004,"编辑"}','{50004,"编辑"},{50006,"图像"}')
    guard = replace_once((HERE/'KeyGuard.cs').read_text('utf-8'),'if (key=="tab")',
                         'if (key=="discard-original" || key=="discard-exit")')
    text = replace_once(text,anchor,guard+'\n'+anchor)
    anchor = '    $caps.supports.windows.list = $false'
    text = replace_once(text,anchor,"    $caps.supports.actions.click = (!$env:EX030_PROBE_ONLY -and $env:EX030_DISCARD -ceq 'two-dialogs')\n"+anchor)
    text = replace_once(text,'function Invoke-OrcaOperation($Operation) {',
                        (HERE/'discard.ps1').read_text('utf-8')+'\nfunction Invoke-DiscardRead($Operation) {')
    anchor = 'if ($Serve) {\n    $null = [Ex030Node]::NewRequest()'
    return replace_once(text,anchor,"if (!$Serve) { throw '仅限常驻桥' }\n"+anchor).encode('utf-8-sig')


def discard_content(clock,src,*,script=None):
    if script is None:
        script = discard_script()
    changes = inputs(clock,sha256(script).hexdigest(),p1=True,selection=True)
    def patch(suffix,old,new):
        path, = [k for k in changes if k.endswith('/'+suffix+'.ts')]
        changes[path] = replace_once(changes[path],old,new)
    rpc = 'runtime-rpc-request-admission'
    for name in ('pipe-policy',rpc):
        patch(name,"process.env.EX030_SELECT !== 'select-ft-once'",
              "(process.env.EX030_DISCARD !== 'two-dialogs' || !!process.env.EX030_KEYS || !!process.env.EX030_CHAIN || !!process.env.EX030_SELECT || !!process.env.EX030_COMMIT)")
    methods = "'computer.getAppState','computer.click'"
    patch(rpc,methods,methods+','+methods)
    patch(rpc,'readCalls = 4','readCalls = 6')
    patch(rpc,'首次选线请求乱序或重复','双放弃请求乱序或重复')
    channel = 'desktop-script-serve-channel'
    patch(channel,"['initial','select']","['business','discard-original','exit','discard-exit']")
    patch(channel,'++readFrames > 3','++readFrames > 5')
    patch(channel,(HERE/'selection-frame.ts').read_text('utf-8'),(HERE/'discard-frame.ts').read_text('utf-8'))
    patch(channel,'!selectionFrame(operation,guard,readFrames)','!discardFrame(operation,guard,readFrames)')
    src = replace_once(click_cli(src),"process.env.EX030_COMMIT === 'move-once'","process.env.EX030_DISCARD === 'two-dialogs'")
    return script,changes,src
