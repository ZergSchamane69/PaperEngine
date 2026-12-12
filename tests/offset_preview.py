"""Check rendered preview pixels against a clip in absolute desktop coordinates."""
import argparse
import ctypes as c
from ctypes import wintypes as w
import json
import math
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import time

from desktop_probe import (api, delete, del_dc, dib, enum_callback, enum_windows, find,
                           flush, mem_dc, name, pid_of, ptr, select, user)


# x, y, width, height, test columns in absolute cell coordinates.
DISPLAYS = {
    "portrait": (-1440, 137, 1440, 2560, (-119, -12, -2, -1)),
    "middle": (0, 0, 1920, 1080, (0, 1, 11, 158)),
    "right4k": (1920, -1080, 3840, 2160, (160, 161, 300, 478)),
}
client_rect = api(user, "GetClientRect", w.BOOL, ptr, c.POINTER(w.RECT))
print_window = api(user, "PrintWindow", w.BOOL, ptr, ptr, w.UINT)


def ink(x, y, phase):
    # An isolated six-cell-wide marker crosses from portrait to middle in the second frame.
    if -8 <= x < 8 and 12 <= y < 21:
        return (-6 <= x < 0 if phase == 0 else 0 <= x < 6) and 15 <= y < 18
    return (y - (x-6*phase)//4) % 24 < 3


def write_fixture(folder):
    rows = []
    for source in ("right4k", "portrait", "middle"):
        x,y,width,height,_ = DISPLAYS[source]
        dpi = 144 if source == "right4k" else 96
        rotation = 2 if source == "portrait" else 1
        rows.append(f"{source} {x} {y} {x+width} {y+height} {dpi} 60 {rotation}")
    (folder/"layout.txt").write_text("\n".join(rows), encoding="ascii")
    frames = [{"durationMs": 1000,
               "rows": ["".join("#" if ink(x,y,phase) else " " for x in range(-120,480))
                        for y in range(-54,135)]} for phase in (0,1)]
    (folder/"clip.json").write_text(json.dumps({"schemaVersion": 1, "width": 600, "height": 189,
                                                "frames": frames}), encoding="ascii")
    (folder/"config.json").write_text(json.dumps({"schemaVersion":1, "animation": {"type":"clip", "file":"clip.json",
                                                  "originCell":[-120,-54]}}), encoding="ascii")


def windows(pid):
    result = {}
    @enum_callback
    def collect(hwnd, _):
        owner = w.DWORD()
        pid_of(hwnd,c.byref(owner))
        if owner.value == pid and name(hwnd) == "PaperEngine.Spanning.View":
            rect = w.RECT()
            # EnumWindows can see a new HWND before Windows sets its client size.
            if client_rect(hwnd,c.byref(rect)) and rect.right > 0 and rect.bottom > 0:
                result[(rect.right,rect.bottom)] = hwnd
        return True
    enum_windows(collect,0)
    return result


def capture(hwnd, width, height):
    # Capture only the client of the test's own HWND, even if covered or off screen.
    header = struct.pack("<IiiHHIIiiII",40,width,-height,1,32,0,0,0,0,0,0)
    dc = mem_dc(None)
    bits = ptr()
    bitmap = dib(dc,header,0,c.byref(bits),None,0)
    if not bitmap:
        del_dc(dc)
        raise c.WinError(c.get_last_error())
    old = select(dc,bitmap)
    try:
        if not print_window(hwnd,dc,3) or not flush():  # PW_CLIENTONLY | PW_RENDERFULLCONTENT
            raise RuntimeError("Preview client capture failed")
        return header,c.string_at(bits.value,width*height*4)
    finally:
        select(dc,old)
        delete(bitmap)
        del_dc(dc)


def signature(data, size, display):
    width,height = size
    left,top,world_width,world_height,columns = display
    pixels = memoryview(data).cast("I")
    observed = {}
    for y in range(math.ceil(top/20), math.floor((top+world_height)/20)):
        for x in columns:
            # Sample inside the cell, away from the fractional antialiased edges.
            x0 = math.ceil((x*12+1-left)*width/world_width)
            x1 = math.floor((x*12+11-left)*width/world_width)
            y0 = math.ceil((y*20+1-top)*height/world_height)
            y1 = math.floor((y*20+19-top)*height/world_height)
            observed[x,y] = any((pixels[row*width+col] >> 8 & 255)>65
                                for row in range(y0,y1) for col in range(x0,x1))
    return observed


def check_live_calibration(exe, proc, folder, log):
    def command(flag, marker):
        offset = len(log.read_text(encoding="utf8"))
        subprocess.run([exe,flag],check=True)
        deadline = time.monotonic()+4
        while time.monotonic()<deadline and proc.poll() is None:
            if marker in log.read_text(encoding="utf8")[offset:]:
                return
            time.sleep(.03)
        raise RuntimeError(f"Missing acknowledgement of {flag}")

    def pixels():
        return {hwnd:capture(hwnd,*size)[1] for size,hwnd in windows(proc.pid).items()}

    command("--pause","state=paused")
    before = pixels()
    cfg = folder/"config.json"
    saved = cfg.read_text()
    logical = json.loads(saved)
    del logical["calibration"]
    cfg.write_text(json.dumps(logical))
    command("--apply-config","source=clip restarted=0")
    # Config acknowledgement precedes the redraw in the same controller iteration.
    deadline = time.monotonic()+3
    while time.monotonic()<deadline:
        changed = pixels()
        if changed.keys()==before.keys() and sum(changed[k]!=v for k,v in before.items())>=2:
            break
        time.sleep(.03)
    else:
        raise RuntimeError("Paused targets did not reproject in their existing windows")
    cfg.write_text(saved)
    command("--apply-config","source=clip restarted=0")
    deadline = time.monotonic()+3
    while time.monotonic()<deadline:
        if pixels()==before:
            return
        time.sleep(.03)
    raise RuntimeError("Restoring the projection did not restore the same paused image")


def check_preview(exe, renderer, captures, calibrated=False, measured=False):
    if find("PaperEngine.Spanning.Controller",None):
        raise RuntimeError("Close the existing PaperEngine instance before the preview test")
    api(user,"SetProcessDpiAwarenessContext",w.BOOL,ptr)(-4)
    with tempfile.TemporaryDirectory(dir=exe.parent) as tmp:
        folder = Path(tmp)
        write_fixture(folder)
        displays = DISPLAYS.copy()
        if calibrated:
            config = json.loads((folder/"config.json").read_text())
            config["calibration"] = {
                "portrait": {"scale":4/3, "offsetX":360.25, "offsetY":0.375},
                "middle": {"offsetX":0.25},
                "right4k": {"scale":2, "offsetX":0.25, "offsetY":540.5},
            }
            (folder/"config.json").write_text(json.dumps(config))
            # Independently derived world bounds (including the fractional origin).
            displays = {"portrait": (-1079.75,137.375,1080,1920,(-89,-12,-2,-1)),
                        "middle": (.25,0,1920,1080,(1,2,11,158)),
                        "right4k": (1920.25,-539.5,1920,1080,(161,162,250,318))}
        if measured:
            profile = Path(__file__).resolve().parents[1]/"examples/calibration-27g2g8-4k.json"
            values = json.loads(profile.read_text())["calibration"]
            config = json.loads((folder/"config.json").read_text())
            config["calibration"] = {source:next(v for key,v in values.items() if model in key)
                                     for source,model in [("portrait","#IVM6637#"),("right4k","#GSM7707#")]}
            (folder/"config.json").write_text(json.dumps(config))
            layout = folder/"layout.txt"
            layout.write_text(layout.read_text().replace("-1440 137 0 2697","-1440 -1236 0 1324"))
            # Independent world rectangles from the annotated desk measurements with the 598 mm reference panel.
            units = 1920/598
            portrait_height = 1080+253*units
            portrait_width = 1440/2560*portrait_height
            displays = {"portrait": (-10*units-portrait_width,-180*units,portrait_width,portrait_height,(-90,-12,-5,-4)),
                        "middle": (0,0,1920,1080,(0,1,11,158)),
                        "right4k": (1920+20*units,-53*1080/336,600*units,340*1080/336,(166,167,250,323))}
        log = folder/"test.log"
        env = dict(os.environ,PAPER_TEST_DISPLAYS=str(folder/"layout.txt"))
        proc = subprocess.Popen([exe,"--preview","--renderer",renderer,"--seconds","25",
                                 "--config",folder/"config.json","--log",log],env=env)
        try:
            limit = time.monotonic()+15
            seen = set()
            mismatch = {}
            while time.monotonic()<limit and proc.poll() is None:
                views = windows(proc.pid)
                detail = log.read_text(encoding="utf8") if log.exists() else ""
                if len(views)==3 and "ready mode=preview views=3" in detail:
                    sizes = {s:(int(w),int(h)) for s,w,h in re.findall(
                        r"view mode=preview source=(\w+) output=(\d+)x(\d+)", detail)}
                    images = {}
                    matched = []
                    for source,display in displays.items():
                        # Use the measured client size; window decoration depends on host DPI.
                        size = sizes[source]
                        if size not in views:
                            raise RuntimeError(f"{source}: expected client {size}, found {list(views)}")
                        header,data = capture(views[size],*size)
                        observed = signature(data,size,display)
                        diffs = [[key for key,v in observed.items() if v!=ink(*key,phase)] for phase in (0,1)]
                        mismatch[source] = [bad[:4] for bad in diffs]
                        matched.append(next((p for p in (0,1) if not diffs[p]),None))
                        images[source] = header,data
                    phase = matched[0]
                    if phase is not None and all(p==phase for p in matched) and phase not in seen:
                        seen.add(phase)
                        if captures:
                            captures.mkdir(parents=True,exist_ok=True)
                            for source,(header,data) in images.items():
                                bmp = struct.pack("<2sIHHI",b"BM",54+len(data),0,0,54)
                                (captures/f"{source}-{phase}.bmp").write_bytes(bmp+header+data)
                    if seen=={0,1}:
                        if calibrated or measured:
                            check_live_calibration(exe,proc,folder,log)
                        print(f"{renderer}: both frames matched in all three rendered preview clients")
                        break
                time.sleep(.06)
            else:
                raise RuntimeError(f"Missing coherent frames {seen}, mismatching world cells {mismatch}\n"+
                                   (log.read_text(encoding="utf8") if log.exists() else "no log"))
        finally:
            if proc.poll() is None:
                owner = w.DWORD()
                pid_of(find("PaperEngine.Spanning.Controller",None),c.byref(owner))
                if owner.value==proc.pid:
                    subprocess.run([exe,"--stop"],check=True)
            if proc.wait(timeout=6):
                raise RuntimeError("Preview fixture exited unsuccessfully")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe",type=Path)
    parser.add_argument("--renderer",choices=("directwrite","directxtk"),default="directwrite")
    parser.add_argument("--captures",type=Path)
    parser.add_argument("--calibrated",action="store_true")
    parser.add_argument("--measured",action="store_true")
    args=parser.parse_args()
    check_preview(args.exe.resolve(),args.renderer,args.captures,args.calibrated,args.measured)
