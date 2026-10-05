/* Wine's string comparison (CompareStringEx over the sortdefault.nls sort keys). Copyright the Wine project authors,
 * LGPL 2.1 or later; extracted from GE-Proton 11-3's Wine (ValveSoftware/wine proton_10.0, dlls/kernelbase/locale.c).
 * Below the shim, every definition is Wine's text as it is there (wine_sort_body.c). The locale's sort is chosen by
 * the caller (Wine's get_language_sort reads the registry's Nls\Sorting\Ids along the locale's parents) and passed
 * as its GUID. */
#include "wine_nls.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef uint16_t WCHAR; typedef uint32_t DWORD; typedef int BOOL; typedef unsigned int UINT; typedef uint16_t USHORT;
typedef uint16_t WORD; typedef uint8_t BYTE; typedef int INT; typedef size_t SIZE_T; typedef intptr_t LPARAM;
typedef struct { uint32_t Data1; uint16_t Data2, Data3; uint8_t Data4[8]; } GUID;
typedef struct { DWORD dwNLSVersionInfoSize, dwNLSVersion, dwDefinedVersion, dwEffectiveId; GUID guidCustomVersion; } NLSVERSIONINFO;
#define WINAPI
#define TRUE 1
#define FALSE 0
#define NORM_IGNORECASE            0x00000001
#define NORM_IGNORENONSPACE        0x00000002
#define NORM_IGNORESYMBOLS         0x00000004
#define SORT_DIGITSASNUMBERS       0x00000008
#define LINGUISTIC_IGNORECASE      0x00000010
#define LINGUISTIC_IGNOREDIACRITIC 0x00000020
#define SORT_STRINGSORT            0x00001000
#define NORM_IGNOREKANATYPE        0x00010000
#define NORM_IGNOREWIDTH           0x00020000
#define NORM_LINGUISTIC_CASING     0x08000000
#define LOCALE_USE_CP_ACP          0x40000000
#define LCMAP_SORTKEY              0x00000400
#define LCMAP_BYTEREV              0x00000800
#define CSTR_LESS_THAN    1
#define CSTR_EQUAL        2
#define CSTR_GREATER_THAN 3
#define ERROR_INVALID_PARAMETER 87
#define ERROR_INSUFFICIENT_BUFFER 122
#define ERROR_INVALID_FLAGS 1004
#define HEAP_ZERO_MEMORY 8
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define max(a,b) ((a) > (b) ? (a) : (b))
#define min(a,b) ((a) < (b) ? (a) : (b))
#define MAKELONG(low,high) ((int32_t)(((WORD)(low)) | (((uint32_t)((WORD)(high))) << 16)))
#define FIXME(...) do {} while (0)
#define TRACE(...) do {} while (0)
#define WARN(...) do {} while (0)
#define ERR(...) do {} while (0)
#define RtlUshortByteSwap(x) ((WORD)(((x) << 8) | ((x) >> 8)))
static int wcsncmp(const WCHAR *a, const WCHAR *b, size_t n)
{
    if (n <= 0) return 0;
    while ((--n > 0) && *a && (*a == *b)) { a++; b++; }
    return *a - *b;
}
static void SetLastError(DWORD e) { wine_nls_set_last_error(e); }
static int lstrlenW(const WCHAR *s) { int n = 0; while (s[n]) n++; return n; }
static void *GetProcessHeap(void) { return NULL; }
/* ntdll's heap for the extract's own buffers (never handed to the program) */
static void *RtlAllocateHeap(void *heap, DWORD flags, SIZE_T size) { (void)heap; return flags & HEAP_ZERO_MEMORY ? calloc(1, size) : malloc(size); }
static int RtlFreeHeap(void *heap, DWORD flags, void *p) { (void)heap; (void)flags; free(p); return 1; }
static void NtGetNlsSectionPtr(DWORD type, DWORD id, void *unused, void **ptr, SIZE_T *size)
{
    (void)unused; *size = 0;
    if (!(*ptr = (void *)wine_nls_section(type, id))) wine_nls_stop("sortdefault.nls");
}
/* load_sortdefault_nls sizes the per-locale cache of get_language_sort, which the caller replaces */
static const struct { UINT nb_lcnames; } locale_table_one = { 1 }, *locale_table = &locale_table_one;
struct sortguid;
static const struct sortguid **locale_sorts;
static const struct sortguid *find_sortguid( const GUID *guid );
static const GUID *requested_sort;
static const struct sortguid *get_language_sort( const WCHAR *name ) { (void)name; return find_sortguid( requested_sort ); }

#include "wine_sort_body.c"

int wine_CompareStringEx(const void *sort_guid, uint32_t flags, const uint16_t *str1, int len1, const uint16_t *str2, int len2)
{
    static int loaded;
    if (!loaded) { load_sortdefault_nls(); loaded = 1; }
    requested_sort = sort_guid;
    if (!find_sortguid( requested_sort )) wine_nls_stop("a sort GUID that sortdefault.nls does not have");
    return CompareStringEx( NULL, flags, str1, len1, str2, len2, NULL, NULL, 0 );
}
