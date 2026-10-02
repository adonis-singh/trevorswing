// CRT imports of the lift.py translations: Wine builtin ucrtbase (GE-Proton 11-3), the CRT the reference game runs
// with, on port/math (crt.cpp; tse_vehphys_replay --bindings checks them against that ucrtbase). Global functions:
// a file that includes runtime.h inside a namespace includes this header at file scope first.
#pragma once
#include <cstdint>

float crtSinf(float x);
float crtCosf(float x);
float crtTanf(float x);
float crtTanhf(float x);
float crtSinhf(float x);
float crtCoshf(float x);
float crtLogf(float x);
float crtAtanf(float x);
float crtAcosf(float x);
float crtAsinf(float x);
float crtExpf(float x);
float crtAtan2f(float y, float x);
float crtPowf(float x, float y);
float crtSqrtf(float x);
// rand (msvcrt misc.c) on one seed; ucrtbase keeps one per thread, and the translations run on one.
extern uint32_t crtRandSeed;
uint64_t crtRand();
