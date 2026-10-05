# Wine code the platform runs as Wine has it (LGPL, the Wine authors): code pages and character types.
add_library(tse_winenls STATIC nls/wine_nls.c)
target_include_directories(tse_winenls PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/nls)
target_compile_options(tse_winenls PRIVATE -w)
