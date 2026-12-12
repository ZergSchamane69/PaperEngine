"""Capture native HWND pixels at repeatable planet poses on the calibrated desk.
Run from the repo root with both PaperEngine processes closed. Pillow is test-only.
"""
import ctypes as c
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from PIL import Image

from desktop_probe import api, find, ptr, user, view_windows, w
from manager_integration import find_child, get_control, includes, post, raw_pipe, send, until
from offset_preview import capture, client_rect


PROFILES = {
    "blaue-stunde": (dict(cameraDistance=4.35, framingX=.455, lightAzimuth=-45, ambient=.085),
                     "#ABD8E7", "#060A12"),
    "nachtpassage": (dict(cameraDistance=4.25, cameraFov=46, framingX=.715, lightAzimuth=108,
                          lightElevation=8, ambient=.07, starCount=1536, orbitSpeed=.022), "#E8D7A7", "#090910"),
}


def read_window(hwnd, width, height):
    pixels = capture(hwnd, width, height)[1]
    return Image.frombytes("RGB", (width, height), pixels, "raw", "BGRX")


def select_preset(root, title):
    listing = until(lambda: get_control(root,101) if send(get_control(root,101),0x1004,0,0)>0 else None,
                    "library did not load")
    post(listing,0x100,0x24,0)
    for _ in range(send(listing,0x1004,0,0)):
        time.sleep(.09)
        if includes(root,title):
            return
        post(listing,0x100,0x28,0)
    raise AssertionError(f"Missing {title}")


def record(exe, manager, out):
    project = Path(__file__).resolve().parents[1]
    profile = project/"examples"/"calibration-27g2g8-wave.json"
    base = json.loads(profile.read_text(encoding="utf8"))
    report = {"profileSHA256":hashlib.sha256(profile.read_bytes()).hexdigest(),
              "runtimeSHA256":hashlib.sha256(exe.read_bytes()).hexdigest(),"scenes":{}}
    with tempfile.TemporaryDirectory() as temp:
        config = Path(temp)/"wallpaper.json"
        log = Path(temp)/"runtime.log"

        def capture_scene(key, values, fg, bg, variant=0):
            assert not find("PaperEngine.Spanning.Controller",None)
            document = dict(base,schemaVersion=2,animation=dict(type="planet",generatorVersion=1,**values),
                            palette=dict(foreground=fg,background=bg))
            config.write_text(json.dumps(document),encoding="utf8")
            process = subprocess.Popen([exe,"--config",config,"--log",log])
            ui_process = None
            try:
                until(lambda:log.exists() and "ready mode=wallpaper views=3" in log.read_text(encoding="utf8"),
                      "runtime did not attach to three wallpaper surfaces")
                views = sorted(view_windows(process.pid))
                assert len(views)==3
                physical = sorted(raw_pipe("GetTopology")["views"],key=lambda row:row["desktop"][0])
                assert [list(rect) for rect,_ in views]==[row["desktop"] for row in physical]
                time.sleep(.15)
                frames = [read_window(hwnd,r-l,b-t) for (l,t,r,b),hwnd in views]
                evidence = [hashlib.sha256(img.tobytes()).hexdigest() for img in frames]
                assert sum(len(img.getcolors(maxcolors=20000) or ())>2 for img in frames)==3
                if key in report["scenes"]:
                    assert evidence==report["scenes"][key]["pixelSHA256"],f"Unstable native pixels for {key}"
                    report["scenes"][key]["identicalRepeat"]=True
                    return
                report["scenes"][key] = dict(pixelSHA256=evidence, world=[row["world"] for row in physical],
                                              configuration=document, identicalRepeat=False)
                boxes = [row["world"] for row in physical]
                x0=min(box[0] for box in boxes)
                y0=min(box[1] for box in boxes)
                montage = Image.new("RGB",(round((max(box[2] for box in boxes)-x0)/4),
                                            round((max(box[3] for box in boxes)-y0)/4)))
                for (l,t,r,b),img in zip(boxes,frames):
                    crop = img.resize((round((r-l)/4),round((b-t)/4)),Image.Resampling.LANCZOS)
                    montage.paste(crop,(round((l-x0)/4),round((t-y0)/4)))
                montage.save(out/(key+"-desktop.png"))
                if variant:
                    for label,img in zip(("portrait","mitte","lg"),frames):
                        img.save(out/(key+"-"+label+".png"))
                if key not in PROFILES: return
                ui_process = subprocess.Popen([manager])
                root = until(lambda:find("PaperEngine.Manager",None),"Manager did not start")
                until(lambda:includes(root,"Desktop verbunden"),"Manager did not connect")
                select_preset(root,"Blaue Stunde" if key=="blaue-stunde" else "Nachtpassage")
                time.sleep(.5)
                preview = until(lambda:find_child(root,None,"STATIC","ASCII preview"),"Preview absent")
                rect = w.RECT()
                assert client_rect(preview,c.byref(rect))
                first = read_window(preview,rect.right,rect.bottom)
                until(lambda:read_window(preview,rect.right,rect.bottom).tobytes()!=first.tobytes(),
                      "Preset preview did not animate")
                first.save(out/(key+"-manager.png"))
            finally:
                if ui_process and ui_process.poll() is None:
                    if root:=find("PaperEngine.Manager",None): post(root,0x10,0,0)
                    assert ui_process.wait(6)==0
                if process.poll() is None:
                    subprocess.run([exe,"--stop"],check=True,timeout=6)
                assert process.wait(6)==0
                log.unlink(missing_ok=True)

        for key,(settings,fg,bg) in PROFILES.items():
            stable = dict(settings,rotation=0,orbitSpeed=0)
            capture_scene(key,stable,fg,bg)
            capture_scene(key,stable,fg,bg)
        for key,framing in (("naht-portrait",.205),("naht-lg",.58)):
            capture_scene(key,dict(rotation=0,orbitSpeed=0,framingX=framing,lightAzimuth=-32,
                                   lightElevation=23), "#ABD8E7", "#060A12",1)
    (out/"native-references.json").write_text(json.dumps(report,indent=2),encoding="utf8")


if __name__=="__main__":
    api(user,"SetProcessDpiAwarenessContext",w.BOOL,ptr)(-4)
    executable,ui,output = [Path(argument).resolve() for argument in sys.argv[1:]]
    if find("PaperEngine.Manager",None) or find("PaperEngine.Spanning.Controller",None):
        raise SystemExit("Close PaperEngine before running the native capture.")
    output.mkdir(parents=True,exist_ok=True)
    record(executable,ui,output)
