# Dev-only (too heavy for the test set, ~1.4 M calls and ~300 MB per session): collision queries issued and
# read inside the web-zip targeting functions (tests/zip, matched by return address and record order).
# Use together with testset/zip.spec.
# Collision result lookup (handle*) -> result (first hit record: +0x8 id, +0x18 position).
hook zip_cq_result 2beea10
  pre  ret    rsp 8
  pre  h      rcx 4
  post hit    [rax] 0x40
# Collision sweep / ray issue (mgr, u32* handle, params, from* r9, to* [rsp+0x28], radius [rsp+0x30]).
hook zip_cq_sweep 2c00900
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  pre  rad    rsp+0x30 4
  post h      rax 4
hook zip_cq_ray 2c006d0
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  post h      rax 4
# Hit entity id (result, u32* out, hit index).
hook zip_cq_id 2bf17e0
  pre  ret    rsp 8
  post id     @rdx 4
