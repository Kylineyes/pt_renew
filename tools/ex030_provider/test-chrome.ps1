# 离线构造缺 30019 的系统标题栏；从不查真实窗口。
function Assert-Chrome {
    $type = [Windows.Automation.ControlType]
    $d = @{30002=7; 30000=[int[]]@(1,2); 30003=$type::Window; 30004='窗口';
           30011='QApplication.mainWindow'; 30010=$true; 30019=$false}
    $root = [Ex030Node]::FromFields($d,7)
    $d.Remove(30019)
    $d[30003]=$type::TitleBar; $d[30011]='TitleBar'
    $bar = [Ex030Node]::FromFields($d,7)
    $root.Children.Add($bar)
    $d[30003]=$type::Button; $d[30011]='Close'
    $button = [Ex030Node]::FromFields($d,7)
    $bar.Children.Add($button)
    $root.CheckChrome()
    if ($null -ne $button.IsPassword -or (New-OrcaElementRecord $button 2 $null).value -cne '') {
        throw '未知密码标志或空值语义改变'
    }
    foreach ($changes in @(@{30003=$type::Edit},@{30011='Other'},@{30019=0},@{30020=77},
        @{30012='Edit'},@{30043=$true},@{30033=$true},@{30040=$true},@{30045=''},
        @{30045='合成值'},@{30047=[double]0},@{30048=$false})) {
        $bad = $d.Clone()
        foreach ($k in $changes.Keys) { $bad[$k]=$changes[$k] }
        $bar.Children.Clear()
        $rejected=$false
        try { $bar.Children.Add([Ex030Node]::FromFields($bad,7)); $root.CheckChrome() } catch { $rejected=$true }
        if (!$rejected) { throw '异常标题栏节点未拒绝' }
    }
    $bar.Children.Clear()
    foreach ($changes in @(@{30019=$true},@{30019=$false; 30005='verification code'},
                           @{30019=$false; 30011='pin'},@{30019=$false; 30004='未知角色'})) {
        $bad = $d.Clone()
        $bad[30004]='按钮'; $bad[30043]=$true; $bad[30045]='合成值'
        foreach ($k in $changes.Keys) { $bad[$k]=$changes[$k] }
        $candidate=[Ex030Node]::FromFields($bad,7)
        $rejected=$false
        try { $null=$candidate.Render(0,0) } catch { $rejected=$true }
        if (!$rejected) { throw '敏感或未知节点未拒绝' }
    }
    $root.Children.Add($button)
    $rejected=$false
    try { $root.CheckChrome() } catch { $rejected=$true }
    if (!$rejected) { throw '同名应用按钮未拒绝' }
}
Assert-Chrome
