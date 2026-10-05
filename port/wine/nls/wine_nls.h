/* Code pages and character types as Wine's kernelbase answers them (GE-Proton 11-3's Wine, proton_10.0), over
 * Wine's own NLS tables (share/wine/nls). wine_nls.c holds Wine's code (LGPL 2.1, the Wine authors), extracted from
 * dlls/kernelbase/locale.c, dlls/ntdll/locale.c and dlls/ntdll/locale_private.h with a shim for its types. */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* The host: an NLS file's contents (type 9 sortdefault.nls, 11 c_<id>.nls; NULL when it does not exist), the
 * thread's Win32 last error, and a stop for paths this extract does not hold. */
const void *wine_nls_section(unsigned int type, unsigned int id);
void wine_nls_set_last_error(uint32_t error);
void wine_nls_stop(const char *what);
/* the ANSI and OEM code pages of the process (Wine's ansi_cpinfo/oem_cpinfo) */
void wine_nls_init(unsigned int ansi, unsigned int oem);
int wine_MultiByteToWideChar(unsigned int codepage, uint32_t flags, const char *src, int srclen, uint16_t *dst, int dstlen);
int wine_WideCharToMultiByte(unsigned int codepage, uint32_t flags, const uint16_t *src, int srclen, char *dst, int dstlen,
                             const char *defchar, int *used);
int wine_GetCPInfo(unsigned int codepage, void *cpinfo);  /* CPINFO {MaxCharSize, DefaultChar[2], LeadByte[12]} */
int wine_IsValidCodePage(unsigned int codepage);
int wine_LCMapCase(uint32_t flags, const uint16_t *src, int srclen, uint16_t *dst, int dstlen);
/* CompareStringEx with the locale's sort (its GUID, 16 bytes): CSTR_LESS_THAN 1 / EQUAL 2 / GREATER_THAN 3, 0 on error */
int wine_CompareStringEx(const void *sort_guid, uint32_t flags, const uint16_t *str1, int len1, const uint16_t *str2, int len2);
int wine_GetStringTypeW(uint32_t type, const uint16_t *src, int count, uint16_t *chartype);
#ifdef __cplusplus
}
#endif
