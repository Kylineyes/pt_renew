// 保留实时根、缓存根、实时根的独立检查。每次调用现读，不在两帧之间保存 UIA 元素。
public static class TransitionRead {
    public static void Root(E root, int pid, IntPtr hwnd, string path, string cls) {
        if (root == null || root.Current.ProcessId != pid || root.Current.NativeWindowHandle != hwnd.ToInt64() ||
            root.Current.AutomationId != path || root.Current.ClassName != cls ||
            !root.Current.IsEnabled || root.Current.IsOffscreen)
            throw new InvalidOperationException("转场实时窗口根不符");
    }

    public static object Tree(E root, int pid, IntPtr hwnd, string path, string cls,
                              int depth, int nodes, double x, double y) {
        Root(root,pid,hwnd,path,cls);
        var tree = Ex030Node.Capture(root,pid,depth,nodes);
        if (tree.AutomationId != path || tree.ClassName != cls || !tree.IsEnabled ||
            tree.NativeWindowHandle != hwnd.ToInt64()) throw new InvalidOperationException("转场缓存根不符");
        return tree.Render(x,y);
    }

    public static bool Matches(int actual, int pid, string name, string expected, bool allowDiscard,
                               string path, string button, string cls, bool enabled, bool offscreen,
                               bool focused, bool password) {
        return actual == pid && (name == expected || (allowDiscard && expected == "取消" && name == "放弃更改")) &&
               path == button && cls == "QPushButton" && enabled && !offscreen && focused && !password;
    }

    public static E Focus(int pid, string expected, bool allowDiscard, string button) {
        var e = E.FocusedElement;
        if (e == null || !Matches(e.Current.ProcessId,pid,e.Current.Name,expected,allowDiscard,
            e.Current.AutomationId,button,e.Current.ClassName,e.Current.IsEnabled,e.Current.IsOffscreen,
            e.Current.HasKeyboardFocus,e.Current.IsPassword))
            throw new InvalidOperationException("自然焦点不是本阶段预定按钮");
        return e;
    }
}
