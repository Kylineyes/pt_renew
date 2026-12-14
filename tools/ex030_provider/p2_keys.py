"""键盘专用校准：不支持文字、点击或其它命令；预选不能替代首次选线。"""
from hashlib import sha256

from build import TARGET,TARGET_SHA,ROOT,replace_once
from guest_runtime import digest,need
from p2_check import TITLE,confirm_caps
from p2_reader import compile_reader,reader_source
from read_build import HERE,inputs,read_script

EXE = ROOT/'build/ex030-p2-keys/keys.exe'
SHA = '677b0fbd6c732e843f143b5ab53ecbbd66dbba0a53b587a343b8cfe486e88194'


def compile_keys_reader(dest,env):
    compile_reader(dest,env,keys_source=reader_source(EXE,SHA,keys=True))


def key_targets(dest):
    need(digest(EXE)==SHA and (dest/'KeyReader.cs').read_bytes()==reader_source(EXE,SHA,keys=True),
         '键盘探针或读取器源码改变')
    return dict(probe=SHA,reader=digest(dest/'keys-read.exe'),reader_source=digest(dest/'KeyReader.cs'))


def modal_projection(text):
    # 仅在 T 已发送、对原主窗取回执时，为经原生窗口身份验证的直接子框另记标题栏。
    text = replace_once(text,'    public void CheckChrome() {','''    public int OwnedMove;
    public void CheckChrome() {''')
    text = replace_once(text,'        foreach (var child in Children) child.CheckChrome(role,seen);','''        bool nested = false;
        foreach (var child in Children) {
            if (OwnedMove!=0 && child.NativeWindowHandle==OwnedMove) {
                if (nested || parent!=0 || role!=1 || AutomationId!="QApplication.mainWindow" ||
                    child.AutomationId!="QApplication.moveTrackDialog" || child.ClassName!="QDialog" ||
                    child.ControlType!=ControlType.Window || child.Name!="移动所选自由走线" ||
                    !child.IsEnabled || child.IsPassword!=false)
                    throw new InvalidOperationException("移动框不是唯一、启用的直接子窗");
                nested = true;
                child.CheckChrome();
            } else {
                child.CheckChrome(role,seen);
            }
        }''')
    anchor = '    $tree = $node.Render($frame.x, $frame.y)'
    return replace_once(text,anchor,'''    if ($script:afterT) {
        $node.OwnedMove = [Ex030KeyGuard]::OwnedDialog($handle,$target.Id)
    }
'''+anchor+'''
    if ($script:afterT -and $node.OwnedMove -ne [Ex030KeyGuard]::OwnedDialog($handle,$target.Id)) {
        throw '回执期间移动框改变'
    }''')


def key_script(image=EXE,sha=SHA):
    text = read_script().decode('utf-8-sig')
    text = replace_once(text,str(TARGET),str(image))
    text = replace_once(text,TARGET_SHA,sha)
    anchor = 'public sealed partial class Ex030Node {\n    // 仅声明上游'
    text = replace_once(text,anchor,(HERE/'KeyGuard.cs').read_text('utf-8')+'\n'+anchor)
    anchor = '    $caps.supports.windows.list = $false'
    text = replace_once(text,anchor,"    $caps.supports.actions.pressKey = (!$env:EX030_PROBE_ONLY -and $env:EX030_KEYS -ceq 'm-t-tab')\n"+anchor)
    anchor = 'function Invoke-OrcaOperation($Operation) {'
    text = replace_once(text,anchor,(HERE/'keys.ps1').read_text('utf-8')+'\n'+anchor+'''
    if ($Operation.tool -ceq 'press_key') { return Invoke-CalibrationKey $Operation }
    $script:lastRead = $null''')
    expr = 'New-OrcaSnapshot $Operation.app $screenshotRequest $Operation.windowId $Operation.windowIndex ([bool]$Operation.restoreWindow) $Operation.root'
    text = replace_once(text,'        return [pscustomobject]@{ ok = $true; snapshot = '+expr+' }','''        if ($Operation.requestId -ne (2+2*$script:keyStep)) { throw '未授权的读取次序' }
        $script:readStart = [Diagnostics.Stopwatch]::GetTimestamp()
        $script:lastRead = '''+expr+'''
        return [pscustomobject]@{ok=$true; snapshot=$script:lastRead}''')
    text = replace_once(text,'    [System.Windows.Forms.SendKeys]::SendWait((ConvertTo-OrcaSendKeysKey $Key))',
                        '''    $encoded = ConvertTo-OrcaSendKeysKey $Key
    $script:issued = [Ex030KeyGuard]::Before($Key,$WindowHandle,$script:mainHandle,$popup,$target.Id,$thread,$start,$tick)
    if ($script:issued -le 0) { throw '按键前焦点、进程、输入标记或期限不符' }
    [System.Windows.Forms.SendKeys]::SendWait($encoded)''')
    anchor = 'if ($Serve) {\n    $null = [Ex030Node]::NewRequest()'
    return replace_once(modal_projection(text),anchor,"if (!$Serve) { throw '仅限常驻桥' }\n"+anchor).encode('utf-8-sig')


