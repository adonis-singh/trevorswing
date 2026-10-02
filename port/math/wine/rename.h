/* Every external symbol of the vendored Wine/musl math gets an msm2_wine_ prefix so it cannot clash with
   the host C library. */
#ifndef MSM2_WINE_RENAME_H
#define MSM2_WINE_RENAME_H
#define expf msm2_wine_expf
#define exp msm2_wine_exp
#define __exp msm2_wine___exp
#define pow msm2_wine_pow
#define powf msm2_wine_powf
#define cosf msm2_wine_cosf
#define sinf msm2_wine_sinf
#define tanf msm2_wine_tanf
#define tanhf msm2_wine_tanhf
#define sinhf msm2_wine_sinhf
#define coshf msm2_wine_coshf
#define logf msm2_wine_logf
#define __logf_data msm2_wine___logf_data
#define expm1f msm2_wine_expm1f
#define atanf msm2_wine_atanf
#define atan2f msm2_wine_atan2f
#define acosf msm2_wine_acosf
#define asinf msm2_wine_asinf
#define fabsf msm2_wine_fabsf
#define sqrtf msm2_wine_sqrtf
#define __rsqrt_tab msm2_wine___rsqrt_tab
#define __cosdf msm2_wine___cosdf
#define __sindf msm2_wine___sindf
#define __tandf msm2_wine___tandf
#define __rem_pio2f msm2_wine___rem_pio2f
#define __rem_pio2_large msm2_wine___rem_pio2_large
#define round msm2_wine_round
#define scalbn msm2_wine_scalbn
#define floor msm2_wine_floor
#define __exp_data msm2_wine___exp_data
#define __exp2f_data msm2_wine___exp2f_data
#define __pow_log_data msm2_wine___pow_log_data
#define __powf_log2_data msm2_wine___powf_log2_data
/* declared in libm.h, not vendored */
#define __sin msm2_wine___sin
#define __cos msm2_wine___cos
#define __tan msm2_wine___tan
#define __sinl msm2_wine___sinl
#define __cosl msm2_wine___cosl
#define __tanl msm2_wine___tanl
#define __rem_pio2 msm2_wine___rem_pio2
#define __rem_pio2l msm2_wine___rem_pio2l
#define __expo2 msm2_wine___expo2
#define __expo2f msm2_wine___expo2f
#define __polevll msm2_wine___polevll
#define __p1evll msm2_wine___p1evll
#define __signgam msm2_wine___signgam
#define __lgamma_r msm2_wine___lgamma_r
#define __lgammaf_r msm2_wine___lgammaf_r
#endif
