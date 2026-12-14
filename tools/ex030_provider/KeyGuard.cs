// 仅用于键盘探针。Qt 弹出菜单仍由主窗接键；移动框必须是同线程的有主模态窗口。
public static class Ex030KeyGuard {
    struct Input { public uint size, tick; }
    struct Gui {
        public uint size, flags;
        public IntPtr active, focus, capture, menu, moving, caret;
        public int left, top, right, bottom;
    }
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool GetGUIThreadInfo(uint id,ref Gui gui);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern IntPtr GetWindow(IntPtr hwnd,uint command);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool IsWindowEnabled(IntPtr hwnd);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr hwnd);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern uint GetDpiForWindow(IntPtr hwnd);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool GetLastInputInfo(ref Input input);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern short GetAsyncKeyState(int key);
    static bool Bound(IntPtr hwnd, uint pid, uint thread) {
        uint owner;
        return hwnd!=IntPtr.Zero && IsWindowVisible(hwnd) && GetDpiForWindow(hwnd)==96 &&
            GetWindowThreadProcessId(hwnd,out owner)==thread && owner==pid;
    }
    public static int OwnedDialog(IntPtr main,uint pid) {
        var dialog = GetForegroundWindow();
        uint owner;
        var thread = GetWindowThreadProcessId(main,out owner);
        if (owner!=pid || thread==0 || dialog==main || GetWindow(dialog,4)!=main ||
            !Bound(main,pid,thread) || !Bound(dialog,pid,thread) || IsWindowEnabled(main) || !IsWindowEnabled(dialog))
            throw new InvalidOperationException("原主窗与当前移动框归属不符");
        return dialog.ToInt32();
    }
    public static long Before(string key,IntPtr hwnd,IntPtr main,IntPtr popup,uint pid,uint thread,long start,uint tick) {
        var gui = new Gui { size=(uint)System.Runtime.InteropServices.Marshal.SizeOf(typeof(Gui)) };
        var input = new Input { size=8 };
        if (thread==0 || !Bound(main,pid,thread) || !Bound(hwnd,pid,thread) || !IsWindowEnabled(hwnd) ||
            GetWindow(main,4)!=IntPtr.Zero || !GetGUIThreadInfo(thread,ref gui) ||
            gui.focus!=hwnd || gui.active!=hwnd || gui.menu!=IntPtr.Zero || gui.moving!=IntPtr.Zero ||
            (gui.flags&30)!=0 || (gui.capture!=IntPtr.Zero && gui.capture!=popup)) return 0;
        if (key=="tab") {
            if (hwnd==main || GetWindow(hwnd,4)!=main || IsWindowEnabled(main)) return 0;
        } else if (hwnd!=main) return 0;
        if (key=="t" && (popup==main || !Bound(popup,pid,thread) || !IsWindowEnabled(popup) || GetWindow(popup,4)!=IntPtr.Zero)) return 0;
        foreach (int k in new int[]{1,2,4,5,6,9,16,17,18,77,84,91,92}) if (GetAsyncKeyState(k)<0) return 0;
        if (!GetLastInputInfo(ref input) || input.tick!=tick || GetForegroundWindow()!=hwnd) return 0;
        long now = System.Diagnostics.Stopwatch.GetTimestamp();
        return start>0 && now>=start && now-start<System.Diagnostics.Stopwatch.Frequency/2 ? now : 0;
    }
}
