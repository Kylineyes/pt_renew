    // 只观察原线程、同批窗口与自然前景；没有激活、等待恢复或备用输入。
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern IntPtr GetAncestor(IntPtr hwnd,uint flags);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool IsWindow(IntPtr hwnd);
    delegate bool TransitionWindowCallback(IntPtr hwnd,IntPtr data);
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern bool EnumThreadWindows(uint thread,TransitionWindowCallback callback,IntPtr data);

    public static uint TransitionThread(IntPtr hwnd,IntPtr main,IntPtr control,IntPtr first,uint pid,int stage) {
        if (stage<0 || stage>2 || main==control || first==main || first==control || first==IntPtr.Zero ||
            (stage==0 ? hwnd!=first : IsWindow(first)) || (stage==1 ? hwnd!=control : hwnd==control || hwnd==main) ||
            (stage==2 && hwnd==first)) return 0;
        uint owner;
        var thread = GetWindowThreadProcessId(main,out owner);
        if (owner!=pid || thread==0 || !Bound(main,pid,thread) || !Bound(control,pid,thread) || !Bound(hwnd,pid,thread) ||
            GetAncestor(main,2)!=main || GetAncestor(control,2)!=control || GetAncestor(hwnd,2)!=hwnd ||
            GetWindow(main,4)!=IntPtr.Zero || GetWindow(control,4)!=IntPtr.Zero || !IsWindowEnabled(hwnd)) return 0;
        bool modal = stage!=1;
        if (IsWindowEnabled(main)==modal || IsWindowEnabled(control)==modal ||
            (modal && GetWindow(hwnd,4)!=main)) return 0;
        if (!EnumThreadWindows(thread,(h,unused) => h==main || h==control || h==hwnd || !IsWindowVisible(h),IntPtr.Zero))
            return 0;
        var gui = new Gui { size=(uint)System.Runtime.InteropServices.Marshal.SizeOf(typeof(Gui)) };
        if (!GetGUIThreadInfo(thread,ref gui) || gui.active!=hwnd || gui.focus!=hwnd || gui.capture!=IntPtr.Zero ||
            gui.menu!=IntPtr.Zero || gui.moving!=IntPtr.Zero || (gui.flags&30)!=0 || GetForegroundWindow()!=hwnd ||
            (stage!=0 && IsWindow(first))) return 0;
        return thread;
    }
