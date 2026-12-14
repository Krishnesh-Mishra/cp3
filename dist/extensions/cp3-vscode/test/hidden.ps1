# Run the real Electron host on an isolated, non-interactive Windows desktop.
# Never switch desktops or attach to the user's running editor.
param([string]$Node, [string]$Runner)
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @"
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
public static class TestDesktop {
    [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
    struct Startup {
        public int size;
        public string reserved, desktop, title;
        public int x, y, width, height, charsX, charsY, fill, flags;
        public short show, reservedSize;
        public IntPtr reservedBytes, stdin, stdout, stderr;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct ProcessInfo { public IntPtr process, thread; public int pid, tid; }
    [DllImport("user32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    static extern IntPtr CreateDesktop(string name, IntPtr device, IntPtr mode, int flags, int access, IntPtr security);
    [DllImport("user32.dll")] static extern bool CloseDesktop(IntPtr desktop);
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    static extern bool CreateProcess(string app, System.Text.StringBuilder command, IntPtr ps, IntPtr ts, bool inherit, int flags, IntPtr env, string cwd, ref Startup start, out ProcessInfo info);
    [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr handle, uint timeout);
    [DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr handle, out int exit);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
    public static int Run(string node, string runner) {
        string name = "cp3-tests-" + Guid.NewGuid().ToString("N");
        IntPtr desk = CreateDesktop(name, IntPtr.Zero, IntPtr.Zero, 0, 0x01ff, IntPtr.Zero);
        if (desk == IntPtr.Zero) throw new Win32Exception();
        try {
            Startup start = new Startup { size = Marshal.SizeOf(typeof(Startup)), desktop = name };
            ProcessInfo info;
            var cmd = new System.Text.StringBuilder("\"" + node + "\" \"" + runner + "\"");
            if (!CreateProcess(node, cmd, IntPtr.Zero, IntPtr.Zero, true, 0x08000000, IntPtr.Zero, null, ref start, out info))
                throw new Win32Exception();
            CloseHandle(info.thread);
            try {
                int exit;
                if (WaitForSingleObject(info.process, uint.MaxValue) != 0 || !GetExitCodeProcess(info.process, out exit))
                    throw new Win32Exception();
                return exit;
            } finally { CloseHandle(info.process); }
        } finally { CloseDesktop(desk); }
    }
}
"@
exit [TestDesktop]::Run($Node, $Runner)
