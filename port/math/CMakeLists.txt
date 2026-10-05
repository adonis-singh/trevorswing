# Wine's builtin ucrtbase math is musl's libm (Wine libs/musl), vendored in wine/ with renamed symbols.
set(MSM2_WINE_MATH
  wine/expf.c wine/exp2f_data.c wine/exp.c wine/exp_data.c wine/pow.c wine/pow_data.c wine/powf.c
  wine/powf_data.c wine/cosf.c wine/sinf.c wine/tanf.c wine/atanf.c wine/__cosdf.c wine/__sindf.c wine/__tandf.c
  wine/__rem_pio2f.c wine/__rem_pio2_large.c wine/round.c wine/scalbn.c wine/floor.c
  wine/atan2f.c wine/acosf.c wine/asinf.c wine/fabsf.c wine/sqrtf.c wine/sqrt_data.c wine/tanhf.c wine/expm1f.c
  wine/sinhf.c wine/coshf.c wine/__expo2f.c wine/logf.c wine/logf_data.c)
set_source_files_properties(${MSM2_WINE_MATH} PROPERTIES COMPILE_OPTIONS "-fno-builtin;-w")
target_sources(msm2port PRIVATE vec.cpp unit_vector.cpp trig.cpp slerp.cpp mat.cpp ease.cpp profile.cpp idiom.cpp crt.cpp qsort.cpp bitmap.cpp ${MSM2_WINE_MATH})
