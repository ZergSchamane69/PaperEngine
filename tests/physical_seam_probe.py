"""Opt-in desktop A/B ruler on the measured PL2792Q/AOC/LG workstation.
Start with PaperEngine stopped. Uses stdlib and reads only the owned Explorer child windows.
"""
import argparse
import ctypes as c
import hashlib
import json
import math
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

from desktop_probe import api, find, pid_of, ptr, user, view_windows, w
from offset_preview import capture

ROOT = Path(__file__).resolve().parents[1]
DESKTOP = [(-1440,-1236,0,1324),(0,0,1920,1080),(1920,-1080,5760,1080)]
ROWS = (0,8,16,24,32,40,44)
COLS = (-6,5,157,169,320)
AT_COLS = (-35,85,260)
REF_X, REF_Y = 1920/598,1080/336


def write_ruler(path):
    first_x = min(AT_COLS)
    width = max(COLS)-first_x+1
    rows = [list(" "*width) for _ in range(max(ROWS)+1)]
    for y in ROWS:
        for x in COLS:
            rows[y][x-first_x] = "+"
        for x in AT_COLS:
            rows[y][x-first_x] = "@"
    rows[22][165-first_x] = "@"  # straddles the native LG left edge
    path.write_text(json.dumps({"schemaVersion":1,"width":width,"height":len(rows),
          "frames":[{"durationMs":500,"rows":["".join(row) for row in rows]}]}),encoding="utf8")


def ink_box(pixels, width, height, x, y, radius_x, radius_y):
    # Green channel of an isolated glyph; coordinates are native pixel centres.
    points = [(col,row) for row in range(max(0,math.floor(y-radius_y)),min(height,math.ceil(y+radius_y)))
              for col in range(max(0,math.floor(x-radius_x)),min(width,math.ceil(x+radius_x)))
              if (pixels[row*width+col] >> 8 & 255)>65]
    if not points:
        raise RuntimeError(f"No ink around {x:.2f}, {y:.2f}")
    xs,ys = zip(*points)
    return {"x":(min(xs)+max(xs)+1)/2,"y":(min(ys)+max(ys)+1)/2,
            "width":max(xs)-min(xs)+1,"height":max(ys)-min(ys)+1,"firstX":min(xs)}


def measure_ruler(frames):
    # Positions for the search windows come from physical reference data, independent of the loaded config.
    physical = [(-1096.5301003344482,-577.9264214046823,1.3528455284552845,1.3528455284552845),
                (0,0,1,1),((598+20)*REF_X,-53*REF_Y,(3840/600)/REF_X,(2160/340)/REF_Y)]
    def glyph(i,x,y):
        wx,wy,sx,sy=physical[i]
        width,height,pixels=frames[i]
        return ink_box(pixels,width,height,(x*12+4.5-wx)*sx,(y*20+9-wy)*sy,12*sx,23*sy)
    points=[]
    for row in ROWS:
        middle=glyph(1,157,row)
        for col in (169,320):
            right=glyph(2,col,row)
            y_mm=middle["y"]/REF_Y
            ideal=(y_mm+53)*2160/340
            x_mm=(middle["x"]+(col-157)*12)/REF_X
            points.append(dict(row=row,col=col,referenceHeightMm=y_mm,lgTargetY=ideal,lgActualY=right["y"],
                        lgErrorMm=(right["y"]-ideal)*340/2160,lgTargetX=(x_mm-618)*3840/600,lgActualX=right["x"]))
    sizes=[[glyph(i,x,y) for y in ROWS] for i,x in enumerate(AT_COLS)]
    clipped=glyph(2,165,22)
    if clipped["firstX"]!=0 or clipped["width"]>=min(b["width"] for b in sizes[2]):
        raise RuntimeError(f"Expected a partially visible LG edge glyph: {clipped}")
    return {"referencePoints":points,"atGlyphs":sizes,"clippedEdgeGlyph":clipped}


