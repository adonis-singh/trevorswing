# webline-render log

## Handoff

Owns rope points -> pixels: RopeManager render side (tube, knot strip, end cone, materials), MSM2 asset
loading at runtime, engine draw, GTA overlay. RE notes: docs/re/webline-render.md.

Done: spline tube builder ported byte-exact (port/webmesh/spline_tube.cpp, tests/webmesh/spline_tube_oracle);
simd.h fmadd_ps and cvtps_epi32.

Next: knot strip 2ddb1a0/2ddc4a0 port with an oracle; end cone transform ab39a0; aaca50 descriptor;
C++ loader for the materials and textures; engine draw; GTA DRAW_POLY overlay.

## 10-02

- simd.h: fmadd_ps (portable fma32 with daz/ftz and NaN order a, b, c like vfmadd231ps; native inline asm)
  and cvtps_epi32. simd_test 2349 ops, 0 mismatches; native_hashes.txt gained 3 lines.
- spline_tube_oracle: maps the exe, patches the calls in 2b1c760 and 2b17040 to stubs (allocators, GPU
  buffer, queue), runs the builder and the job, compares counts, bounds, vertices, halves, uv1, indices.
  20000 random ropes, 19976 built, 0 mismatches, 7.6 s.
  Fixes found by the oracle: bounds scale uses (k*e)^2; position grouping
  (f*c3*f + f*c2)*f + (f*c1 + p); rec[0] must point at a subset block; 2b15310 is the release path.
