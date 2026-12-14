    // 仅见证原主窗、自然前景及原线程焦点，不激活任何窗口。
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern IntPtr GetAncestor(IntPtr hwnd,uint flags);
    public static uint FinishThread(IntPtr hwnd,IntPtr main,uint pid,bool business) {
        uint owner;
        var thread = GetWindowThreadProcessId(main,out owner);
        var gui = new Gui { size=(uint)System.Runtime.InteropServices.Marshal.SizeOf(typeof(Gui)) };
        if (owner!=pid || thread==0 || hwnd==main || GetAncestor(hwnd,2)!=hwnd || GetAncestor(main,2)!=main ||
            !Bound(main,pid,thread) || !Bound(hwnd,pid,thread) || !IsWindowEnabled(hwnd) ||
            GetWindow(main,4)!=IntPtr.Zero || !GetGUIThreadInfo(thread,ref gui) ||
            gui.active!=hwnd || gui.focus!=hwnd || gui.capture!=IntPtr.Zero || gui.menu!=IntPtr.Zero ||
            gui.moving!=IntPtr.Zero || (gui.flags&30)!=0 || GetForegroundWindow()!=hwnd) return 0;
        if (business ? GetWindow(hwnd,4)!=IntPtr.Zero || !IsWindowEnabled(main) :
            GetWindow(hwnd,4)!=main || IsWindowEnabled(main)) return 0;
        return thread;
    }
