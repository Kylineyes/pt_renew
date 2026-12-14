"""仅打包同一目标的完整七步链。旧三种专槽不能互开，也不共享许可。"""
from hashlib import sha256

from build import HERE,ROOT,replace_once
from guest_runtime import digest,need
from p2_reader import reader_source
from p2_values import STEPS,value_script
from read_build import inputs
from selection import guard_mouse

EXE = ROOT/'build/ex030-p2-chain/keys.exe'
SHA = '8a8a67e07b23ead524763c8e4fb8de03c10ee0216f7b962ecedd9b6fa4654234'
ROUTE = [('select','initial',2),*((a,p,n+2) for a,p,n in STEPS),('commit','values',14)]


def chain_reader():
    phases = ','.join('"'+p+'"' for _,p,_ in ROUTE)
    return replace_once(reader_source(EXE,SHA,keys=True).decode(),'{"main","menu","x"}','{'+phases+'}').encode()


def chain_targets(dest):
    need(digest(EXE)==SHA and (dest/'KeyReader.cs').read_bytes()==chain_reader(),'串联探针或读数源码漂移')
    return dict(probe=SHA,reader=digest(dest/'keys-read.exe'),reader_source=digest(dest/'KeyReader.cs'))


def chain_script():
    from p2_build import selection_checks
    text = guard_mouse(value_script(EXE,SHA).decode('utf-8-sig'))
    anchor = 'public static class Ex030KeyGuard {'
    text = replace_once(text,anchor,(HERE/'Foreground.cs').read_text('utf-8')+'\n'+anchor)
    text = replace_once(text,'if (key=="tab" ||','if (key=="commit" || key=="tab" ||')
    anchor = '    $caps.supports.windows.list = $false'
    text = replace_once(text,anchor,'    $caps.supports.actions.click = $caps.supports.actions.pressKey\n'+anchor)
    # 选线占用第 2、3 帧。按键和字段仍由原 keyStep 严格计数，不改写收到的请求号。
    for old,new,count in [("$env:EX030_KEYS -ceq 'values'","$env:EX030_CHAIN -ceq 'move-seven'",1),
                          ("$env:EX030_KEYS -cne 'values'","$env:EX030_CHAIN -cne 'move-seven'",2),
                          ('$op.requestId -ne 3+2*$i','$op.requestId -ne 5+2*$i',2)]:
        need(text.count(old)==count,'串联派生点改变：'+old)
        text = text.replace(old,new)
    text = replace_once(text,'$Operation.requestId -ne (2+2*$script:keyStep)',
                        '$Operation.requestId -ne 2 -and $Operation.requestId -ne (4+2*$script:keyStep)')
    select = replace_once((HERE/'selection.ps1').read_text('utf-8'),"$env:EX030_SELECT -cne 'select-ft-once'",
                          "$env:EX030_CHAIN -cne 'move-seven' -or $op.requestId -ne 3")
    commit = replace_once((HERE/'commit.ps1').read_text('utf-8'),"$env:EX030_COMMIT -cne 'move-once'",
                          "$env:EX030_CHAIN -cne 'move-seven'")
    commit = replace_once(commit,'$op.requestId -ne 3','$op.requestId -ne 15')
    commit = replace_once(commit,'if ($start -gt $script:readStart','if ($main -ne $script:mainHandle -or $start -gt $script:readStart')
    entry = (HERE/'chain.ps1').read_text('utf-8')
    text = replace_once(text,"""function Invoke-OrcaOperation($Operation) {
    if ($Operation.tool -ceq 'set_value') { return Invoke-CalibrationValue $Operation }
    if ($Operation.tool -ceq 'press_key') { return Invoke-CalibrationKey $Operation }""",
                        '\n'.join([select,commit,entry,'function Invoke-ChainRead($Operation) {']))
    return selection_checks(text)


def chain_content(clock,src):
    script = chain_script()
    changes = inputs(clock,sha256(script).hexdigest(),p1=True,selection=True)
    def patch(suffix,old,new):
        path, = [k for k in changes if k.endswith('/'+suffix+'.ts')]
        changes[path] = replace_once(changes[path],old,new)
    rpc = 'runtime-rpc-request-admission'
    for name in ('pipe-policy',rpc):
        patch(name,"process.env.EX030_SELECT !== 'select-ft-once'",
              "(process.env.EX030_CHAIN !== 'move-seven' || !!process.env.EX030_KEYS || !!process.env.EX030_COMMIT || !!process.env.EX030_SELECT)")
    patch(rpc,'"computer.click"','"computer.click", "computer.pressKey", "computer.setValue"')
    methods = ['click','pressKey','pressKey','setValue','pressKey','setValue','click']
    patch(rpc,"'computer.getAppState','computer.click'",','.join(f"'computer.getAppState','computer.{m}'" for m in methods))
    patch(rpc,'readCalls = 4','readCalls = 16')
    patch(rpc,'首次选线请求乱序或重复','串联请求乱序或重复')
    channel = 'desktop-script-serve-channel'
    labels = [v for a,p,_ in ROUTE for v in (p,a if a in ('select','commit') else a+'-key')]
    patch(channel,"['initial','select']",repr(labels))
    patch(channel,'++readFrames > 3','++readFrames > 15')
    patch(channel,(HERE/'selection-frame.ts').read_text('utf-8'),(HERE/'chain-frame.ts').read_text('utf-8'))
    patch(channel,'!selectionFrame(operation,guard,readFrames)','!chainFrame(operation,guard,readFrames)')
    src = replace_once(src,"process.env.EX030_SELECT === 'select-ft-once'","process.env.EX030_CHAIN === 'move-seven'")
    src = replace_once(src,"process.env.EX030_KEYS === 'm-t-tab'","process.env.EX030_CHAIN === 'move-seven'")
    src = replace_once(src,"  throw new Error('不是限定的首次选线或键盘参数')", """  if (process.env.EX030_CHAIN === 'move-seven' && argv[10] === '--full-tree' &&
      argv[11] === '--element-index' && /^[1-9][0-9]*$/.test(argv[12])) {
    if (argv[1] === 'click' && JSON.stringify(argv.slice(13)) === '["--mouse-button","left","--click-count","1"]') return argv
    if (argv[1] === 'set-value' && argv[13] === '--value' && ['20','15'].includes(argv[14]) && argv.length === 15) return argv
  }
  throw new Error('不是限定的七步参数')""")
    return script,changes,src
