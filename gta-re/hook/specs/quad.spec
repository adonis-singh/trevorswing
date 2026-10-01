# GTA's full-screen quad draw fn_304240(effect, technique edx, pass r8d, &uv0 r9, &uv1 [rsp+0x28]): it sets the
# effect's QuadTexCoords to (uv1 - uv0, uv0) (0x304357) before the draw. Read by engine/tools/quad_rec.py.
hook quad 304240
  max_calls_per_frame 1024
  pre regs
  pre ret rsp 8
  pre uv0 r9 8
  pre uv1 [rsp+0x28] 8
