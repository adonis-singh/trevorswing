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

## 10-02 20:45 knots, web look, host drawer, Peter map start

- BuildRopeKnots (2b4a4c0) bit-exact: spline_tube_oracle 20000 ropes, 664349 knots (merged 4c3af284).
- msm2::assets LoadModel / LoadConfig, LoadWebLook (merged 1a589723, 2f1c9e83); msm2_assets_test PASS.
- Host drawer (7e7c5422, branch): tube + knots as DRAW_POLY on each WebRopes polyline (webline 823f468d).
  Native count (scratch look/budget.cpp): 5 m rope 22 knots 28k tris, 15 m 67 / 73k, 30 m 108 / 126k (front-
  facing about half); build 0.04-0.3 ms. Knot models 0-2 are 3-4k tris (LOD1 half), 3-6 are 230-340 tris.
  Cap 6000 polys/frame until the GTA probe measures the real budget.
- End cone ab39a0 mapped (docs/re/webline-render.md): sweep + 4 leg rays, jointed cone; not ported.
- Peter: recordings show the red/blue suit (hero_spiderman_body.model, 76 meshes, 8 LODs, LOD0 12 meshes
  ~145k tris, 12 materials). Skinned mesh blob: 16 B vertices, 4 B/vertex stream at entry +0x44, second
  4 B stream at +0x48 when flags (+0x14) bit 4, indices at entry +0xc, skin weights +0x4c, skin batches +0x50:
  one u32 per 32 vertices {u16 offset / 4, u8 bits 5-7 influences - 1, u8 vertex count}, then per vertex
  influences x {u8 bone delta, u8 weight}: joint = running sum of the deltas (skeleton order, 233 joints),
  weights sum to 256. Check: weighted bind joint position vs vertex, median 0.10 m (raw indices: 0.38 m); vertex 0
  (left shoulder) = spine_B_helper2 .05, chest .41, LF_clavicle .27, LF_uparm_bind_1 .10, _2 .18. Suit -> body + mask models come from the suit item configs (Overstrike SuitsMenuInstaller_MSM2).

## 10-02 21:15 HD textures, GDeflate

- Texture HD mips are the asset's entry in the second toc span; their archive blocks are DSAR type 2, GDeflate
  (DirectStorage tile streams, 64 KiB tiles, 32-lane Deflate64). port/assets/gdeflate.cpp decodes them.
  Check (scratch gdeflate/cmp.cpp vs NVIDIA libdeflate gdeflate): tex_char_spid_c 1991 blocks 2.4 GB and
  tex_char_misc 3016 blocks 3.3 GB, 0 bytes differ. msm2_assets_test PASS with Peter's leg albedo (2048^2 BC7,
  9 mips) and body LOD0 + its 12 materials.
- Host web drawer parked on branch webline-render-webdraw until the gta5b probe (queue after zip-port).
