"""Exercise the actual galactic target controls and native wallpaper input on an available desk."""
import ctypes as c
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageGrab
from desktop_interaction import (cursor_get, cursor_to, foreground, get_fg, hotkey, keys, mouse,
                                 name, native, scene_bounds, shell, visible_root)
from desktop_probe import api, find, user, view_windows, window_rect, w, ptr
from manager_integration import command, find_child, get_control, includes, post, raw_pipe, send, show, until
from planetary_visuals_desktop import capture_preview
from planet_desktop import read_window
from portable_release import state

ROOT = Path(__file__).resolve().parents[1]
TARGETS = ((1, "neighborhood"), (2, "inside"), (3, "milky-way"), (4, "local-group"), (5, "andromeda"))

def group_m31(views):
    # Independent projection of the two rounded catalogue centres from the Local Group preset.
    def center(ra, dec, pc):
        a,b,e=map(math.radians,(ra,dec,23.439291111))
        x,y,z=math.cos(b)*math.cos(a),math.cos(b)*math.sin(a),math.sin(b)
        return (pc*x,pc*(z*math.cos(e)-y*math.sin(e)),pc*(y*math.cos(e)+z*math.sin(e)))
    m31=center(10.685,41.269,770000.)
    mw=center(266.405,-28.936,8200.)
    offset=[(a-b)*.5 for a,b in zip(m31,mw)]
    yaw,pitch=map(math.radians,(52,59))
    radial=(math.cos(pitch)*math.sin(yaw),math.sin(pitch),-math.cos(pitch)*math.cos(yaw))
    right=(math.cos(yaw),0,math.sin(yaw))
    up=(-math.sin(yaw)*math.sin(pitch),math.cos(pitch),math.cos(yaw)*math.sin(pitch))
    def dot(v): return sum(a*b for a,b in zip(offset,v))
    l,t,r,b=scene_bounds(views)
    f=(b-t)/2/math.tan(math.radians(24))
    depth=10**19.5/(149597870.7*206264.80624709636)-dot(radial)
    return ((l+r)/2+f*dot(right)/depth,(t+b)/2-f*dot(up)/depth)

def mosaic(runtime,views,out):
    surfaces=dict(view_windows(runtime.pid))
    assert len(views)==len(surfaces)==3 and max(v["dpi"] for v in views)==144
    l,t,r,b=scene_bounds(views)
    img=Image.new("RGB",(round((r-l)/3),round((b-t)/3)))
    varied=0
    for v in views:
        rect=tuple(v["desktop"]);x,y,rr,bb=v["world"]
        pixels=read_window(surfaces[rect],rect[2]-rect[0],rect[3]-rect[1])
        varied+=int(pixels.convert("L").getextrema()[1]-pixels.convert("L").getextrema()[0]>4)
        img.paste(pixels.resize((round((rr-x)/3),round((bb-y)/3)),Image.Resampling.LANCZOS),(round((x-l)/3),round((y-t)/3)))
    assert varied, "all wallpaper outputs blank"
    img.save(out)
    return varied

