// 仅供独立选线校准器。任何未知都拒绝；只查当前目标，不获取其它应用的信息。
public static class Ex030Foreground {
    [System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential)]
    struct Point { public int x,y; }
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
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern uint GetDpiForWindow(IntPtr hwnd);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern IntPtr WindowFromPoint(Point p);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool GetCursorPos(out Point p);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool GetLastInputInfo(ref Input input);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern short GetAsyncKeyState(int key);

    public static bool Fresh(long start,long now) {
        return start>0 && now>=start && now-start < System.Diagnostics.Stopwatch.Frequency/2;
    }
    public static bool Check(IntPtr hwnd, uint pid, uint thread, int x, int y,
                             long start, uint tick, bool moved) {
        var gui = new Gui { size=(uint)System.Runtime.InteropServices.Marshal.SizeOf(typeof(Gui)) };
        var last = new Input { size=8 };
        uint owner;
        Point p = new Point { x=x,y=y };
        if (thread==0 || GetWindowThreadProcessId(hwnd,out owner)!=thread || owner!=pid ||
            GetForegroundWindow()!=hwnd || GetWindow(hwnd,4)!=IntPtr.Zero || !IsWindowEnabled(hwnd) ||
            GetDpiForWindow(hwnd)!=96 || WindowFromPoint(p)!=hwnd || !GetGUIThreadInfo(thread,ref gui) ||
            gui.active!=hwnd || gui.focus!=hwnd || gui.capture!=IntPtr.Zero || gui.menu!=IntPtr.Zero ||
            gui.moving!=IntPtr.Zero || (gui.flags & 30)!=0) return false;
        foreach (int key in new int[]{1,2,4,5,6,16,17,18,91,92}) if (GetAsyncKeyState(key)<0) return false;
        if (moved && (!GetCursorPos(out p) || p.x!=x || p.y!=y)) return false;
        return GetLastInputInfo(ref last) && tick==last.tick && GetForegroundWindow()==hwnd &&
               Fresh(start,System.Diagnostics.Stopwatch.GetTimestamp());
    }
}
