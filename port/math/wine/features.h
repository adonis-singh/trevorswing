/* Replaces musl's src/internal/features.h (Wine libs/musl). */
#ifndef MSM2_WINE_FEATURES_H
#define MSM2_WINE_FEATURES_H
#include "rename.h"
#define weak
#define hidden
#define weak_alias(old, new)
#endif