def run(folder,out):
    api(user,"SetProcessDpiAwarenessContext",w.BOOL,ptr)(-4)
    assert not find("PaperEngine.Manager",None) and not find("PaperEngine.Spanning.Controller",None)
    out.mkdir(parents=True,exist_ok=True)
    profile=ROOT/"examples/calibration-27g2g8-wave.json"
    runtime=subprocess.Popen([folder/"PaperEngine.exe","--config",profile,"--log",out/"desktop.log"])
    manager=exposure=None
    old=w.POINT();cursor_get(c.byref(old))
    with tempfile.TemporaryDirectory() as tmp:
        temp=Path(tmp)
        try:
            until(lambda:state().get("sessionOnly"),"private test session")
            views=raw_pipe("GetTopology")["views"]
            until(lambda:len(view_windows(runtime.pid))==3,"three live outputs")
            exposure=subprocess.Popen([sys.executable,Path(__file__).with_name("expose_desktop.py"),str(runtime.pid),tmp,"165"])
            until(lambda:(temp/"expose.ready").exists(),"exposed desktop")
            manager=subprocess.Popen([folder/"PaperEngine.Manager.exe"])
            ui=until(lambda:find("PaperEngine.Manager",None),"manager")
            api(user,"SetWindowPos",w.BOOL,ptr,ptr,c.c_int,c.c_int,c.c_int,c.c_int,w.UINT)(ui,-1,100,60,1300,890,0x0040)
            until(lambda:includes(ui,"Desktop verbunden"),"manager connection")
            command(ui,144)
            until(lambda:includes(ui,"Cosmic Explorer"),"explorer")
            box=get_control(ui,139)
            assert send(box,0x146,0,0)>=20
            def focus(id):
                send(box,0x14e,9+id,0); command(ui,140)
                until(lambda:includes(ui,"Kameraabstand"),"galactic inspector")
            def apply(target):
                rev=state()["configRevision"];command(ui,109)
                until(lambda:(s:=state()).get("configRevision",0)>rev and s["config"]["animation"].get("galacticTarget",0)==target,"confirmed target")
            for target,key in TARGETS:
                focus(target)
                time.sleep(6.6)
                image=capture_preview(ui)
                assert image.convert("L").getextrema()[1]-image.convert("L").getextrema()[0]>9,key
                image.save(out/(key+"-preview.png"))
                if target==2:
                    apply(2);show(ui,6);time.sleep(7.)
                    assert mosaic(runtime,views,out/"inside-desktop.png")==3,"interior band missing from an output"
                    show(ui,9)
                if target==5:
                    preview=find_child(ui,None,"STATIC","ASCII preview")
                    client=w.RECT();assert user.GetClientRect(preview,c.byref(client))
                    center=(client.bottom//2<<16)|(client.right//2)
                    send(preview,0x201,1,center);send(preview,0x202,0,center)
                    until(lambda:includes(ui,"Ausgewählt · Andromeda"),"M31 preview picking")
                    rect=w.RECT();assert window_rect(ui,c.byref(rect))
                    ImageGrab.grab((rect.left,rect.top,rect.right,rect.bottom),all_screens=True).save(out/"andromeda-manager.png")
            focus(4);apply(4);show(ui,6);time.sleep(6.8)
            varied=mosaic(runtime,views,out/"local-group-desktop.png")
            x,y=group_m31(views)
            v=next(v for v in views if v["world"][0]<=x<v["world"][2] and v["world"][1]<=y<v["world"][3])
            point=native(v,x,y)
            foreground(shell());time.sleep(.18)
            if name(get_fg()) not in ("Progman","WorkerW"):
                candidates=[native(v,v["world"][0]+(v["world"][2]-v["world"][0])*fx,v["world"][1]+(v["world"][3]-v["world"][1])*.71) for v in views for fx in (.78,.5,.3)]
                gap=next(p for p in candidates if name(visible_root(p)) in ("Progman","WorkerW"))
                cursor_to(*gap);mouse(2,0,0,0,0);mouse(4,0,0,0,0)
                until(lambda:name(get_fg()) in ("Progman","WorkerW"),"shell focus")
            hotkey();until(lambda:state().get("desktopInteraction"),"desktop input")
            assert name(visible_root(point))=="PaperEngine.Desktop.Input"
            cursor_to(*point)
            for _ in range(2):
                mouse(2,0,0,0,0);mouse(4,0,0,0,0);time.sleep(.07)
            until(lambda:state()["config"]["animation"].get("galacticTarget")==5,"M31 desktop double click")
            keys(0x1b);time.sleep(6.8)
            mosaic(runtime,views,out/"andromeda-desktop.png")
            show(ui,9);command(ui,141);apply(0)
            assert state()["config"]["animation"]["focusBody"]==3
            print(f"Five views, physical M31 pick, Earth return. Three surfaces, {varied} with visible Local Group detail.",flush=True)
            if send(box,0x146,0,0)>=24:
                focus(11)
                until(lambda:includes(ui,"Hypothetische Darstellung"),"M31 system provenance")
                time.sleep(7)
                capture_preview(ui).save(out/"m31-system-preview.png")
                for target,kind in ((12,"Felswelt"),(13,"Eiswelt"),(14,"Gasriese")):
                    focus(target)
                    until(lambda:includes(ui,kind) and includes(ui,"Nicht beobachtet"),"model world provenance")
                    time.sleep(6.7)
                    image=capture_preview(ui)
                    assert image.convert("L").getextrema()[1]-image.convert("L").getextrema()[0]>28,kind
                    image.save(out/(kind.lower()+"-preview.png"))
                rect=w.RECT();assert window_rect(ui,c.byref(rect))
                ImageGrab.grab((rect.left,rect.top,rect.right,rect.bottom),all_screens=True).save(out/"gasriese-manager.png")
                apply(14);show(ui,6);time.sleep(7)
                assert mosaic(runtime,views,out/"gasriese-desktop.png")
                show(ui,9);command(ui,141);apply(0)
                assert state()["config"]["animation"]["focusBody"]==3
                print("M31 system, three labeled model worlds, application on the physical desk, Earth return.",flush=True)
        finally:
            if state().get("desktopInteraction"): keys(0x1b)
            cursor_to(old.x,old.y)
            if exposure:
                (temp/"expose.stop").touch();exposure.wait(5)
            if runtime.poll() is None: subprocess.run([folder/"PaperEngine.exe","--stop"],check=True,timeout=8)
            runtime.wait(8)
            if manager and manager.poll() is None:
                if ui:=find("PaperEngine.Manager",None):post(ui,0x10,0,0)
                manager.wait(6)

if __name__=="__main__":
    run(*(Path(v).resolve() for v in sys.argv[1:]))
