"""Exercise production window, GPU and scheduler paths with a link-time synthetic display provider."""
import os
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from desktop_probe import enum_callback, enum_windows, find, name, pid_of, w, c
from recovery_resources import check_first_recovery, sample_resources


def run(exe, config=None):
    if find("PaperEngine.Spanning.Controller", None):
        raise RuntimeError("Close the existing instance first")
    with tempfile.TemporaryDirectory(dir=exe.parent) as folder:
        folder = Path(folder)
        topology = folder/"topology.txt"
        log = folder/"fixture.log"

        def write(rows):
            draft = folder/"next.txt"
            draft.write_text("\n".join(rows),encoding="ascii")
            draft.replace(topology)

        write([])
        args = [exe,"--preview","--seconds","50","--log",log]
        calibrated = config == "geometry"
        if calibrated:
            config = folder/"geometry.json"
            config.write_text(json.dumps({"schemaVersion":1,"animation":{"type":"geometry"},
                                         "calibration":{"B":{"scale":1.5,"offsetY":0.375}}}))
        if config:
            args.extend(["--config",config])
        proc = subprocess.Popen(args, env=dict(os.environ,PAPER_TEST_DISPLAYS=str(topology)))
        def lines():
            return log.read_text(encoding="utf8").splitlines() if log.exists() else []
        def wait(pattern,offset=0):
            stop = time.monotonic()+6
            while time.monotonic()<stop and proc.poll() is None:
                hits = [l for l in lines()[offset:] if pattern in l]
                if hits:
                    return hits[-1]
                time.sleep(.03)
            raise RuntimeError(f"Missing {pattern}: " + "\n".join(lines()[-8:]))
        def command(flag):
            controller = find("PaperEngine.Spanning.Controller",None)
            owner = w.DWORD()
            pid_of(controller,c.byref(owner))
            if owner.value != proc.pid:
                raise RuntimeError("The fixture no longer owns the controller")
            subprocess.run([exe,flag],check=True)
        def hwnds():
            handles = set()
            @enum_callback
            def collect(hwnd,_):
                owner = w.DWORD()
                pid_of(hwnd,c.byref(owner))
                if owner.value == proc.pid and name(hwnd)=="PaperEngine.Spanning.View":
                    handles.add(hwnd)
                return True
            enum_windows(collect,0)
            return handles
        def change(rows,kept,old):
            offset = len(lines())
            write(rows)
            command("--reload")
            wait(f"reused={kept} views={len(rows)}",offset)
            if calibrated:
                # Check the real controller reapplies the target-specific projection after each hotplug.
                entries = [line for line in lines()[offset:] if "projection source=" in line]
                assert len(entries)==len(rows)
                for row in rows:
                    source,x,y,_,_,_,_,_=row.split()
                    pattern = f"source={source} scale=" + ("1.5" if source=="B" else "1")
                    expected = f" world={x},{float(y)+.375:g}.." if source=="B" else f" world={x},{y}.."
                    assert any(pattern in line and expected in line for line in entries),(row,entries)
            new = hwnds()
            if len(new)!=len(rows) or len(old & new)!=kept:
                raise RuntimeError("Unexpected HWND reconciliation")
            return new
        a = "A 0 0 480 320 96 144 1"
        b = "B -200 -65 0 335 144 60 2"
        d = "D 480 -30 1120 330 120 75 1"
        def pause():
            offset = len(lines())
            command("--pause")
            wait("state=paused",offset)

        def recover(old):
            command("--resume")
            old = change([d,b,a.replace("144 1","240 1")],3,old)
            old = change([b,a],2,old)
            old = change([a,b.replace("144 60","192 60")],1,old)
            old = change([a,"B -400 31 0 231 192 60 1"],1,old)
            # Move the primary origin and introduce an offset above the new primary.
            old = change(["A 400 -31 880 289 96 144 1","B 0 0 400 200 192 60 1"],0,old)
            offset = len(lines())
            write(["incomplete"])
            command("--reload")
            wait("waiting for display topology",offset)
            if hwnds():
                raise RuntimeError("Invalid snapshot retained preview windows")
            old = change([a,b,d],0,set())
            pause()
            return change([d,a,b],3,old)

        try:
            wait("waiting for display topology")
            old = change([a,b,d],0,set())
            pause()
            baseline = sample_resources(proc.pid)
            old = recover(old)
            restored = sample_resources(proc.pid)
            check_first_recovery(baseline,restored)
            if config or baseline.counts() != restored.counts():
                # Repeat the same rotations, removals and rebuild with the initialized driver.
                recover(old)
                final = sample_resources(proc.pid)
                if final.counts() != restored.counts():
                    raise RuntimeError(f"Repeated recovery changed GUI objects: {restored.counts()} -> {final.counts()}")
                print(f"Repeated recovery: {restored.counts()} -> {final.counts()}")
            command("--resume")
            command("--stop")
            if proc.wait(timeout=5) or "shutdown frames=" not in lines()[-1]:
                raise RuntimeError("Unclean exit")
        finally:
            if proc.poll() is None:
                command("--stop")
                proc.wait(timeout=6)

if __name__=="__main__":
    run(Path(sys.argv[1]).resolve(), sys.argv[2] if len(sys.argv)>2 else None)
