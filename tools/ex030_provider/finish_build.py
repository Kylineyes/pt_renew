"""生成 EX-030 正常收尾专用桥；不启动目标、不签发点击许可。"""
from build import ROOT,replace_once
from continuation_build import image_bridge_content,image_bridge_script,shell_reader,shell_targets
from guest_runtime import need

EXE = ROOT/'build/ex030-p2-finish/discard.exe'
SHA = 'd70e998147b5271621cea603d0e7fd0983ee81a61c4fcd6ae785f5583b079d3e'


def finish_reader():
    need(SHA != '0'*64,'收尾探针摘要尚未核定')
    return guarded_shell_reader(EXE,SHA)


def guarded_shell_reader(exe,sha,*,mode='finish'):
    text = (shell_reader(exe,sha,stages='{"business","control","exit"}') if mode=='transition'
            else shell_reader(exe,sha)).decode('utf-8')
    # 保持原 shell 入口、四字段管道、批量子树与 JSON 输出；实时和缓存根均按阶段精确限定。
    anchor = '    static string Focus(){'
    text = replace_once(text,anchor,'''    static void CheckRoot(E root, bool cache, bool business) {
        Func<AutomationProperty,object> get = p => cache ? root.GetCachedPropertyValue(p,true) : root.GetCurrentPropertyValue(p,true);
        Check(Equals(get(E.ProcessIdProperty),pid) && Equals(get(E.NativeWindowHandleProperty),hwnd.ToInt32()) &&
              Equals(get(E.AutomationIdProperty),business ? "QApplication.finishControl" : "QApplication.discardChangesDialog") &&
              Equals(get(E.ClassNameProperty),business ? "QWidget" : "QMessageBox") &&
              Equals(get(E.IsEnabledProperty),true) && Equals(get(E.IsOffscreenProperty),false));
    }
    static string Focus(bool business){''')
    text = replace_once(text,'''        Identity();if(GetForegroundWindow()!=hwnd)return "not-front";
        var el=E.FocusedElement;
        if(el==null)return "unavailable";
        Check(el.Current.ProcessId==pid && GetForegroundWindow()==hwnd);''','''        Identity();Check(GetForegroundWindow()==hwnd);
        var el=E.FocusedElement;
        Check(el!=null && el.Current.ProcessId==pid && el.Current.IsEnabled && !el.Current.IsOffscreen &&
              el.Current.HasKeyboardFocus && !el.Current.IsPassword && el.Current.ClassName=="QPushButton" &&
              el.Current.Name==(business ? "正常收尾" : "取消") &&
              el.Current.AutomationId==(business ? "QApplication.finishControl.QPushButton" :
                  "QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton") && GetForegroundWindow()==hwnd);''')
    text = replace_once(text,'Identity();var root=E.FromHandle(hwnd);Check(root.Current.NativeWindowHandle==hwnd.ToInt64() && root.Current.ProcessId==pid);',
                        'bool business=args[0]=="business";Identity();var root=E.FromHandle(hwnd);CheckRoot(root,false,business);')
    text = replace_once(text,'var start=Focus();','var start=Focus(business);')
    text = replace_once(text,'Visit(tree,0);','CheckRoot(tree,true,business);Visit(tree,0);')
    text = replace_once(text,'var end=Focus();Identity();Check(root.Current.NativeWindowHandle==hwnd.ToInt64() && root.Current.ProcessId==pid);',
                        '''var end=Focus(business);Identity();CheckRoot(root,false,business);
        Check(start==end && rows.Any(row=>Equals(row["30000"],end) && Equals(row["30008"],true)));''')
    if mode=='transition':
        text = replace_once(text,'bool business=args[0]=="business";','bool business=args[0]=="control";')
        text = replace_once(text,'Equals(get(E.IsEnabledProperty),true) &&',
                            'Equals(get(E.NameProperty),business ? "诊断宿主，非发行EXE" : "放弃工作副本更改？") &&\n'
                            '              Equals(get(E.IsEnabledProperty),true) &&')
    return text.encode('utf-8')


def finish_targets(dest):
    return shell_targets(dest,SHA,finish_reader())


def finish_script():
    return guarded_image_script(EXE,SHA)


