# engine-world log

## Handoff

- State: importer (engine/importer, .NET 10 + CodeWalker.Core) imports downtown into data/engine/cache/*.tsc; C++ runtime
  (engine/src/core) loads it with 0 problems (`tse_verify`); collision matches Phase 1 on all 6712 records
  (`engine/tools/verify_collision.py`). Vulkan renderer (engine/src/render) builds; renders not produced yet.
- Rebuild: `engine/importer/build.sh`, then
  `dotnet data/engine/bin/tsimport/tsimport.dll ~/Games/GTAV data/engine/cache -1100 700 -1500 100` (~95 s).
  C++: `cmake -S . -B build/engine-dev -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang && cmake --build build/engine-dev`.
- Next: render the 11 reference cameras (engine/tools/cameras.txt), side-by-side images, docs/engine/ARCHITECTURE.md.

## 2026-09-30

- Importer written and run: 75,785 entities, 16,070 drawables, 31,545 textures, 2,713 collision bounds, timecycle
  (17 weathers). 292 import failures, all explained (see import_report.json and the verification entry below).
- `tse_verify data/engine/cache`: problems 0. 365 vertices in 16 geometries have NaN uv0 in the source vertex data
  (e.g. bh1_09_bld_03_adlegs.ydr, prop_gascyl_02a.yft); positions are all finite.
- `tse_collision_dump` + `verify_collision.py`: Phase 1 records 6712, matched 6712, count mismatches 0, geometry
  mismatches 0; 1,882,344 triangles compared vertex by vertex, max abs error 0.12 mm (float32 at ~1 km).
