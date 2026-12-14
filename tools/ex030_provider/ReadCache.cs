// 只在本批固定窗口内允许无值的系统标题栏缺 30019。未知与显式 false 不合并。
public sealed partial class Ex030Node {
    static bool? ReadPassword(Hashtable data) {
        if (data.Contains(E.IsPasswordProperty.Id)) return Required<bool>(data,E.IsPasswordProperty);
        if (Available(data,E.IsValuePatternAvailableProperty) || Available(data,E.IsRangeValuePatternAvailableProperty) ||
            Available(data,E.IsTextPatternAvailableProperty) || data.Contains(ValuePattern.ValueProperty.Id) ||
            data.Contains(RangeValuePattern.ValueProperty.Id) || data.Contains(RangeValuePattern.IsReadOnlyProperty.Id) ||
            data.Contains(E.NativeWindowHandleProperty.Id) || data.Contains(E.ClassNameProperty.Id))
            throw new InvalidOperationException("缺少密码标志的节点有值、模式、原生句柄或类名");
        return null;
    }

    // 先查整棵树的角色和父子关系，再允许交给渲染器；同名应用按钮不适用。
    public void CheckChrome() {
        CheckChrome(0,new HashSet<string>());
    }
    void CheckChrome(int parent, HashSet<string> seen) {
        int role = -1;
        if (parent == 0 && ControlType == ControlType.Window &&
            (AutomationId == "QApplication.mainWindow" || AutomationId == "QApplication.moveTrackDialog")) role = 1;
        if (parent == 1 && ControlType == ControlType.TitleBar && AutomationId == "TitleBar") role = 2;
        if (parent == 2 && ControlType == ControlType.MenuBar && AutomationId == "SystemMenuBar") role = 3;
        if (parent == 3 && ControlType == ControlType.MenuItem && AutomationId == "Item 1") role = 4;
        if (parent == 2 && ControlType == ControlType.Button &&
            (AutomationId == "Minimize" || AutomationId == "Maximize" || AutomationId == "Close")) role = 4;
        if ((role >= 2 && !seen.Add(AutomationId)) || (!IsPassword.HasValue && (role < 2 ||
            (role == 4 && Children.Count != 0)))) throw new InvalidOperationException("标题栏结构重复或缺少必要密码标志");
        foreach (var child in Children) child.CheckChrome(role,seen);
    }
    static Ex030Node ReadCached(E root, int pid, int maxDepth, int maxNodes) {
        var tree = Visit(root,pid,0,maxDepth,maxNodes,new HashSet<string>());
        tree.CheckChrome();
        return tree;
    }
}