def run(exe, profile, folder):
    settings,log=folder/"config.json",folder/"app.log"
    calibration=json.loads(profile.read_text(encoding="utf8"))["calibration"]
    write_ruler(folder/"ruler.json")
    def configure(kind):
        scene={"type":kind}
        if kind=="clip":
            scene.update(file="ruler.json",originCell=[min(AT_COLS),0])
        draft=settings.with_suffix(".draft")
        draft.write_text(json.dumps({"schemaVersion":1,"fps":30,"animation":scene,"calibration":calibration}))
        draft.replace(settings)
    if find("PaperEngine.Spanning.Controller",None):
        raise RuntimeError("Close the running instance before this measurement")
    configure("torus")
    app=subprocess.Popen([exe,"--config",settings,"--log",log,"--seconds","60"])
    def control(flag):
        owner=w.DWORD()
        pid_of(find("PaperEngine.Spanning.Controller",None),c.byref(owner))
        if owner.value!=app.pid:
            raise RuntimeError("Unexpected controller owner")
        subprocess.run([exe,flag],check=True)
    def wait(word,start=0):
        deadline=time.monotonic()+7
        while time.monotonic()<deadline and app.poll() is None:
            if log.exists() and word in log.read_text(encoding="utf8")[start:]:
                return
            time.sleep(.025)
        raise RuntimeError(f"Missing acknowledgement: {word}")
    result={"sha256":hashlib.sha256(exe.read_bytes()).hexdigest(),"hashes":{}}
    try:
        wait("ready mode=wallpaper views=3")
        control("--pause")
        wait("state=paused")
        views=sorted(view_windows(app.pid))
        if [r for r,h in views]!=DESKTOP:
            raise RuntimeError("This probe requires the measured three-monitor layout")
        for kind in ("clip","geometry","wave"):
            start=len(log.read_text(encoding="utf8"))
            configure(kind)
            control("--apply-config")
            wait(f"source={kind} restarted=1",start)
            # The next controller request runs after the new scene has drawn while paused.
            control("--stats")
            wait("sample frames=",start)
            frames=[]
            hashes=[]
            for (l,t,r,b),hwnd in views:
                width,height=r-l,b-t
                _,data=capture(hwnd,width,height)
                hashes.append(hashlib.sha256(data).hexdigest())
                frames.append((width,height,memoryview(data).cast("I")))
            result["hashes"][kind]=hashes
            if kind=="clip":
                result.update(measure_ruler(frames))
        if sorted(view_windows(app.pid))!=views:
            raise RuntimeError("Live selection recreated a viewport")
        result["geometryLog"]=[line for line in log.read_text(encoding="utf8").splitlines()
                              if any(token in line for token in ("display=","map origin=","map viewport=","projection source="))][:10+len(views)]
    finally:
        if app.poll() is None:
            control("--stop")
        if app.wait(8):
            raise RuntimeError("Unclean wallpaper exit")
    return result


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference",type=Path)
    parser.add_argument("candidate",type=Path)
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    api(user,"SetProcessDpiAwarenessContext",w.BOOL,ptr)(-4)
    result={}
    for label,exe,file in (("A",args.reference,"calibration-27g2g8.json"),("B",args.candidate,"calibration-27g2g8-4k.json")):
        with tempfile.TemporaryDirectory(dir=exe.resolve().parent) as tmp:
            result[label]=run(exe.resolve(),ROOT/"examples"/file,Path(tmp))
    args.output.write_text(json.dumps(result,indent=2)+"\n",encoding="utf8")
    for scene in ("clip","geometry","wave"):
        if result["A"]["hashes"][scene][:2]!=result["B"]["hashes"][scene][:2]:
            raise RuntimeError(f"Left or middle output changed: {scene}")
    for label,run_result in result.items():
        errors=[abs(row["lgErrorMm"]) for row in run_result["referencePoints"]]
        print(f"{label}: median {statistics.median(errors):.3f} mm, max {max(errors):.3f} mm")
    if max(abs(p["lgErrorMm"]) for p in result["B"]["referencePoints"])>0.35:
        raise RuntimeError("LG registration exceeds the two-panel glyph rasterization tolerance")
