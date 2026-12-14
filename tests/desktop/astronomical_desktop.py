"""Exercise the actual time dialog, source transitions and confirmed desktop state.
Requires an available Windows desktop and the calibrated three-display test setup.
"""
import ctypes as c
from datetime import datetime, timezone
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from desktop_probe import api, find, ptr, user, view_windows, w
from offset_preview import client_rect
from planet_desktop import read_window
from manager_integration import command, get_control, includes, post, send, set_text, text, until
from planetary_visuals_desktop import capture_preview, save_desktop
from portable_release import select, state


def run(folder, out, expose=False):
    api(user, "SetProcessDpiAwarenessContext", w.BOOL, ptr)(-4)
    assert not find("PaperEngine.Manager", None) and not find("PaperEngine.Spanning.Controller", None)
    profile = Path(__file__).resolve().parents[2]/"examples"/"calibration-27g2g8-wave.json"
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        runtime = subprocess.Popen([folder/"PaperEngine.exe", "--config", profile, "--log", Path(tmp)/"test.log"])
        manager = exposure = None
        try:
            until(lambda: state().get("astronomicalTimeV1") and state()["sessionOnly"], "session runtime")
            if expose:
                until(lambda: len(view_windows(runtime.pid))==3, "three wallpaper windows")
                exposure=subprocess.Popen([sys.executable,Path(__file__).with_name("expose_desktop.py"),
                                           str(runtime.pid),tmp,"60"])
                until(lambda: (Path(tmp)/"expose.ready").exists(), "temporary desktop exposure")
            manager = subprocess.Popen([folder/"PaperEngine.Manager.exe"])
            ui = until(lambda: find("PaperEngine.Manager", None), "manager")
            until(lambda: includes(ui, "Desktop verbunden"), "IPC")
            select(ui, "Sonnenfinsternis · 8. April 2024")
            time.sleep(.6)
            command(ui, 143)
            dialog = until(lambda: find("#32770", "Astronomische Zeit"), "time dialog")
            def shown(marker):
                return until(lambda: marker in text(get_control(dialog,702)), marker)
            def apply():
                rev = state()["configRevision"]
                command(ui,109)
                return until(lambda: (s:=state()).get("configRevision",-1)>rev and s,"confirmed Apply")
            shown("2024-04-08")
            shown("Pause")
            assert "JPL" in text(get_control(dialog,703))
            s=apply()
            assert s["jplPositions"] and abs(s["simulationDayTDB"]-8864.262835)<1e-8
            time.sleep(.12)
            assert state()["simulationDayTDB"]==s["simulationDayTDB"]
            frame=capture_preview(ui)
            assert len(frame.getcolors(100000) or [])>20
            frame.save(out/"eclipse-manager.png")
            bounds=w.RECT()
            assert client_rect(dialog,c.byref(bounds))
            read_window(dialog,bounds.right,bounds.bottom).save(out/"time-dialog.png")
            set_text(get_control(dialog,705), "25:90:00")
            command(dialog,706)
            until(lambda: text(get_control(dialog,714)), "invalid date was not flagged")
            set_text(get_control(dialog,705), "19:00:00")
            command(dialog,706)
            shown("19:00:00")
            set_text(get_control(dialog,707), "1000000")
            for button,sign in ((709,1),(708,-1)):
                command(dialog,button)
                shown("Vorwärts" if sign>0 else "Rückwärts")
                a=apply()["simulationDayTDB"]
                time.sleep(.16)
                assert sign*(state()["simulationDayTDB"]-a)>.5, "wallpaper rate or sign"
            command(dialog,710)
            shown("Pause")
            a=apply()["simulationDayTDB"]
            time.sleep(.15)
            assert state()["simulationDayTDB"]==a
            command(dialog,711)
            shown("Echtzeit")
            s=apply()
            # Approximate civil day here; actual TT/TDB is under two minutes ahead.
            jd=(datetime.now(timezone.utc)-datetime(2000,1,1,12,tzinfo=timezone.utc)).total_seconds()/86400
            assert 0 < (s["simulationDayTDB"]-jd)*86400 < 120
            selector=get_control(ui,129)
            send(selector,0x14e,6,0)
            send(ui,0x111,129 | 1<<16,selector)
            set_text(get_control(ui,130),"-20000")
            until(lambda: "Kepler" in text(get_control(dialog,703)), "fallback not shown")
            assert not apply()["jplPositions"]
            command(dialog,2)
            print("UTC editing, invalid time, reverse/forward at 1e6, hold, now and fallback passed.",flush=True)
            select(ui,"Earth – City Lights")
            select(ui,"Sonnenfinsternis · 8. April 2024")
            time.sleep(.45)
            assert abs(apply()["simulationDayTDB"]-8864.262835)<1e-8
            time.sleep(.5)
            save_desktop(runtime,out,"eclipse-desktop.png")
            print("Native eclipse pixels on all three calibrated displays passed.")
        finally:
            if manager and manager.poll() is None:
                if hwnd:=find("PaperEngine.Manager",None):
                    post(hwnd,0x10,0,0)
                try:
                    manager.wait(3)
                except subprocess.TimeoutExpired:
                    manager.terminate()
                    manager.wait(4)
            if runtime.poll() is None:
                subprocess.run([folder/"PaperEngine.exe","--stop"],check=True,timeout=6)
                runtime.wait(6)
            if exposure:
                (Path(tmp)/"expose.stop").touch()
                exposure.wait(6)


if __name__=="__main__":
    run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), "--show-desktop" in sys.argv[3:])

