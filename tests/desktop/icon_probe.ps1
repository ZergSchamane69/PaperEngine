param([Parameter(Mandatory)][long]$ListHwnd)
$ErrorActionPreference = 'Stop'
Add-Type -ReferencedAssemblies Accessibility -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using Accessibility;
public static class DesktopList {
    [DllImport("oleacc.dll")]
    static extern int AccessibleObjectFromWindow(IntPtr hwnd, uint objectId, ref Guid iid,
        [MarshalAs(UnmanagedType.Interface)] out IAccessible accessible);
    [DllImport("oleacc.dll")]
    static extern int AccessibleChildren(IAccessible container, int start, int count,
        [Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex=2)] object[] children, out int obtained);
    [DllImport("user32.dll")] static extern IntPtr WindowFromPoint(long point);
    [DllImport("user32.dll")] static extern bool IsChild(IntPtr parent, IntPtr child);
    [DllImport("user32.dll")] static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);

    public static string Verify(IntPtr list) {
        IntPtr dpi = SetThreadDpiAwarenessContext(new IntPtr(-4));
        try {
            IAccessible items;
            Guid iid = typeof(IAccessible).GUID;
            Marshal.ThrowExceptionForHR(AccessibleObjectFromWindow(list,0xfffffffc,ref iid,out items));
            var previous = new List<int>();
            int count = items.accChildCount, probe = -1;
            object[] ids = new object[count];
            Marshal.ThrowExceptionForHR(AccessibleChildren(items,0,count,ids,out count));
            Func<int,IAccessible> obj = i => ids[i] as IAccessible ?? items;
            Func<int,object> child = i => ids[i] is int ? ids[i] : (object)0;
            for (int i=0; i<count; ++i) {
                int state = Convert.ToInt32(obj(i).get_accState(child(i)));
                if ((state & 2) != 0) { previous.Add(i); continue; }
                if (probe >= 0 || (state & 0x18000) != 0) continue;
                int x,y,w,h;
                obj(i).accLocation(out x,out y,out w,out h,child(i));
                if (w<=0 || h<=0) continue;
                IntPtr hit = WindowFromPoint(((long)(y+h/2)<<32) | (uint)(x+w/2));
                if (hit == list || IsChild(list,hit)) probe=i;
            }
            if (probe<0) throw new Exception("No exposed icon for hit-testing among " + count);
            try {
                obj(probe).accSelect(2,child(probe));
                if ((Convert.ToInt32(obj(probe).get_accState(child(probe))) & 2)==0) throw new Exception("Selection failed");
            } finally {
                if (previous.Count==0) obj(probe).accSelect(16,child(probe));
                else {
                    obj(previous[0]).accSelect(2,child(previous[0]));
                    for(int i=1;i<previous.Count;++i) obj(previous[i]).accSelect(8,child(previous[i]));
                }
            }
            if ((Convert.ToInt32(obj(probe).get_accState(child(probe))) & 2)!=0) throw new Exception("Restore failed");
            return "Explorer icon hit-test, MSAA selection and restoration passed; items=" + count;
        } finally { SetThreadDpiAwarenessContext(dpi); }
    }
}
'@
[DesktopList]::Verify([IntPtr]$ListHwnd)

