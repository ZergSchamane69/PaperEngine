"""Short native wheel sequence for the isolated rapid-zoom benchmark."""
import time
import ctypes as c
import sys
from desktop_interaction import foreground, shell, get_fg, name, visible_root, cursor_to, cursor_get, mouse, hotkey, keys, native
from desktop_probe import w, api, user, ptr
from manager_integration import raw_pipe, until
from portable_release import state

def run(approach=False):
    api(user,"SetProcessDpiAwarenessContext",w.BOOL,ptr)(-4)
    s=until(lambda:(v:=state()).get("sessionOnly") and v,"test runtime",12)
    animation=s["config"]["animation"]
    assert animation.get("galacticTarget")==11 if approach else animation["focusBody"]==3
    views=raw_pipe("GetTopology")["views"]
    started=time.monotonic()
    old=w.POINT();cursor_get(c.byref(old))
    try:
        # Wait until the measurement helper has exposed the wallpaper and taken its starting counters.
        time.sleep(2.5)
        foreground(shell())
        time.sleep(.15)
        candidates=[native(v,v["world"][0]+(v["world"][2]-v["world"][0])*fx,v["world"][1]+(v["world"][3]-v["world"][1])*.71) for v in views for fx in (.78,.5,.3,.13)]
        point=next(p for p in candidates if name(visible_root(p)) in ("Progman","WorkerW"))
        cursor_to(*point)
        if name(get_fg()) not in ("Progman","WorkerW"):
            mouse(2,0,0,0,0);mouse(4,0,0,0,0)
        hotkey();until(lambda:state().get("desktopInteraction"),"interaction")
        for _ in range(37 if approach else 45):
            mouse(0x800,0,0,(120 if approach else -480)&0xffffffff,0)
            time.sleep(.105 if approach else .095)
        zoom=state()["config"]["animation"]["logDistance"]
        assert zoom<8. if approach else zoom>18.,zoom
        print("Native wheel, final log10(km)",zoom,"elapsed",time.monotonic()-started)
    finally:
        if state().get("desktopInteraction"): keys(0x1b)
        cursor_to(old.x,old.y)
if __name__=="__main__":run("--approach" in sys.argv)