def key_content(clock,*,values=False):
    if values:
        from p2_values import value_script
        script = value_script()
    else:
        script = key_script()
    profile = 'values' if values else 'm-t-tab'
    changes = inputs(clock,sha256(script).hexdigest(),p1=True,selection=True)
    def patch(suffix,before,after):
        path, = [k for k in changes if k.endswith('/'+suffix+'.ts')]
        changes[path] = replace_once(changes[path],before,after)
    for name in ('pipe-policy','runtime-rpc-request-admission'):
        patch(name,"process.env.EX030_SELECT !== 'select-ft-once'",
              f"(process.env.EX030_KEYS !== '{profile}' || !!process.env.EX030_SELECT)")
    rpc = 'runtime-rpc-request-admission'
    methods = ['pressKey','pressKey','setValue','pressKey','setValue'] if values else ['pressKey']*3
    patch(rpc,'"computer.click"','"computer.pressKey", "computer.setValue"' if values else '"computer.pressKey"')
    patch(rpc,"'computer.getAppState','computer.click'",','.join(f"'computer.getAppState','computer.{m}'" for m in methods))
    patch(rpc,'readCalls = 4',f'readCalls = {2+2*len(methods)}')
    patch(rpc,'首次选线请求乱序或重复','键盘请求乱序或重复')
    channel = 'desktop-script-serve-channel'
    labels = "'x','set-x-key','filled','tab-key','y','set-y-key'" if values else "'x','tab-key'"
    patch(channel,"['initial','select']","['main','m-key','menu','t-key',"+labels+"]")
    patch(channel,'++readFrames > 3',f'++readFrames > {1+2*len(methods)}')
    frame = HERE/('values-frame.ts' if values else 'keys-frame.ts')
    patch(channel,(HERE/'selection-frame.ts').read_text('utf-8'),frame.read_text('utf-8'))
    patch(channel,'!selectionFrame(operation,guard,readFrames)','!keyFrame(operation,guard,readFrames)')
    return script,changes


def confirm_key_caps(audit,cli,native,runtime):
    confirm_caps(audit,cli,native,runtime,'pressKey')


def windows(qt,phase,pid):
    main,other = int(qt['main']),int(qt['other'])
    need(qt['pid']==pid and main>0 and main!=other and (other==0 if phase=='main' else other>0),'键盘窗口不符')
    return (other if phase in ('x','filled','y','values') else main),[main]+([other] if other else [])


