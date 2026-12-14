"""Read actual Manager and wallpaper pixels from the v0.7.0 build at fixed preset epochs."""
import argparse
import ctypes as c
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from PIL import Image
from desktop_probe import api, find, ptr, user, view_windows, w
from manager_integration import command, find_child, get_control, includes, post, raw_pipe, send, set_text, until
from offset_preview import client_rect
from planet_desktop import read_window
from portable_release import select, state


PRESETS = [
    ("mercury", "Mercury – Cratered World", 1), ("venus", "Venus – Cloud Veil", 2),
    ("earth", "Earth – Blue Marble (Cosmic Explorer)", 3), ("mars", "Mars – Red Planet", 5),
    ("jupiter", "Jupiter – Great Red Spot", 6), ("saturn", "Saturn – Ringed Giant", 7),
    ("uranus", "Uranus – Ice Giant", 8), ("neptune", "Neptune – Deep Blue", 9),
    ("moon", "Moon – Lunar Maria", 4), ("sun", "Sun – Photosphere", 0),
]


def capture_preview(ui):
    preview = until(lambda: find_child(ui, None, "STATIC", "ASCII preview"), "missing native preview")
    bounds = w.RECT()
    assert client_rect(preview, c.byref(bounds))
    return read_window(preview, bounds.right, bounds.bottom)


def save_desktop(runtime, out, filename="saturn-desktop.png", minimum_content=3):
    views = sorted(raw_pipe("GetTopology")["views"], key=lambda row: row["desktop"][0])
    surfaces = sorted(view_windows(runtime.pid))
    assert [list(rect) for rect, _ in surfaces] == [v["desktop"] for v in views]
    assert len(surfaces) == 3 and views[-1]["dpi"] == 144, "expected the calibrated desk"
    boxes = [v["world"] for v in views]
    x0, y0 = min(r[0] for r in boxes), min(r[1] for r in boxes)
    width = max(r[2] for r in boxes)-x0
    height = max(r[3] for r in boxes)-y0
    mosaic = Image.new("RGB", (round(width/3), round(height/3)))
    content = 0
    for ((left,top,right,bottom), hwnd), box in zip(surfaces, boxes):
        image = read_window(hwnd,right-left,bottom-top)
        content += len(image.getcolors(1000000) or []) > 2
        l,t,r,b = box
        thumbnail = image.resize((round((r-l)/3),round((b-t)/3)),Image.Resampling.LANCZOS)
        mosaic.paste(thumbnail,(round((l-x0)/3),round((t-y0)/3)))
    assert content >= minimum_content, f"Only {content} wallpaper outputs contained rendered detail"
    mosaic.save(out/filename)
    return [{"world": v["world"], "desktop": v["desktop"], "dpi": v["dpi"]} for v in views]


def validate(folder, out, expose):
    api(user,"SetProcessDpiAwarenessContext",w.BOOL,ptr)(-4)
    assert not find("PaperEngine.Spanning.Controller",None) and not find("PaperEngine.Manager",None)
    profile = Path(__file__).resolve().parents[2]/"examples"/"calibration-27g2g8-wave.json"
    out.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        tmp = Path(temp)
        runtime = subprocess.Popen([folder/"PaperEngine.exe","--config",profile,"--log",out/"wallpaper.log"])
        manager = exposure = None
        try:
            until(lambda: state().get("sessionOnly"),"session-only runtime")
            initial_topology = raw_pipe("GetTopology")["views"]
            if expose:
                until(lambda: len(view_windows(runtime.pid))==3,"wallpaper surfaces")
                exposure = subprocess.Popen([sys.executable,Path(__file__).with_name("expose_desktop.py"),
                                             str(runtime.pid),tmp,"60"])
                until(lambda: (tmp/"expose.ready").exists(),"desktop exposure")
            manager = subprocess.Popen([folder/"PaperEngine.Manager.exe"])
            ui = until(lambda: find("PaperEngine.Manager",None),"Manager")
            until(lambda: includes(ui,"Desktop verbunden"),"Runtime IPC")
            select(ui,PRESETS[0][1])
            capture_preview(ui)
            command(ui,100)  # Freeze the preview clock so each builtin opens at its stored pose.
            time.sleep(.2)
            atlas = Image.new("RGB",(810,349),(5,10,20))
            topology = None
            for index,(key,title,body) in enumerate(PRESETS):
                select(ui,title)
                time.sleep(.45)
                frame = capture_preview(ui)
                assert len(frame.getcolors(100000) or [])>12, title+" did not render"
                frame.save(out/f"{key}-manager.png")
                tile = frame.crop((frame.width//2-108,frame.height//2-106,
                                   frame.width//2+108,frame.height//2+106)).resize((162,159))
                atlas.paste(tile,((index%5)*162, (index//5)*190))
                if key!="saturn":
                    continue
                rev = state()["configRevision"]
                command(ui,109)
                applied = until(lambda: (s:=state()).get("configRevision",0)>rev and s,"Saturn Apply")
                assert applied["config"]["animation"]["focusBody"]==body and applied["sessionOnly"]
                time.sleep(.7)
                topology = save_desktop(runtime,out)
                animation = applied["config"]["animation"]
                yaw, pitch = map(math.radians,(animation["yaw"],animation["pitch"]))
                camera = (math.cos(pitch)*math.sin(yaw), math.sin(pitch), -math.cos(pitch)*math.cos(yaw))
                ra, dec, eps = map(math.radians,(40.589,83.537,23.4393))
                x,y,z = math.cos(dec)*math.cos(ra),math.cos(dec)*math.sin(ra),math.sin(dec)
                pole = (x,z*math.cos(eps)-y*math.sin(eps),y*math.cos(eps)+z*math.sin(eps))
                dot = sum(a*b for a,b in zip(camera,pole))
                reflected = tuple(a-2*dot*b for a,b in zip(camera,pole))
                azimuth = math.degrees(math.atan2(reflected[0],-reflected[2]))
                altitude = math.degrees(math.asin(reflected[1]))
                for field,value in ((2,azimuth),(3,altitude)):
                    selector = get_control(ui,129)
                    send(selector,0x14e,field,0)
                    send(ui,0x111,129 | 1 << 16,selector)
                    set_text(get_control(ui,130),str(value))
                    time.sleep(.17)
                time.sleep(.45)
                under = capture_preview(ui)
                assert under.tobytes()!=frame.tobytes() and len(under.getcolors(100000) or [])>12
                under.save(out/"saturn-under-manager.png")
            atlas.save(out/"planetary-gallery.png")
            assert topology and raw_pipe("GetTopology")["views"]==initial_topology
            (out/"results.json").write_text(json.dumps(dict(presets=len(PRESETS), topology=topology),indent=2),
                                            encoding="utf8")
            print(f"{len(PRESETS)} native Manager previews, Saturn Apply and {len(topology)} calibrated wallpaper surfaces.")
        finally:
            try:
                if manager and manager.poll() is None:
                    if ui:=find("PaperEngine.Manager",None):
                        post(ui,0x10,0,0)
                    manager.wait(6)
            finally:
                try:
                    if runtime.poll() is None:
                        subprocess.run([folder/"PaperEngine.exe","--stop"],check=True,timeout=6)
                        runtime.wait(6)
                finally:
                    if exposure:
                        (tmp/"expose.stop").touch()
                        exposure.wait(6)


if __name__=="__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder",type=Path)
    parser.add_argument("out",type=Path)
    parser.add_argument("--show-desktop",action="store_true")
    args = parser.parse_args()
    validate(args.folder.resolve(),args.out.resolve(),args.show_desktop)
