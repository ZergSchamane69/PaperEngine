"""Short native acceptance on a desktop with the previous PaperEngine session closed."""
import argparse
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import subprocess
import time
import sys
import tempfile
from desktop_interaction import (foreground, shell, get_fg, hotkey, name, cursor_to, cursor_get,
                                 keys, mouse, visible_root, native, scene_bounds)
from manager_integration import raw_pipe

from PIL import ImageGrab
from desktop_probe import api, find, ptr, user, window_rect
from manager_integration import command, find_child, get_control, includes, post, send, set_text, text, until, show
from planetary_visuals_desktop import save_desktop
from portable_release import state


def run(folder, out, online, expose):
    assert not find("PaperEngine.Manager", None) and not find("PaperEngine.Spanning.Controller", None)
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    place = api(user, "SetWindowPos", w.BOOL, ptr, ptr, c.c_int, c.c_int, c.c_int, c.c_int, w.UINT)
    profile = Path(__file__).resolve().parents[2] / "examples/calibration-27g2g8-wave.json"
    out.mkdir(parents=True, exist_ok=True)
    exe = folder / "PaperEngine.exe"
    runtime = subprocess.Popen([exe, "--config", profile, "--log", out / "satellite-desktop.log"])
    manager = exposure = None
    tmp = tempfile.TemporaryDirectory()
    try:
        until(lambda: state().get("sessionOnly"), "isolated wallpaper")
        manager = subprocess.Popen([folder / "PaperEngine.Manager.exe"])
        ui = until(lambda: find("PaperEngine.Manager", None), "manager")
        place(ui, -1, 150, 65, 1300, 880, 0x0040)
        until(lambda: includes(ui, "Desktop verbunden"), "connected manager")
        command(ui, 144)
        until(lambda: includes(ui, "Cosmic Explorer"), "Explorer")
        command(ui, 152)
        dialog = until(lambda: find("#32770", "Satelliten · Erdumlaufbahnen"), "Satellitendialog")
        box = get_control(dialog, 731)
        def group(i):
            send(box, 0x14e, i, 0)
            send(dialog, 0x111, 731 | (1 << 16), box)
        def update():
            command(dialog, 736)
            until(lambda: text(get_control(dialog, 739)) and "Lade " not in text(get_control(dialog,739)),
                  "download did not finish", 75)
            print(text(get_control(dialog,739)), flush=True)
        if online:
            for i in [3, 4]:
                group(i)
                update()
                assert send(get_control(dialog,733),0x18b,0,0)>0, "missing navigation / Starlink data"
        group(1)
        if online:
            update()
        set_text(get_control(dialog,732),"25544")
        assert send(get_control(dialog,733),0x18b,0,0)==1, "ISS search"
        send(get_control(dialog,734),0x14e,2,0)
        command(dialog,1)
        until(lambda: not find("#32770","Satelliten · Erdumlaufbahnen"),"track action")
        until(lambda: includes(ui,"NORAD 25544") and includes(ui,"km/s"),"dynamic satellite readout")
        def apply():
            rev=state()["configRevision"]
            command(ui,109)
            return until(lambda: (s:=state()).get("configRevision",0)>rev and s,"confirmed Apply")
        s=apply()
        p=s["config"]["animation"]
        assert p["focusSatellite"]==25544 and p["satelliteGroup"]==1 and p["daysPerSecond"]==0 and not p["realTime"]
        print("ISS epoch",s["simulationDayTDB"],flush=True)
        instant=s["simulationDayTDB"]
        time.sleep(.4)
        assert state()["simulationDayTDB"]==instant
        rect=w.RECT()
        assert window_rect(ui,c.byref(rect))
        ImageGrab.grab((rect.left,rect.top,rect.right,rect.bottom),all_screens=True).save(out/"iss-manager.png")
        preview=find_child(ui,None,"STATIC","ASCII preview")
        client=w.RECT()
        assert user.GetClientRect(preview,c.byref(client))
        point=(client.bottom//2<<16)|(client.right//2)
        send(preview,0x201,1,point)
        send(preview,0x202,0,point)
        until(lambda: includes(ui,"Ausgewählt · ISS"),"preview pick")
        for button,sign in ((150,1),(148,-1)):
            set_text(get_control(ui,147),"1000")
            command(ui,button)
            a=apply()["simulationDayTDB"]
            time.sleep(.15)
            assert sign*(state()["simulationDayTDB"]-a)>.0002
        command(ui,151)
        assert apply()["config"]["animation"]["realTime"]
        command(ui,149)
        apply()
        show(ui,6)
        time.sleep(.7)
        if expose:
            exposure=subprocess.Popen([sys.executable,Path(__file__).with_name("expose_desktop.py"),str(runtime.pid),tmp.name,"35"])
            until(lambda:(Path(tmp.name)/"expose.ready").exists(),"temporary desktop exposure")
            time.sleep(.8)
        save_desktop(runtime,out,"iss-desktop.png")
        if expose:
            views=raw_pipe("GetTopology")["views"]
            l,t,r,b=scene_bounds(views)
            x,y=(l+r)/2,(t+b)/2
            view=next(v for v in views if v["world"][0]<=x<v["world"][2] and v["world"][1]<=y<v["world"][3])
            point=native(view,x,y)
            old=w.POINT();cursor_get(c.byref(old))
            try:
                foreground(shell())
                time.sleep(.15)
                if name(get_fg()) not in ("Progman","WorkerW"):
                    shell_point=None
                    for v in views:
                        left,top,right,bottom=v["desktop"]
                        for frac in (.76,.52,.33,.15):
                            p=(round(left+(right-left)*frac),round(top+(bottom-top)*.69))
                            if name(visible_root(p)) in ("Progman","WorkerW"):
                                shell_point=p;break
                        if shell_point:break
                    assert shell_point,"no visible shell point for input"
                    cursor_to(*shell_point);mouse(2,0,0,0,0);mouse(4,0,0,0,0)
                    until(lambda:name(get_fg()) in ("Progman","WorkerW"),"shell foreground")
                hotkey()
                until(lambda:state().get("desktopInteraction"),"desktop interaction")
                assert name(visible_root(point))=="PaperEngine.Desktop.Input"
                cursor_to(*point)
                for _ in range(2):
                    mouse(2,0,0,0,0);mouse(4,0,0,0,0);time.sleep(.07)
                until(lambda:state().get("selectedBody")==25554,"native desktop ISS pick")
            finally:
                if state().get("desktopInteraction"): keys(0x1b)
                cursor_to(old.x,old.y)
        show(ui,9)
        command(ui,141)
        until(lambda: includes(ui,"Durchmesser") and includes(ui,"Erde"),"return to Earth")
        assert apply()["config"]["animation"]["focusSatellite"]==0
        print("Preview pick, forward/backward clock, pause, real time, Earth return and three desktop surfaces passed.",flush=True)
    finally:
        if exposure:
            (Path(tmp.name)/"expose.stop").touch()
            exposure.wait(5)
        tmp.cleanup()
        if runtime.poll() is None: subprocess.run([exe,"--stop"],check=True,timeout=8)
        runtime.wait(8)
        if manager and manager.poll() is None:
            if ui:=find("PaperEngine.Manager",None): post(ui,0x10,0,0)
            try:manager.wait(5)
            except subprocess.TimeoutExpired:manager.terminate();manager.wait(3)


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("folder",type=Path)
    parser.add_argument("out",type=Path)
    parser.add_argument("--refresh",action="store_true")
    parser.add_argument("--expose",action="store_true")
    args=parser.parse_args()
    run(args.folder.resolve(),args.out.resolve(),args.refresh,args.expose)