def events(keys,values=False):
    before_tab = 'filled' if values else 'x'
    need(len(keys)<=6,'多余键盘事件')
    for n,item in enumerate(keys):
        need(item['key']==('M','T','Tab')[n//2] and item['nativeVirtualKey']==(77,84,9)[n//2]
             and item['qtKey']==(77,84,16777217)[n//2] and item['modifiers']==0
             and item['source']=='qt-window-system' and item['spontaneous'] is True and item['autoRepeat'] is False
             and item['type']==('down','up')[n%2] and item['before']==('main','menu','menu','x',before_tab,'y')[n]
             and item['route'] in (('main',),('main','menu'),('main','menu'),('main','menu','move'),('move',),('move',))[n],
             '按键事件序列或来源错误')


def check_key_state(audit,phase,state,ident,*,values=False,chain=False):
    qt = state['qt']
    hwnd,handles = windows(qt,phase,ident['pid'])
    modal = phase in ('x','filled','y','values')
    top = 'other' if modal else 'main'
    if values:
        from p2_values import STATES,check_writes
        focus,x,y,n,writes = STATES[phase]
        check_writes(qt,writes)
    else:
        n = dict(main=0,menu=2,x=4,y=6)[phase]
        focus,x,y = (phase,'0','0') if modal else ('canvas','','')
    expected = dict(phase=phase,mode='external-values' if values else 'external-keys',platform='windows',focus=focus,
                    valid=True,ready=True,front=top,local=top,commands=int(modal),command='move.track' if modal else '',
                    keyCount=n,preset=True,loaded=1,selected=True,revision='2',dirty=False,undo=False,redo=False,
                    pending=False,menu=phase=='menu',move=modal,fileMenu=False,close=False,open=True,save=True,
                    canClose=True,rejected=False,x=x,y=y)
    if chain:
        need(values,'串联必须核字段')
        expected.update(mode='external-chain',preset=False,revision=2)
    need(all(audit.eq(qt[k],v) for k,v in expected.items()) and len(qt['keys'])==n and not qt['error'] and
         state['hwnd']==hwnd and state['threads']==[qt['thread']]*len(handles),'键盘业务、焦点或线程不符')
    events(qt['keys'],values)
    for index,(h,win) in enumerate(zip(handles,state['windows'],strict=True)):
        popup = index and not modal
        title = TITLE if not index else 'keys' if popup else '移动所选自由走线'
        cls = 'Qt6120QWindowPopupDropShadowSaveBits' if popup else 'Qt6120QWindowIcon'
        need(audit.eq(win,dict(hwnd=h,pid=ident['pid'],title=title,cls=cls,owner=handles[0] if index and modal else 0,
                               visible=True,enabled=h==hwnd or not modal)),'键盘窗口身份、可见性或所有权不符')


def check_read(audit,phase,before,ident,board,view,req,reply,raw,n,*,values=False,chain=False):
    image,sha = EXE,SHA
    if values:
        import p2_values
        image,sha = p2_values.EXE,p2_values.SHA
        if chain:
            from chain_build import EXE as image,SHA as sha
        need((phase,n-2 if chain else n) in [(p,f) for _,p,f in p2_values.STEPS] and view['stage']==phase,'非本次字段读数阶段')
    audit.identity(ident,str(image),sha)
    audit.native_request(req,ident,before['hwnd'])
    need(req['requestId']==n and req['restoreWindow'] is False and digest(board)==audit.BOARD_SHA,'读数代次或板图错误')
    guard = dict(before,target=ident)
    # 新阶段先核真实阶段名，再复用冻结移动框的整窗布局校验；数值和焦点取自独立 Qt 守卫。
    layout = 'x' if values and phase in ('filled','y') else phase
    layout_view = dict(view,stage=layout) if layout!=phase else view
    count = audit.focused(layout,layout_view,guard,expected_board=board)
    snap,total = audit.result_tree(raw,view)
    native = audit.qualify_native(reply,req,snap,view)
    need(count==total and snap['app']['bundleId']==native['app']['bundleId']=='keys' and
         snap['id']==native['snapshotId'] and audit.text(snap['id']),'键盘读取代次或映像不符')
    if phase=='menu':
        path = 'QApplication.mainWindow.QMenuBar.QAction.menu.M'
        popup = audit.row_match(view['rows'],path)['30001']
        item = audit.row_match(view['rows'],path+'.move.track')['30001']
        need(popup[0]<=item[0]<item[2]<=popup[2] and popup[1]<=item[1]<item[3]<=popup[3],'移动项在菜单之外')


def check_key_receipt(audit,key,snap,req,res,cli,runtime,before,post,n):
    hwnd = before['hwnd']
    pid = snap['app']['pid']
    need(audit.eq(req,dict(requestId=n,app=f'pid:{pid}',tool='press_key',key=key,windowId=hwnd,
                           windowBounds=None,noScreenshot=True,restoreWindow=False)),'原按键请求不符')
    action = dict(path='synthetic',actionName='pressKey',fallbackReason=None,delivery='foreground',
                  verification=dict(state='unverified',reason='synthetic_input'))
    need(hwnd==snap['windowId'],'读窗与动作目标不符')
    check_response(audit,snap,res,cli,runtime,n,action,action)
    check_key_result(key,res['snapshot'],before,post)


def check_response(audit,snap,res,cli,runtime,n,action,verified):
    hwnd,pid = snap['windowId'],snap['app']['pid']
    need(res['ok'] is True and not res.get('error') and res['requestId']==n and audit.eq(action,res['action']) and
         cli['ok'] is True and not cli.get('error') and cli['_meta']['runtimeId']==runtime,'原回执或代次不符')
    result = cli['result']
    need(audit.eq(result['action'],dict(verified,targetWindowId=hwnd,targetWindowIndex=None)) and
         not result.get('error') and result['screenshot'] is None and
         result['screenshotStatus']==dict(state='skipped',reason='no_screenshot_flag'),'动作目标变化或带图')
    native,tree = res['snapshot'],result['snapshot']
    need(tree['id']==native['snapshotId']!=snap['snapshotId'] and audit.text(tree['id']) and
         tree['window']['id']==native['windowId']==hwnd and tree['window']['title']==native['windowTitle']==snap['windowTitle']
         and audit.eq(native['app'],snap['app']) and tree['app']['pid']==pid and native['screenshotBase64'] is None
         and 'treeDiff' not in tree and 'root' not in tree and audit.check_tree_coverage(tree)==len(native['elements'])
         and tree['treeText'].splitlines()[3:]==native['treeLines'] and audit.eq(tree['truncation'],native['truncation']),
         '动作未返回原目标同窗新树')


def check_key_result(key,native,before,post):
    a,b = before['qt'],post['qt']
    need(a['main']==b['main'] and a['thread']==b['thread'] and a['ms']<b['ms'] and
         b['keys'][:-2]==a['keys'] and b['keys'][-1]['key'].lower()==key and
         (key!='tab' or a['other']==b['other']),'缺指定按键的独立 Qt 转场')
    need(len(native['elements'])=={'m':113,'t':121,'tab':13}[key],'按键后的整窗节点数变化')
    if key=='t':
        dialogs = [v for v in native['elements'] if v['automationId']=='QApplication.moveTrackDialog']
        need(len(dialogs)==1 and dialogs[0]['nativeWindowHandle']==int(b['other']) and dialogs[0]['className']=='QDialog'
             and dialogs[0]['name']=='移动所选自由走线' and dialogs[0]['isDisabled'] is False
             and native['treeLines'][dialogs[0]['index']].startswith('\t'+str(dialogs[0]['index'])+' '),
             'T 后原窗回执内移动框与 Qt 不同')
    if key=='m':
        menus = [v for v in native['elements'] if v['automationId']=='QApplication.mainWindow.QMenuBar.QAction.menu.M']
        need(len(menus)==1 and menus[0]['nativeWindowHandle']==int(b['other']),'菜单不属于新回执')


def check_end(records,*,values=False):
    last = records[-1]
    if values:
        from p2_values import check_write_log
        check_write_log(records)
    need(all(r['mode']==('external-values' if values else 'external-keys') and r['platform']=='windows' and r['valid'] and not r['error']
             and 'badInput' not in r and r['keys']==last['keys'][:r['keyCount']] for r in records)
         and last['phase']=='end' and last['ready'] and last['rejected'] and last['selected'] and
         last['revision']=='2' and last['commands']==1 and last['command']=='move.track' and len(last['keys'])==6
         and not any(last[k] for k in ('pending','dirty','undo','redo','move','menu','close')),'按键终局异常')
    events(last['keys'],values)