def guarded_image_script(exe,sha,*,mode='finish'):
    first,control = (6,9) if mode=='transition' else (4,4)
    text = image_bridge_script(exe,sha,mode=mode).decode('utf-8-sig')

    # 此变体的实时和缓存根必须匹配当前阶段；不能在两个根之间回落。
    text = replace_once(text,"    if ($path -cne 'QApplication.discardChangesDialog' -or $root.Current.ClassName -cne 'QMessageBox') { throw '不是校准窗口' }",
                        '''    $contract = Get-FinishWindowContract
    if ($path -cne $contract.root -or $root.Current.ClassName -cne $contract.class -or
        !$root.Current.IsEnabled -or $root.Current.IsOffscreen) { throw '不是本阶段校准窗口' }''')
    text = replace_once(text,'if ($node.AutomationId -cne $path -or $node.NativeWindowHandle -ne $handle.ToInt64())',
                        '''if ($node.AutomationId -cne $contract.root -or $node.ClassName -cne $contract.class -or
        !$node.IsEnabled -or $node.NativeWindowHandle -ne $handle.ToInt64())''')
    text = replace_once(text,'$root.Current.NativeWindowHandle -ne $handle.ToInt64() -or $root.Current.AutomationId -cne $path -or',
                        '''$root.Current.NativeWindowHandle -ne $handle.ToInt64() -or $root.Current.AutomationId -cne $contract.root -or
        $root.Current.ClassName -cne $contract.class -or !$root.Current.IsEnabled -or $root.Current.IsOffscreen -or''')
    text = replace_once(text,'(AutomationId == "QApplication.discardChangesDialog" && ClassName == "QMessageBox")',
                        '''((AutomationId == "QApplication.discardChangesDialog" && ClassName == "QMessageBox") ||
             (AutomationId == "QApplication.finishControl" && ClassName == "QWidget"))''')

    # 复用原一次性许可、精确点击字段、Invoke 和原窗回执计时；只换各阶段按钮与归属。
    key_guard = '''        if (key!="finish" && key!="discard-exit") return 0;
        if (FinishThread(hwnd,main,pid,key=="finish")!=thread) return 0;'''
    if mode=='transition':
        key_guard = '''        int stage = key=="discard-original" ? 0 : key=="finish" ? 1 : key=="discard-exit" ? 2 : -1;
        if (TransitionThread(hwnd,main,control,first,pid,stage)!=thread) return 0;'''
    text = replace_once(text,'''        if (key=="discard-original" || key=="discard-exit") {
            if (hwnd==main || GetWindow(hwnd,4)!=main || IsWindowEnabled(main)) return 0;
        } else if (hwnd!=main) return 0;''',key_guard)
    text = replace_once(text,"$s.windowTitle -cne '放弃工作副本更改？'",'$s.windowTitle -cne (Get-FinishWindowContract).title')
    anchor = '    $buttons = @($s.elements | Where-Object { $_.automationId -ceq '
    text = replace_once(text,anchor,f'''    if ($n -eq {control}) {{
        $e = Assert-FinishControl $s
        if ((ConvertTo-Json -InputObject $op.element -Depth 10 -Compress) -cne
            (ConvertTo-Json -InputObject $e -Depth 10 -Compress)) {{ throw '非本代唯一收尾按钮' }}
        return $e
    }}
'''+anchor)
    if mode=='transition':
        text = replace_once(text,"$key = if ($n -eq 6) { 'discard-original' } else { 'discard-exit' }",
                            "$key = if ($n -eq 6) { 'discard-original' } elseif ($n -eq 9) { 'finish' } else { 'discard-exit' }")
    else:
        text = replace_once(text,"$key = if ($n -eq 4) { 'discard-original' }", "$key = if ($n -eq 4) { 'finish' }")
    text = replace_once(text,'$cancel = Assert-DiscardRequest $op $s $n','$focusRecord = Assert-DiscardRequest $op $s $n')
    text = replace_once(text,f'''    if ($n -eq {first}) {{ $script:firstMain = $main }}
    if ($main -ne $script:firstMain -or $start -gt $script:readStart -or
        [Ex030KeyGuard]::OwnedDialog($main,$target.Id) -ne $h.ToInt32()) {{ throw '不是同一主窗或起点改变' }}
    $root = Get-OrcaRootElement $target $h''',
                        '''    if ($main -ne $script:finishMain -or $start -gt $script:readStart -or
        (Get-FinishThread $target $h) -ne $thread) { throw '不是同一主窗、线程或起点改变' }
    $contract = Get-FinishWindowContract
    $root = Get-OrcaRootElement $target $h
    if ($root.Current.NativeWindowHandle -ne $h.ToInt64() -or $root.Current.ProcessId -ne $target.Id -or
        $root.Current.AutomationId -cne $contract.root -or $root.Current.ClassName -cne $contract.class -or
        !$root.Current.IsEnabled -or $root.Current.IsOffscreen) { throw '原点击根失效' }''')
    text = replace_once(text,"$button.Current.Name -cne '放弃更改'",'$button.Current.Name -cne $op.element.name')
    text = replace_once(text,'''    $focus = [Windows.Automation.AutomationElement]::FocusedElement
    if ($focus.Current.ProcessId -ne $target.Id -or $focus.Current.Name -cne '取消' -or !$focus.Current.IsEnabled -or
        !(Test-OrcaSameRuntimeId $focus.GetRuntimeId() $cancel.runtimeId)) { throw '默认取消焦点变化' }''',
                        '''    $focus = Get-FinishFocus $target $contract
    if (!(Test-OrcaSameRuntimeId $focus.GetRuntimeId() $focusRecord.runtimeId)) { throw '本阶段默认焦点变化' }''')
    text = replace_once(text,'''        if ($after.windowId -ne $s.windowId -or $after.app.pid -ne $target.Id -or !$after.snapshotId -or
            $after.snapshotId -eq $s.snapshotId -or $after.truncation.truncated -or
            [Ex030KeyGuard]::OwnedDialog($main,$target.Id) -ne $h.ToInt32()) { throw '缺原放弃框新树' }''',
                        '''        Assert-FinishSnap $after $target $h $false $focusRecord $op.element
        if ($after.snapshotId -ceq $s.snapshotId) { throw '缺原窗新树' }''')
    if mode=='transition':
        text = replace_once(text,'$script:finishMain','$script:transitionMain')
        text = replace_once(text,'IntPtr popup,uint pid','IntPtr control,IntPtr first,uint pid')
        text = replace_once(text,'(gui.capture!=IntPtr.Zero && gui.capture!=popup)','gui.capture!=IntPtr.Zero')
        text = replace_once(text,'        if (key=="t" && (popup==main || !Bound(popup,pid,thread) || !IsWindowEnabled(popup) || GetWindow(popup,4)!=IntPtr.Zero)) return 0;\n','')
        text = replace_once(text,'::Before($key,$h,$main,[IntPtr]::Zero,$target.Id',
                            '::Before($key,$h,$main,$script:transitionControl,$script:transitionFirst,$target.Id')
    return text.encode('utf-8-sig')


def finish_content(clock,src):
    return image_bridge_content(clock,src,finish_script(),mode='finish')
