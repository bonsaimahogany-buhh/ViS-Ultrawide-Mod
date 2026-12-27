# Run with: qrenderdoc.exe --python tools/rd_analyse.py   (set VIS_RDC to the capture path)
# First look at a frame: shows which buffers are 16:9 and how they are combined.
# Logs, per draw: event, render target size, viewport, scissor and input texture sizes.
import renderdoc as rd, os, traceback, sys
# RenderDoc doesn't set __file__, so the script's own location comes from the running code.
ROOT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(sys._getframe().f_code.co_filename))), "captures")
RDC = os.environ.get("VIS_RDC", ROOT + r"\title_frame3600.rdc")
log = open(ROOT + r"\analysis.log", "w")
def say(*a): log.write(" ".join(map(str, a)) + "\n"); log.flush()
try:
    cap = rd.OpenCaptureFile(); say("open", cap.OpenFile(RDC, "", None))
    res, c = cap.OpenCapture(rd.ReplayOptions(), None); say("replay", res)
    tex = {t.resourceId: t for t in c.GetTextures()}
    def nm(i):
        t = tex.get(i); return "%s:%dx%d:%s" % (str(i).split("::")[-1], t.width, t.height, t.format.Name()) if t else None
    for t in tex.values():
        if t.width >= 1000 and (t.creationFlags & rd.TextureCategory.ColorTarget): say("RT", nm(t.resourceId))
    def walk(l):
        for a in l:
            if a.children: yield from walk(a.children)
            else: yield a
    last = None; wanted = set() # draws with the same setup as the one before are not repeated
    for a in walk(c.GetRootActions()):
        f = a.flags
        if f & (rd.ActionFlags.Copy | rd.ActionFlags.Resolve | rd.ActionFlags.Clear | rd.ActionFlags.Present):
            say(a.eventId, "COPY/CLEAR/PRESENT", f, nm(a.copySource), "->", nm(a.copyDestination)); last = None; continue
        if not f & rd.ActionFlags.Drawcall: continue
        c.SetFrameEvent(a.eventId, False); s = c.GetD3D11PipelineState()
        v = s.rasterizer.viewports[0]; sc = s.rasterizer.scissors[0]
        ins = []
        for d in c.GetPipelineState().GetReadOnlyResources(rd.ShaderStage.Pixel):
            i = nm(d.descriptor.resource)
            if i and tex[d.descriptor.resource].creationFlags & rd.TextureCategory.ColorTarget: ins.append(i)
        key = (nm(a.outputs[0]), "vp", v.x, v.y, v.width, v.height, "sc", s.rasterizer.state.scissorEnable, sc.x, sc.y, sc.width, sc.height, "in", tuple(sorted(set(ins))))
        if key != last: say(a.eventId, "idx", a.numIndices, *key)
        last = key
        if a.outputs[0] in tex: wanted.add(a.outputs[0])
    for i in wanted:
        t = tex[i]
        if t.width < 1000 or t.width > 3500: continue
        sv = rd.TextureSave(); sv.resourceId = i; sv.destType = rd.FileType.JPG; sv.alpha = rd.AlphaMapping.Discard
        p = ROOT + "\\rt_%s_%dx%d.jpg" % (str(i).split("::")[-1], t.width, t.height); c.SaveTexture(sv, p); say("saved", p)
    c.Shutdown(); cap.Shutdown()
except Exception: say(traceback.format_exc())
say("done"); log.close(); os._exit(0)
