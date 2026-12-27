# Used to find UI images that stop at the old 16:9 edges. Written for a 3440x1440 capture.
# Dumps every wide, simple UI quad: vertices in and out, constants, texture. env VIS_RDC, VIS_TAG
import renderdoc as rd, os, traceback, struct, sys
# RenderDoc doesn't set __file__, so the script's own location comes from the running code.
ROOT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(sys._getframe().f_code.co_filename))), "captures")
RDC = os.environ["VIS_RDC"]; TAG = os.environ["VIS_TAG"]
log = open(ROOT + "\\wide_%s.log" % TAG, "w")
def say(*a): log.write(" ".join(map(str, a)) + "\n"); log.flush()
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(RDC, "", None); res, c = cap.OpenCapture(rd.ReplayOptions(), None)
    tex = {t.resourceId: t for t in c.GetTextures()}; names = {r.resourceId: r.name for r in c.GetResources()}
    def walk(l):
        for a in l:
            if a.children: yield from walk(a.children)
            else: yield a
    saved = set()
    for a in walk(c.GetRootActions()):
        if not a.flags & rd.ActionFlags.Drawcall or a.outputs[0] not in tex or tex[a.outputs[0]].width != 3440: continue
        c.SetFrameEvent(a.eventId, False); s = c.GetD3D11PipelineState(); v = s.rasterizer.viewports[0]
        m = c.GetPostVSData(0, 0, rd.MeshDataStage.VSOut)
        if m.vertexResourceId == rd.ResourceId.Null() or not m.vertexByteStride: continue
        n = min(max(a.numIndices, 1), 400); d = c.GetBufferData(m.vertexResourceId, m.vertexByteOffset, n * m.vertexByteStride)
        P = [struct.unpack_from("<4f", d, o) for o in range(0, len(d) - 15, m.vertexByteStride)]
        P = [((x / w + 1) / 2 * v.width, (1 - y / w) / 2 * v.height) for x, y, z, w in P if w]
        if not P: continue
        x0, x1 = min(p[0] for p in P), max(p[0] for p in P); y0, y1 = min(p[1] for p in P), max(p[1] for p in P)
        pipe = c.GetPipelineState(); ro = [q.descriptor.resource for q in pipe.GetReadOnlyResources(rd.ShaderStage.Pixel)]
        t = [(names.get(i), tex[i].width, tex[i].height) for i in ro if i in tex]
        say(a.eventId, "n", a.numIndices, "x %d..%d y %d..%d" % (x0, x1, y0, y1), t)
        if x1 - x0 < 1100 or a.numIndices > 60: continue
        vb = pipe.GetVBuffers(); ib = pipe.GetIBuffer()
        for at in pipe.GetVertexInputs():
            if at.perInstance: continue
            b = vb[at.vertexBuffer]; ibd = c.GetBufferData(ib.resourceId, ib.byteOffset + a.indexOffset * ib.byteStride, a.numIndices * ib.byteStride) if a.flags & rd.ActionFlags.Indexed else b""
            idx = struct.unpack("<%d%s" % (len(ibd) // max(ib.byteStride, 1), "H" if ib.byteStride == 2 else "I"), ibd) if ibd else range(a.numIndices)
            vals = []
            for i in sorted(set(idx))[:12]:
                raw = c.GetBufferData(b.resourceId, b.byteOffset + at.byteOffset + (i + (a.baseVertex if ibd else a.vertexOffset)) * b.byteStride, at.format.compByteWidth * at.format.compCount)
                vals.append([round(q, 3) for q in struct.unpack("<%df" % at.format.compCount, raw)] if at.format.compByteWidth == 4 else raw.hex())
            say("   ", at.name, at.format.Name(), "stride", b.byteStride, vals)
        refl = pipe.GetShaderReflection(rd.ShaderStage.Vertex); sh = pipe.GetShader(rd.ShaderStage.Vertex)
        for k, cb in enumerate(refl.constantBlocks):
            u = pipe.GetConstantBlock(rd.ShaderStage.Vertex, k, 0).descriptor
            for var in c.GetCBufferVariableContents(pipe.GetGraphicsPipelineObject(), sh, rd.ShaderStage.Vertex, refl.entryPoint, k, u.resource, u.byteOffset, u.byteSize):
                say("    cb", cb.name, var.name, [round(q, 4) for q in var.value.f32v[:var.rows * var.columns]])
        for i in ro:
            if i in tex and i not in saved and tex[i].width <= 8192 and len(saved) < 14:
                saved.add(i); ts = rd.TextureSave(); ts.resourceId = i; ts.destType = rd.FileType.PNG
                c.SaveTexture(ts, ROOT + "\\wide_%s_%s.png" % (TAG, str(i).split("::")[-1])); say("    saved", str(i))
except Exception: say(traceback.format_exc())
say("done"); log.close(); os._exit(0)
