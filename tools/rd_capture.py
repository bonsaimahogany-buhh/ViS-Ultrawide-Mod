# Run with: qrenderdoc.exe --python tools/rd_capture.py
# RenderDoc records everything the game draws in a frame, so it can be studied with the rd_*.py tools.
# If plugins\android\adb.exe is still running afterwards, end it: it keeps this folder locked.
# Starts the game under RenderDoc, captures frames on demand, and logs to captures/capture.log
import renderdoc as rd, time, os, traceback, winreg, sys
# RenderDoc doesn't set __file__, so the script's own location comes from the running code.
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(sys._getframe().f_code.co_filename)))
# Where Steam installed the game
with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 3934250", 0, winreg.KEY_READ | winreg.KEY_WOW64_64KEY) as k:
    GAME = winreg.QueryValueEx(k, "InstallLocation")[0]
log = open(ROOT + r"\captures\capture.log", "w")
def say(*a): log.write(" ".join(map(str, a)) + "\n"); log.flush()
try:
    env = []
    for n in ("SteamAppId", "SteamGameId"):   # stops Steam relaunching it without RenderDoc
        e = rd.EnvironmentModification(); e.mod = rd.EnvMod.Set; e.sep = rd.EnvSep.NoSep
        e.name = n; e.value = "3934250"; env.append(e)
    opts = rd.CaptureOptions(); opts.allowFullscreen = True; opts.allowVSync = True
    r = rd.ExecuteAndInject(GAME + r"\village.exe", GAME, "", env, ROOT + r"\captures\frame", opts, False)
    say("launch", r.result, r.ident)
    t = None
    for _ in range(20):
        t = rd.CreateTargetControl("", r.ident, "vis", True)
        if t: break
        time.sleep(1)
    say("connected", bool(t))
    # Create captures/trigger (holding a frame count, default 1) to capture, captures/stop to end. Gives up after 90 minutes.
    TRIG, STOP = ROOT + r"\captures\trigger", ROOT + r"\captures\stop"; start = time.time()
    while t and time.time() - start < 5400 and not os.path.exists(STOP):
        m = t.ReceiveMessage(None)
        if m.type == rd.TargetControlMessageType.Disconnected: say("disconnected"); break
        if m.type == rd.TargetControlMessageType.NewCapture: say("capture", m.newCapture.path)
        if os.path.exists(TRIG): n = int(open(TRIG).read().strip() or 1); os.remove(TRIG); t.TriggerCapture(n); say("triggered", n)
    if t: t.Shutdown()
except Exception: say(traceback.format_exc())
say("done"); log.close(); os._exit(0)
