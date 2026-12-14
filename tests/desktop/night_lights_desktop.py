"""Capture actual Explorer wallpaper surfaces and Manager preview at the same frozen epoch.
Run on the calibrated desk with existing PaperEngine processes closed. Pillow is test-only.
"""
import argparse
import ctypes as c
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageChops, ImageStat
from desktop_probe import api, find, ptr, user, view_windows, w
from manager_integration import command, find_child, get_control, includes, post, raw_pipe, send, set_text, until
from offset_preview import client_rect
from planet_desktop import read_window
from portable_release import select, state


def run(folder, out, show_desktop):
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    assert not find("PaperEngine.Manager", None) and not find("PaperEngine.Spanning.Controller", None)
    profile = Path(__file__).resolve().parents[2]/"examples"/"calibration-27g2g8-wave.json"
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        runtime = subprocess.Popen([folder/"PaperEngine.exe", "--config", profile, "--log", Path(tmp)/"app.log"])
        manager = exposure = None
        try:
            until(lambda: state().get("earthNightLightsV1"), "v0.6.0 runtime")
            assert state()["sessionOnly"]
            if show_desktop:
                until(lambda: len(view_windows(runtime.pid))==3, "wallpaper surfaces")
                exposure = subprocess.Popen([sys.executable, Path(__file__).with_name("expose_desktop.py"),
                                             str(runtime.pid), tmp, "45"])
                until(lambda: (Path(tmp)/"expose.ready").exists(), "desktop exposure")
            manager = subprocess.Popen([folder/"PaperEngine.Manager.exe"])
            ui = until(lambda: find("PaperEngine.Manager", None), "Manager")
            until(lambda: includes(ui, "Desktop verbunden"), "Manager IPC")
            select(ui, "Earth – City Lights")

            def field(index):
                box = get_control(ui, 129)
                send(box, 0x14e, index, 0)
                send(ui, 0x111, 129 | (1 << 16), box)
                return get_control(ui, 130)

            def apply():
                rev = state()["configRevision"]
                command(ui, 109)
                return until(lambda: (s := state()).get("configRevision", -1) > rev and s, "confirmed Apply")

            set_text(field(5), "0")
            time.sleep(.25)
            set_text(field(6), "0.3")
            time.sleep(.25)
            set_text(field(6), "0.29")
            time.sleep(.35)
            selected = apply()
            assert selected["presetId"] == "preset.solar.earth.city-lights"
            settings = selected["config"]["animation"]
            assert settings["daysPerSecond"] == 0 and abs(settings["epochDay"]-.29)<1e-10, settings
            topology = sorted(raw_pipe("GetTopology")["views"], key=lambda v: v["desktop"][0])
            surfaces = sorted(view_windows(runtime.pid))
            assert [list(r) for r,_ in surfaces] == [v["desktop"] for v in topology] and len(surfaces)==3
            boxes = [v["world"] for v in topology]
            x0, y0 = min(r[0] for r in boxes), min(r[1] for r in boxes)
            world_w = max(r[2] for r in boxes)-x0
            world_h = max(r[3] for r in boxes)-y0

            native_hashes = {}

            def capture(suffix):
                time.sleep(.7)
                preview = find_child(ui, None, "STATIC", "ASCII preview")
                rect = w.RECT()
                assert client_rect(preview, c.byref(rect)) and rect.right>0
                ui_image = read_window(preview, rect.right, rect.bottom)
                ui_image.save(out/f"manager-{suffix}.png")
                mosaic = Image.new("RGB", (round(world_w/3),round(world_h/3)))
                counts = []
                hashes = []
                for ((l,t,r,b), hwnd), box in zip(surfaces,boxes):
                    frame = read_window(hwnd,r-l,b-t)
                    counts.append(len(frame.getcolors(1000000) or []))
                    hashes.append(hashlib.sha256(frame.tobytes()).hexdigest())
                    # Archive native glyph pixels around the camera target as well as the scaled montage.
                    cx,cy = x0+world_w/2,y0+world_h/2
                    if box[0]<=cx<box[2] and box[1]<=cy<box[3]:
                        px = round((cx-box[0])*(r-l)/(box[2]-box[0]))
                        py = round((cy-box[1])*(b-t)/(box[3]-box[1]))
                        frame.crop((max(0,px-440),max(0,py-265),min(r-l,px+440),min(b-t,py+265))).save(
                            out/f"europe-{suffix}.png")
                    left,top,right,bottom = box
                    tile = frame.resize((round((right-left)/3),round((bottom-top)/3)),Image.Resampling.LANCZOS)
                    mosaic.paste(tile,(round((left-x0)/3),round((top-y0)/3)))
                assert all(n>2 for n in counts), counts
                mosaic.save(out/f"desktop-{suffix}.png")
                native_hashes[suffix] = dict(preview=hashlib.sha256(ui_image.tobytes()).hexdigest(), desktop=hashes)
                return ui_image,mosaic

            enabled = capture("on")
            field(9)
            checkbox = get_control(ui,133)
            assert send(checkbox,0xf0,0,0) == 1
            send(checkbox,0xf5,0,0)
            time.sleep(.3)
            assert state()["configRevision"] == selected["configRevision"], "preview edit escaped to desktop"
            disabled = apply()["config"]["animation"]
            assert disabled == dict(settings,nightLights=False)
            off = capture("off")
            errors = []
            for a,b in zip(enabled,off):
                delta = ImageChops.difference(a,b)
                red = ImageStat.Stat(delta.getchannel("R"))
                assert red.extrema[0][1]>35 and red.sum[0]>5000, "no visible emission difference"
                errors.append(round(red.sum[0]))
            # Keep the camera above the same European area while turning the clock back to noon.
            a,b = map(math.radians,(280.46061837+6,48))
            qx,qy,qz = math.cos(b)*math.cos(a),math.cos(b)*math.sin(a),math.sin(b)
            e = math.radians(23.4393)
            v,z = qz*math.cos(e)-qy*math.sin(e),qy*math.cos(e)+qz*math.sin(e)
            for index,value in ((6,0),(2,math.degrees(math.atan2(qx,-z))),(3,math.degrees(math.asin(v)))):
                set_text(field(index),str(value))
                time.sleep(.15)
            assert apply()["config"]["animation"]["epochDay"]==0
            lit_off,_ = capture("day-off")
            field(9)
            send(get_control(ui,133),0xf5,0,0)
            time.sleep(.2)
            assert apply()["config"]["animation"]["nightLights"]
            lit_on,_ = capture("day-on")
            w0,h0 = lit_on.size
            patch = (w0//2-12,h0//2-10,w0//2+12,h0//2+10)
            assert lit_on.crop(patch).tobytes()==lit_off.crop(patch).tobytes(),"daylight Europe emits"
            assert ImageStat.Stat(lit_on.crop(patch)).sum[2]>ImageStat.Stat(off[0].crop(patch)).sum[2]
            assert topology==sorted(raw_pipe("GetTopology")["views"],key=lambda v:v["desktop"][0])
            (out/"native-pixels.json").write_text(json.dumps(native_hashes,indent=2),encoding="utf8")
            print("Matched fixed epoch, camera, preset, confirmed Apply, three native surfaces and preview. "
                  f"Red channel absolute differences (preview / desktop mosaic): {errors}")
        finally:
            if manager and manager.poll() is None:
                if hwnd := find("PaperEngine.Manager", None):
                    post(hwnd,0x10,0,0)
                manager.wait(6)
            if runtime.poll() is None:
                subprocess.run([folder/"PaperEngine.exe","--stop"],check=True,timeout=6)
                runtime.wait(6)
            if exposure:
                (Path(tmp)/"expose.stop").touch()
                exposure.wait(6)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--show-desktop", action="store_true", help="temporarily minimize full-screen windows")
    args = parser.parse_args()
    run(args.folder.resolve(), args.out.resolve(), args.show_desktop)
