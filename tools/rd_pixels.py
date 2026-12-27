# Lists every draw (screen bounds, textures) and what writes to a pixel inside the left bar.
# This is how the black side panel was found. Set VIS_RDC to the capture and VIS_TAG to name the log.
# Written for a 3440x1440 capture: the width and the pixel (150, 700) are fixed below.
import renderdoc as rd, os, traceback, struct, sys
# RenderDoc doesn't set __file__, so the script's own location comes from the running code.
ROOT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(sys._getframe().f_code.co_filename))), "captures")
RDC = os.environ.get("VIS_RDC", ROOT + r"\title_frame3600.rdc"); TAG = os.environ.get("VIS_TAG", "title")
log = open(ROOT + "\\pixels_%s.log" % TAG, "w")
def say(*a): log.write(" ".join(map(str, a)) + "\n"); log.flush()
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(RDC, "", None); res, c = cap.OpenCapture(rd.ReplayOptions(), None)
    tex = {t.resourceId: t for t in c.GetTextures()}
    nm = lambda i: "%s:%dx%d" % (str(i).split("::")[-1], tex[i].width, tex[i].height) if i in tex else str(i)
    def walk(l):
        for a in l:
            if a.children: yield from walk(a.children)
            else: yield a
    final = None
    for a in walk(c.GetRootActions()):
        if not a.flags & rd.ActionFlags.Drawcall: continue
        c.SetFrameEvent(a.eventId, False); s = c.GetD3D11PipelineState(); v = s.rasterizer.viewports[0]
        m = c.GetPostVSData(0, 0, rd.MeshDataStage.VSOut); xs = []; ys = []
        if m.vertexResourceId != rd.ResourceId.Null() and m.vertexByteStride:
            n = min(max(a.numIndices, 1), 20000); d = c.GetBufferData(m.vertexResourceId, m.vertexByteOffset, n * m.vertexByteStride)
            for o in range(0, len(d) - 15, m.vertexByteStride):
                x, y, z, w = struct.unpack_from("<4f", d, o)
                if w: xs.append((x / w + 1) / 2 * v.width + v.x); ys.append((1 - y / w) / 2 * v.height + v.y)
        # xs and ys now hold where the draw's corners land on screen, in pixels.
        b = "x %d..%d y %d..%d" % (min(xs), max(xs), min(ys), max(ys)) if xs else "?"
        ins = [nm(d.descriptor.resource) for d in c.GetPipelineState().GetReadOnlyResources(rd.ShaderStage.Pixel)]
        sc = s.rasterizer.scissors[0]
        say(a.eventId, "n", a.numIndices, "inst", a.numInstances, "->", nm(a.outputs[0]), "|", b, "| vp", int(v.width), int(v.height), "sc", sc.x, sc.y, sc.width, sc.height, "| in", ins[:5])
        if a.outputs[0] in tex and tex[a.outputs[0]].width == 3440: final = a.outputs[0]; lastev = a.eventId
    big = [i for i, t in tex.items() if t.width == 3440 and t.creationFlags & rd.TextureCategory.ColorTarget]
    c.SetFrameEvent(lastev, True)
    for i in big:
        for h in c.PixelHistory(i, 150, 700, rd.Subresource(0, 0, 0), rd.CompType.Typeless):
            say("bar pixel", nm(i), "ev", h.eventId, "passed", h.Passed(), "after", [round(x, 3) for x in h.postMod.col.floatValue[:4]])
    c.Shutdown(); cap.Shutdown()
except Exception: say(traceback.format_exc())
say("done"); log.close(); os._exit(0)
