#!/usr/bin/env bash
# Regenerates engine/src/boot/boot.inc, translated whole by engine/tools/lift.py: the GTA boot steps tse_game runs
# (engine/src/boot/boot.h): the static initializers, WinMain and its main thread's startup, GTA's init 0x509bf0 up to
# the cut below, CPhysics init 0x10460e0 and the simulator's add-object 0x107f1b0. The statements call engine/src/boot/boot.cpp. GTA's threads
# run one at a time (boot.cpp switches at waits, sleeps and pause).
# Usage: lift_boot.sh (regenerate) | lift_boot.sh check (what in the tree does not translate)
set -euo pipefail
cd "$(dirname "$0")/../../.."
host=(
  --call '241acd8=g[0]=1;' --call '1ed32f0=g[0]=0;'
  --call '149060=g[0]=hostPoolSize(g[1],static_cast<uint32_t>(g[2]),static_cast<int32_t>(g[8]));'
  --call '241a7cc=g[0]=0;' --call '241a7bc=__builtin_trap();'
  --call '241aa30=(void)0;'
  --icall '51227f4=g[0]=hostStricmp(g[1],g[2]);'
  --icall '512130c=g[0]=hostCreateMutex(g[2],g[8]);' --icall '5121324=g[0]=hostCreateSemaphore(g[2],g[8],g[9]);'
  --icall '512132c=g[0]=hostCreateSemaphore(g[2],g[8],g[9]);' --icall '5121784=g[0]=hostWaitForSingleObject(g[1],g[2]);'
  --site '138198=g[0]=hostWaitForSingleObject(g[1],g[2]);' --pause 'hostYield();'
  --icall '51216ac=g[0]=hostSetEvent(g[1],true);' --icall '5121664=g[0]=hostSetEvent(g[1],false);'
  --icall '51212d4=g[0]=hostCloseHandle(g[1]);' --icall '5121654=g[0]=hostReleaseSemaphore(g[1],g[2],g[8]);'
  --icall '5121374=hostEnterCriticalSection(g[1]);' --icall '51215ac=hostLeaveCriticalSection(g[1]);'
  --icall '512157c=g[0]=hostInitializeCriticalSection(g[1],g[2]);' --icall '5121354=hostDeleteCriticalSection(g[1]);'
  --icall '5121574=(void)hostInitializeCriticalSection(g[1],0);' --icall '512173c=g[0]=hostTryEnterCriticalSection(g[1]);'
  --icall '512292c=g[0]=static_cast<uint32_t>(crtRand());' --icall '5121f0c=g[0]=hostTimeGetTime();'
  --icall '512162c=wr<uint64_t>(g[1], hostCounter()); g[0] = 1;'
  --icall '5121634=wr<uint64_t>(g[1], hostFrequency()); g[0] = 1;'
  --icall '283dcd0=g[0]=hostStrcpyS(g[1],g[2],g[8]);' --icall '51223d4=g[0]=hostStrchr(g[1],g[2]);'
  --icall '51223e4=g[0]=hostStrstr(g[1],g[2]);' --icall '512285c=g[0]=hostStrcmp(g[1],g[2]);'
  --icall '512288c=g[0]=hostStrncmp(g[1],g[2],g[8]);' --icall '51223dc=g[0]=hostStrrchr(g[1],g[2]);'
  --icall '5122844=g[0]=hostIsspace(g[1]);' --icall '5122784=g[0]=hostAtoi(g[1]);'
  --icall '5122904=g[0]=hostWcsncpyS(g[1],g[2],g[8],g[9]);' --icall '51228f4=g[0]=hostWcsncatS(g[1],g[2],g[8],g[9]);'
  --icall '512276c=g[0]=hostItowS(g[1],g[2],g[8],g[9]);'
  --icall '51215f4=g[0]=hostMultiByteToWideChar(g[1],g[2],g[8],g[9],g[4]);'
  --icall '512244c=g[0]=hostVsprintf(g[1],g[2],g[8],g[9],g[4]);' --icall '512245c=g[0]=hostVsscanf(g[1],g[2],g[8],g[9],g[4]);'
  --icall '512171c=hostSleep(g[1]);'
  # the watchdog 0x12c4c0 calls QueryPerformanceCounter, Sleep and timeGetTime through registers
  --site '12c617=wr<uint64_t>(g[1], hostCounter()); g[0] = 1;' --site '12c6a2=hostSleep(g[1]);'
  --site '12c6ce=g[0]=hostTimeGetTime();'
  # the startup hook's hardware info thread 0x1300a0 (WMI, for the telemetry writers 0xedc10/0xee020 only) is not
  # started; its readers wait on 0x2e2a1b1, which stays 1
  --site '132b89=g[0]=0;'
  --icall '5121c3c=hostUnportedImport("?_Xlength_error@std@@YAXPEBD@Z",g[4]);' --icall '5121334=g[0]=hostCreateThread(g[2],g[8],g[9],g[4]);'
  --icall '481fb40=__builtin_trap();'
  --icall '51216fc=g[0]=1;' --icall '512145c=g[0]=hostGetFullPathName(g[1],static_cast<uint32_t>(g[2]),g[8],g[9]);'
  --icall '512282c=hostUnportedImport("_wcsupr_s",g[4]);'
  --icall '512148c=g[0]=hostGetModuleHandleA(g[1]);'
  --icall '51217a4=g[0]=hostWideCharToMultiByte(g[8],g[9],g[4]);' --icall '51228ec=g[0]=hostWcslen(g[1]);'
  --icall '51218fc=hostMessageBox(g[2],g[8]);' --icall '5122584=hostUnportedImport("_invalid_parameter_noinfo_noreturn",g[4]);' --icall '512234c=hostUnportedImport("_CxxThrowException",g[4]);'
  --icall '51214b4=g[0]=hostGetProcAddress(g[1],g[2]);' --icall '512289c=g[0]=hostStrncpyS(g[1],g[2],g[8],g[9]);'
  --icall '51213f4=g[0]=~0ull;'
  --icall '512278c=x[0]=simd::castpd_ps(simd::set_sd(hostStrtod(g[1],g[2])));'
  --icall '283dbf0=x[0]=simd::castpd_ps(simd::set_sd(hostStrtod(g[1],g[2])));'
  --icall '5122774=g[0]=hostStrtoui64(g[1],g[2],g[8]);' --icall '283dbd8=g[0]=hostStrtoui64(g[1],g[2],g[8]);'
  --icall '5122794=g[0]=hostStrtol(g[1],g[2],g[8]);' --icall '283dbf8=g[0]=hostStrtol(g[1],g[2],g[8]);'
  --icall '512279c=g[0]=hostStrtoul(g[1],g[2],g[8]);' --icall '5121724=hostUnportedImport("TerminateProcess",g[4]);'
  --icall '51225ac=g[0]=hostSetErrno(g[1]);' --icall '512254c=g[0]=hostGetErrno(g[1]);'
  --icall '51225c4=hostUnportedImport("abort",g[4]);' --icall '283d7f8=hostUnportedImport("_purecall",g[4]);'
  --icall '5122384=hostUnportedImport("__std_exception_destroy",g[4]);' --icall '5121c34=hostUnportedImport("?_Xbad_function_call@std@@YAXXZ",g[4]);'
  --icall '512140c=g[0]=hostGetCurrentThreadId();' --icall '51214fc=hostSystemInfo(g[1]);' --icall '5121604=g[0]=hostHandle();'
  --icall '5121404=g[0]=hostGetCurrentThread();' --icall '5122974=g[0]=hostGetThreadContext(g[1],g[2]);'
  --icall '5121674=g[0]=hostResumeThread(g[1]);' --icall '283c7e0=hostUnportedImport("ExitProcess",g[4]);'
  --icall '512249c=hostUnportedImport("fflush",g[4]);'
  --icall '5122804=g[0]=hostStrnicmp(g[1],g[2],g[8]);'
  # not taken under the reference: GetLogicalProcessorInformationEx (GetProcessGroupAffinity fails), the DirectStorage
  # device 0x107700 (only with -forceds, or on Windows 11 from an NVMe drive), Breakpad's crash server client
  # (GTA passes no pipe) and the exit file's write (GetCurrentProcessId)
  --icall '51228e4=g[0]=hostWcscpyS(g[1],g[2],g[8]);'
  --icall '51214bc=g[0]=hostGetProcessAffinityMask(g[2],g[8]);' --icall '5121474=hostUnportedImport("GetLogicalProcessorInformationEx",g[4]);'
  --icall '5121f34=hostUnportedImport("CallNtPowerInformation",g[4]);' --icall '51213fc=hostUnportedImport("GetCurrentProcessId",g[4]);'
  # GetConsoleWindow: a GUI exe has no console under Wine (0, measured), so the startup hook does not ShowWindow it
  --icall '51213ec=g[0]=0;' --icall '51219a4=g[0]=hostShowWindow(g[1],g[2]);'
  --icall '512248c=g[0]=hostWfopen(g[1],g[2]);' --icall '51224b4=g[0]=hostFgetws(g[1],g[2],g[8]);'
  --icall '5122494=g[0]=hostFclose(g[1]);' --icall '512290c=g[0]=hostWcstokS(g[1],g[2],g[8]);'
  --icall '51227ac=g[0]=hostWcstombs(g[1],g[2],g[8]);'
  # GetUserDefaultLocaleName and LocaleNameToLCID: the language comes from -rglLanguage (0x12f440)
  --icall '5121524=hostUnportedImport("GetUserDefaultLocaleName",g[4]);' --icall '51215e4=hostUnportedImport("LocaleNameToLCID",g[4]);'
  --icall '51225bc=hostWassert(g[1],g[2],g[8]);' --icall '512170c=g[0]=hostSetUnhandledExceptionFilter(g[1]);'
  --icall '51225b4=g[0]=hostSetInvalidParameterHandler(g[1]);' --icall '512239c=g[0]=hostSetPurecallHandler(g[1]);'
  --icall '512246c=g[0]=hostVswprintf(g[1],g[2],g[8],g[9],g[4]);' --site '241e9ab=g[0]=hostUuidCreate(g[0],g[1]);'
  --site '141a4f=g[0]=hostGetLogicalProcessorInformation(g[0],g[1],g[2]);'
  --site '141b82=g[0]=hostGetLogicalProcessorInformation(g[7],g[1],g[2]);' --site '141b8c=g[0]=hostGetLastError();'
  --call '107700=__builtin_trap();' --call '242e280=__builtin_trap();' --call '242e330=__builtin_trap();'
  --call '242e400=__builtin_trap();'
  --icall '5122824=g[0]=hostWcsnicmp(g[1],g[2],g[8]);' --icall '51228c4=g[0]=hostTowupper(g[1]);'
  --icall '51223ec=g[0]=hostWcschr(g[1],g[2]);' --icall '5122964=g[0]=hostGetenv(g[1]);'
  --icall '5121454=g[0]=hostGetFinalPathNameByHandle(g[1],g[2],g[8],g[9]);' --icall '5121abc=g[0]=hostRegCloseKey(g[1]);'
  --icall '5121a64=hostFree(g[1]);' --icall '51214c4=g[0]=hostGetProcessGroupAffinity();'
  --icall '512136c=g[0]=hostDeviceIoControl(g[1],g[2]);'
  --icall '5121ae4=g[0]=hostRegOpenKeyExW(g[1],g[2],g[4]);' --icall '5121ddc=hostUnportedImport("VerQueryValueW",g[4]);'
  --icall '5121dc4=g[0]=hostGetFileVersionInfoSize(g[1],g[2]);'
  --icall '5121dcc=g[0]=hostGetFileVersionInfo(g[1],g[8],g[9]);'
  --icall '5121dd4=g[0]=hostVerQueryValue(g[1],g[2],g[8],g[9]);'
  --icall '5122504=g[0]=hostWargv();' --icall '51224fc=g[0]=hostArgv();' --icall '51224f4=g[0]=hostArgc();'
  --icall '5122524=g[0]=hostConfigureWideArgv(g[1]);'
  # the UCRT's setup in the CRT's C initializers: ucrtbase's own state, which the host's CRT functions stand in for
  # (_set_app_type, _set_fmode, __p__commode, __setusermatherr, _configthreadlocale answering the global locale 2,
  # _initialize_wide_environment, _set_new_mode); InitializeSListHead zeroes the header. The exe's onexit tables
  # take 0x241a990's -1 path without _initialize_onexit_table. Not taken: the CRT's fast fail 0x241b1a0, and
  # The same unnamed event host handles CreateEventW in display init and the statics' fallback.
  --call '241b1a0=__builtin_trap();' --icall '51212f4=g[0]=hostCreateEvent(g[2],g[8],g[9]);'
  # Breakpad's minidump (0x242e5b0, 0x241e700): its thread 0x241dd80 writes one after a crash
  --call '242e5b0=__builtin_trap();' --call '241e700=__builtin_trap();'
  --icall '51225a4=(void)0;' --icall '5122484=g[0]=0;' --icall '5122424=g[0]=hostCommode();'
  --icall '5122604=(void)0;' --icall '51225ec=g[0]=2;' --icall '5122564=g[0]=0;' --icall '5122944=g[0]=0;'
  --icall '5121584=wr<uint64_t>(g[1],0); wr<uint64_t>(g[1]+8,0);'
  --icall '512255c=hostUnportedImport("_initialize_onexit_table",g[4]);'
  --icall '5121494=g[0]=hostGetModuleHandleW(g[1]);' --icall '512179c=g[0]=0;'
  --icall '5121484=g[0]=hostGetModuleFileName(g[1],g[2],g[8]);' --icall '5121694=g[0]=hostSetCurrentDirectory(g[1]);'
  --icall '5121e0c=g[0]=hostWsaStartup(g[1],g[2]);' --icall '5121df4=g[0]=hostWsaCleanup();'
  --icall '5121ef4=g[0]=0;'
  --icall '5121594=hostUnportedImport("IsProcessorFeaturePresent",g[4]);' --icall '5121afc=hostUnportedImport("RegQueryValueExW",g[4]);'
  --site '242edb2=__builtin_trap();' --call '242ea70=__builtin_trap();' --call '242da24=__builtin_trap();'
  --icall '5121304=g[0]=hostCreateFile(g[1],g[2],g[4]);' --icall '512163c=g[0]=hostReadFile(g[1],g[2],g[8],g[9],g[4]);'
  --icall '51216c4=g[0]=hostSetFilePointerEx(g[1],g[2],g[8],g[9]);' --icall '5121444=g[0]=hostGetFileSizeEx(g[1],g[2]);'
  --icall '512142c=g[0]=hostGetFileAttributesEx(g[1],g[2],g[8]);' --icall '5121434=g[0]=hostGetFileAttributes(g[1]);'
  --icall '5121464=g[0]=hostGetLastError();' --icall '5122884=g[0]=hostStrncat(g[1],g[2],g[8]);'
  --icall '51216b4=hostUnportedImport("SetFileAttributesW",g[4]);' --icall '51213c4=hostUnportedImport("FindNextFileW",g[4]);' --icall '512139c=hostUnportedImport("FindClose",g[4]);'
  --icall '5121364=hostUnportedImport("DeleteFileW",g[4]);' --icall '51217ac=hostUnportedImport("WriteFile",g[4]);' --icall '51213b4=hostUnportedImport("FindFirstFileW",g[4]);'
  --icall '512169c=hostUnportedImport("SetEndOfFile",g[4]);' --icall '51215ec=hostUnportedImport("MoveFileExW",g[4]);' --icall '51212dc=g[0]=hostCreateDirectory(g[1]);'
  --icall '51228cc=g[0]=hostWcscmp(g[1],g[2]);' --icall '51223f4=g[0]=hostWcsrchr(g[1],g[2]);'
  --icall '512286c=g[0]=hostStrcpyS(g[1],g[2],g[8]);' --icall '51212e4=g[0]=hostCreateEvent(g[2],g[8],g[9]);'
  --icall '51216cc=hostUnportedImport("SetFileTime",g[4]);' --icall '512165c=hostUnportedImport("RemoveDirectoryW",g[4]);'
  --icall '5122464=g[0]=hostVswprintf(g[1],g[2],g[8],g[9],g[4]);'
  --icall '5122454=g[0]=hostVsprintf(g[1],g[2],g[8],g[9],g[4]);'
  --icall '283d8b8=g[0]=hostVsprintf(g[1],g[2],g[8],g[9],g[4]);'
  --icall '512175c=g[0]=hostVirtualAlloc(g[1],g[2]);' --icall '5121764=g[0]=hostVirtualFree(g[1],g[2],g[8]);'
  --icall '5122744=g[0]=hostTime64(g[1]);' --icall '5122934=crtRandSeed=static_cast<uint32_t>(g[1]);'
  --icall '5122064=wr<uint64_t>(g[1],hostHandle()); g[0]=0;' --icall '5122034=g[0]=hostGenRandom(g[2],g[8]);'
  --icall '5121fdc=g[0]=0;' --icall '512241c=g[0]=0;' --icall '51224dc=g[0]=0;'
  --icall '512176c=wr<uint32_t>(g[9],4); g[0]=1;' --icall '5122084=hostGenRandom(g[1],16); g[0]=0;'
  --icall '5121e54=g[0]=hostGethostname(g[1],g[2]);' --icall '5121e44=g[0]=11001;' --icall '5121e3c=hostUnportedImport("freeaddrinfo",g[4]);'
  --icall '5122874=g[0]=hostStrcspn(g[1],g[2]);' --icall '51223ac=g[0]=hostMemchr(g[1],g[2],g[8]);'
  --icall '51223b4=g[0]=hostMemcmp(g[1],g[2],g[8]);'
  --site '241a6ae=__builtin_trap();' --site '241a703=(void)0;'
  --icall '51219fc=g[0]=hostShGetFolderPath(g[2],g[4]);' --icall '512155c=g[0]=hostGlobalMemoryStatusEx(g[1]);'
  --icall '5121a3c=g[0]=0;' --icall '5121ab4=g[0]=hostOpenProcessToken(g[8]);' --icall '51215b4=g[0]=hostLoadLibraryA(g[1]);'
  --icall '51228ac=g[0]=hostStrtok(g[1],g[2]);' --icall '5121534=g[0]=hostGetVersionEx(g[1]);'
  --icall '5122854=g[0]=hostStrcat(g[1],g[2]);' --icall '51228a4=g[0]=hostStrspn(g[1],g[2]);'
  --icall '5121adc=g[0]=hostRegOpenKeyExA(g[1],g[2],g[4]);' --icall '5121a44=g[0]=0;' --icall '512291c=hostUnportedImport("bsearch",g[4]);'
  --icall '512277c=x[0]=simd::castpd_ps(simd::set_sd(hostStrtod(g[1],0)));'
  --icall '283dbe0=x[0]=simd::castpd_ps(simd::set_sd(hostStrtod(g[1],0)));'
  --icall '51225f4=hostUnportedImport("localeconv",g[4]);' --icall '512242c=hostUnportedImport("__stdio_common_vfprintf",g[4]);' --icall '5121a9c=g[0]=hostCreateWellKnownSid(g[1],g[2],g[8],g[9]);'
  --icall '51219f4=wr<uint64_t>(g[9],0); g[0]=0x80004005;'
  --icall '51218ac=g[0]=hostGetSystemMetrics(g[1]);'
  --qsort 10f82f0 --qsort 158a090 --qsort 1d41ac0 --qsort 1d456e0
  --icall '5121b74=hostUnportedImport("PSGetPropertyKeyFromName",g[4]);' --icall '5121a94=g[0]=hostCheckTokenMembership(g[8]);' --icall '5121a2c=hostUnportedImport("CoCreateInstance",g[4]);'
  --icall '5121af4=g[0]=hostRegQueryValueExA(g[1],g[2],g[9],g[4]);' --icall '512243c=hostUnportedImport("__stdio_common_vsnprintf_s",g[4]);'
  --icall '5121a6c=(void)0;' --icall '5121aac=hostUnportedImport("GetTokenInformation",g[4]);' --icall '5121b34=hostUnportedImport("SysAllocString",g[4]);'
  --icall '5121a54=hostUnportedImport("CoSetProxyBlanket",g[4]);'
  --icall '5121b44=hostUnportedImport("SysFreeString",g[4]);' --icall '5121544=g[0]=hostGetVolumeNameForVolumeMountPoint(g[1]);' --icall '51219d4=hostUnportedImport("wsprintfW",g[4]);'
  --icall '5121c44=hostUnportedImport("?_Xout_of_range@std@@YAXPEBD@Z",g[4]);'
  --icall '5121b64=hostUnportedImport("VariantInit",g[4]);' --icall '51215cc=g[0]=hostLoadLibraryW(g[1]);' --icall '5121a04=g[0]=hostShGetKnownFolderPath(g[1],g[2],g[9]);'
  --icall '5121b5c=hostUnportedImport("VariantClear",g[4]);' --icall '51218cc=g[0]=hostGetWindowLongPtrA(g[1],g[2]);' --icall '5121e2c=hostUnportedImport("closesocket",g[4]);'
  --icall '5122124=g[0]=1;'
  --icall '5121b1c=hostUnportedImport("SafeArrayDestroy",g[4]);' --icall '5121b54=hostUnportedImport("VariantChangeType",g[4]);'
  --icall '5121b2c=hostUnportedImport("SafeArrayGetUBound",g[4]);' --icall '5121b24=hostUnportedImport("SafeArrayGetLBound",g[4]);' --icall '5121b14=hostUnportedImport("SafeArrayAccessData",g[4]);'
  --icall '5121b0c=hostUnportedImport("GetErrorInfo",g[4]);' --icall '51213d4=hostUnportedImport("FormatMessageW",g[4]);'
  --icall '512178c=hostUnportedImport("WaitForSingleObjectEx",g[4]);' --icall '51213cc=hostUnportedImport("FormatMessageA",g[4]);'
  --icall '5121564=g[0]=hostInitOnceBeginInitialize(g[1],g[2],g[8],g[9]);'
  --icall '512156c=g[0]=hostInitOnceComplete(g[1],g[2],g[8]);'
  # Unported display enumeration and its error paths fail explicitly.
  --icall '51215dc=g[0]=hostLocalFree(g[1]);' --icall '512196c=g[0]=hostSetProcessDpiAwarenessContext(g[1]);'
  --icall '5121ad4=hostUnportedImport("RegOpenKeyA",g[4]);' --icall '5121824=g[0]=hostEnumDisplayMonitors(g[1],g[2],g[8],g[9],g[4]);'
  --icall '51228dc=g[0]=hostWcscpy(g[1],g[2]);' --icall '5121924=g[0]=hostQueryDisplayConfig(g[1],g[2],g[8],g[9],g[4]);'
  --icall '51221dc=g[0]=hostCmInterfaceSize(g[1],g[2],g[8],g[9]);' --icall '51216dc=hostSetLastError(g[1]);'
  --icall '5121ac4=hostUnportedImport("RegEnumKeyA",g[4]);' --icall '512182c=hostUnportedImport("EnumDisplaySettingsA",g[4]);'
  --icall '5121904=g[0]=hostMonitorFromPoint(g[1],g[2]);' --icall '51221d4=g[0]=hostCmInterfaceList(g[1],g[2],g[8],g[9],g[4]);'
  --icall '5121894=g[0]=hostGetMonitorInfoA(g[1],g[2]);'
  --icall '512283c=hostUnportedImport("isdigit",g[4]);' --icall '512147c=g[0]=hostGetModuleFileNameA(g[1],g[2],g[8]);'
  --icall '5121754=g[0]=hostVerifyVersionInfoW(g[1],g[2],g[8]);'
  --icall '51223fc=hostUnportedImport("wcsstr",g[4]);'  # wcsstr: display/driver path not yet hosted
  --icall '51214ec=hostUnportedImport("GetSystemDirectoryW",g[4]);'  # GetSystemDirectoryW: display/driver path not yet hosted
  --icall '51215c4=g[0]=hostLoadLibraryExW(g[1],g[2],g[8]);'  # 23eae40: measured system32 driver-library queries
  --icall '51215d4=g[0]=hostLocalAlloc(g[1],g[2]);'  # Fixed local blocks in the driver-library resolver
  --icall '512174c=g[0]=hostVerSetConditionMask(g[1],g[2],g[8]);'
  --icall '5121834=g[0]=hostEnumDisplaySettingsW(g[1],g[2],g[8]);'  # EnumDisplaySettingsW: display/driver path not yet hosted
  --icall '512190c=hostUnportedImport("MonitorFromRect",g[4]);'  # MonitorFromRect: display/driver path not yet hosted
  --icall '51221ec=g[0]=hostGetDpiForMonitor(g[1],g[2],g[8],g[9]);'
  --icall '5122814=hostUnportedImport("_wcsicmp",g[4]);'  # _wcsicmp: display/driver path not yet hosted
  --icall '5122834=hostUnportedImport("isalpha",g[4]);'  # isalpha: display/driver path not yet hosted
  --site '1ef23fb=@1f119c0' --site '1ed32f6=@1f118c0'
  # the adapter query 0x1ecd390: CreateDXGIFactory2, EnumAdapterByGpuPreference, GetDesc3, D3D12CreateDevice,
  # GetNodeCount, CheckFeatureSupport and Release
  --icall '51213dc=g[0]=hostFreeLibrary(g[1]);' --site '1ecd4a9=g[0]=hostCreateDxgiFactory2(g[7],g[1],g[2],g[8]);'
  --site '1ecd5b7=g[0]=hostEnumAdapterByGpuPreference(g[1],g[2],g[8],g[9],g[4]);'
  --site '146d8d=g[0]=hostAdapterCheckInterfaceSupport(g[1],g[2],g[8]);'
  --site '146e24=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '146e4d=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '146e9d=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '146ed7=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '146f11=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '146f4b=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecd5fa=g[0]=hostGetDesc3(g[1],g[2]);' --site '1ecd832=g[0]=hostGetNodeCount(g[1]);'
  --site '1ecd729=g[0]=hostD3d12CreateDevice(rd<uint64_t>(g[5]-0x38),g[1],g[2],g[8],g[9]);'
  --site '1ecd78c=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecd7cc=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecd812=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecd8b3=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecd8ec=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecd965=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecd9a0=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecd9e9=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecda24=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecda5f=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecda9a=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecdb01=g[0]=hostCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  --site '1ecd582=g[0]=hostComRelease(g[1]);' --site '1ecdb29=g[0]=hostComRelease(g[1]);'
  --site '1ecdbdb=g[0]=hostComRelease(g[1]);' --site '1ecdbf5=g[0]=hostComRelease(g[1]);'
)
# WinMain 0x1970 runs up to its main thread's start (0x12c930 at 0x1af6 creates it), that thread (GTA's thread
# wrapper 0x138660, whose address 0x138370 passes to CreateThread, with the routine 0x1940) up to its game loop: the
# first call of the app's frame 0x1f90 (0x1003f3, after the startup 0xff7c0) unwinds to boot() (hostGameLoop); what
# follows the loop and the routine (0x1003f8, 0x13871e: shutdown, the thread's teardown) is not lifted. 0x509bf0 runs
# up to the cut: it returns after the game config load (0x1554d0) and the pool sizes it sets from the config
# (0xfe9a10, 0xd516f0 the ped pool's, 0xebb720) and the config's copies, before 0x781c90 and the render device
# (0x1c12400). Then, as 0x3030 does before the core init list (0x156e00(0x29c7b10, 1)) runs CPhysics init: the ped
# pool 0xd4ef80 and the vehicle pool 0xed0620
entries=(
  --entry '1970=liftedWinMain=rcx:ptr->void' --stop 1afb --taken 1970 --taken 12c930
  --site '1003f3=hostGameLoop(g[4]);' --stop 1003f8 --taken 138370 --stop 13871e
  --entry '509bf0=liftedGameInit=rcx:ptr->void' --stop 509f9b
  --entry 'd4ef80=liftedPedPoolInit=->void' --entry 'ed0620=liftedVehiclePoolInit=->void'
  --entry '147740=liftedMonitorEnum=rcx:u64,rdx:u64,r8:ptr,r9:ptr->eax'
  # 1e7f910 selects the static RAGE device; sampler vf+2b8 1e87a90 builds CPU metadata only.
  --site '781ada=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781af1=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781b08=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781b1f=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781b36=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781b4d=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781b64=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781b7b=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781b92=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781ba9=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781bc0=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781bd7=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781bee=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781c05=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781c33=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781c4a=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781c61=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781c78=g[0]=hostGetProcAddress(g[1],g[2]);'
  --entry '781ab0=liftedGraphicsExports=->void' --site '781c1c=g[0]=hostGetProcAddress(g[1],g[2]);'
  --site '781f05=g[0]=hostGetAdapterDesc(g[1],g[2]);'
  --icall '3e2cee0=g[0]=hostSlIsFeatureSupported(rd<uint64_t>(G(0x3e2cee0)),g[1],g[2]);'
  # 23a6630 NVIDIA driver bootstrap queries, measured by wine_probe --nvapi under the GTA display setup.
  --site '23a6668=g[0]=hostNvQueryInterface(g[0],g[1]);' --site '23a6685=g[0]=hostNvQueryInterface(g[0],g[1]);'
  --site '23a66e8=g[0]=hostNvQueryInterface(g[0],g[1]);' --site '23a6702=g[0]=hostNvQueryInterface(g[2],g[1]);'
  --site '23a66ce=g[0]=hostNvInitialize(g[11]);'
  --site '23a695b=g[0]=hostNvQueryInterface(g[0],g[1]);'
  --site '23a699a=g[0]=hostNvDriverVersion(g[3],g[1],g[2]);'
  --site '23a6fea=g[0]=hostNvQueryInterface(g[0],g[1]);' --site '23a7028=g[0]=hostNvEnumDisplay(g[3],g[1],g[2]);'
  --site '23a6a2b=g[0]=hostNvQueryInterface(g[0],g[1]);' --site '23a6a6a=g[0]=hostNvEnumPhysical(g[3],g[1],g[2]);'
  --site '23a6b03=g[0]=hostNvQueryInterface(g[0],g[1]);' --site '23a6b45=g[0]=hostNvPhysicalFromDisplay(g[3],g[1],g[2],g[8]);'
  --site '23a6cab=g[0]=hostNvQueryInterface(g[0],g[1]);' --site '23a6cea=g[0]=hostNvFullName(g[3],g[1],g[2]);'
  --site '23a6bdb=g[0]=hostNvQueryInterface(g[0],g[1]);' --site '23a6c1a=g[0]=hostNvGpuScalar(g[3],g[1],g[2],0x3a7d0);'
  --site '23a6d7b=g[0]=hostNvQueryInterface(g[0],g[1]);' --site '23a6dba=g[0]=hostNvGpuScalar(g[3],g[1],g[2],0x3ca50);'
  --site '23a6e4b=g[0]=hostNvQueryInterface(g[0],g[1]);' --site '23a6e8a=g[0]=hostNvGpuScalar(g[3],g[1],g[2],0x3f010);'
  --site '23a6f1b=g[0]=hostNvQueryInterface(g[0],g[1]);' --site '23a6f5a=g[0]=hostNvClocks(g[3],g[1],g[2]);'
  --site '1ecc32e=g[0]=hostGdiOpenAdapter(g[0],g[1]);'
  --site '1ecc2e3=g[0]=hostGdiCloseAdapter(rd<uint64_t>(G(0x4f5f6a0)),g[1]);'
  --site '1ecc371=g[0]=hostGdiQueryAdapter(rd<uint64_t>(G(0x4f5f788)),g[1]);'
  --site '1ecc403=g[0]=hostGdiQueryAdapter(rd<uint64_t>(G(0x4f5f788)),g[1]);'
  --site '1ecc465=g[0]=hostGdiQueryAdapter(rd<uint64_t>(G(0x4f5f788)),g[1]);'
  --site '1ecc4d0=g[0]=hostGdiQueryAdapter(rd<uint64_t>(G(0x4f5f788)),g[1]);'
  --site '1ecc573=g[0]=hostGdiStatistics(rd<uint64_t>(G(0x4f5f798)),g[1]);'

  --entry '1e7f910=liftedGraphicsDevice=->rax' --site '118da5f=@1e87a90'
  --entry '1e7fc20=liftedGraphicsInit=rcx:ptr->eax' --root 1e7afd0  # vf+300 returns0/1 and starts this graphics worker.
  --root 1e813f0  # Graphics init's second worker, reached through the native thread wrapper13871b.
  # Keep native CPU window/rectangle setup; actual OS services remain explicit platform boundaries.
  --root 1f42dd0 --root 1c393b0 --root 1c39410 --root 148bc0 --root 1c39690 --root 1c39a90 --root 1e97440  # Native device window virtuals.
  --root 1c39f90 --root 1c39fa0 --root 1c39fb0 --root 1c39fe0 --root 1c3a300 --root 1c3a310 --root 1c3a320  # 2708e00 vtable: native window/input flag bytes481db08..0b.
  --root 1c39340  # WM_SIZE1f43b62 stores the actual outer RECT, then honors native monitor-change handling.
  --icall '51218bc=g[0]=hostGetWindowDpiAwarenessContext(g[1]);'
  --icall '51218c4=g[0]=hostGetWindowDpiHostingBehavior(g[1]);'
  --icall '5121974=g[0]=hostSetThreadDpiHostingBehavior(g[1]);'
  --icall '51218e4=g[0]=hostLoadIconA(g[1],g[2]);'
  --icall '51218dc=g[0]=hostLoadCursorA(g[1],g[2]);'
  --icall '5121f44=g[0]=hostGetStockObject(g[1]);'
  --icall '512192c=g[0]=hostRegisterClassW(g[1]);'
  --icall '51217fc=g[0]=hostCreateWindowExW(g[1],g[2],g[8],g[9],g[4]);'
  --icall '512186c=g[0]=hostGetDpiAwarenessContextForProcess(g[1]);'
  --icall '51217dc=g[0]=hostAreDpiAwarenessContextsEqual(g[1],g[2]);'
  --icall '512198c=g[0]=hostSetWindowPos(g[1],g[2],g[8],g[9],g[4]);'
  --icall '51219c4=g[0]=hostUpdateWindow(g[1]);'
  --icall '5121964=g[0]=hostSetFocus(g[1]);'
  --icall '51217d4=g[0]=hostAdjustWindowRectExForDpi(g[1],g[2],g[8],g[9],g[4]);'
  --icall '51218b4=g[0]=hostGetSystemMetricsForDpi(g[1],g[2]);'
  # Opaque host COM vtable tokens (boot.cpp); no original/native code is called.
  --call '8000000=g[0]=hostResourceQueryInterface(g[1],g[2],g[8]);'
  --call '8000010=g[0]=hostComAddRef(g[1]);'
  --call '8000020=g[0]=hostComRelease(g[1]);'
  --call '8000030=g[0]=hostResourceGetDevice(g[1],g[2],g[8]);'
  --call '8000040=g[0]=hostResourceMap(g[1],g[2],g[8],g[9]);'
  --call '8000050=hostResourceUnmap(g[1],g[2],g[8]);'
  --call '8000060=g[0]=hostResourceGpuAddress(g[1]);'
  --call '8000070=g[0]=hostResourceHeapProperties(g[1],g[2],g[8]);'
  --call '8000080=g[0]=hostCreateCommittedResource(g[1],g[2],g[8],g[9],rd<uint64_t>(g[4]+0x20),rd<uint64_t>(g[4]+0x28),rd<uint64_t>(g[4]+0x30),rd<uint64_t>(g[4]+0x38));'
  --call '8000090=g[0]=hostDeviceQueryInterface(g[1],g[2],g[8]);'
  # Actual queue/list/fence services: native entry RSP is adjusted to CALL-site by --call.
  --call '80000a0=g[0]=hostCreateCommandQueue(g[1],g[2],g[8],g[9]);'
  --call '80000b0=g[0]=hostCreateCommandAllocator(g[1],g[2],g[8],g[9]);'
  --call '80000c0=g[0]=hostCreateCommandList(g[1],g[2],g[8],g[9],g[4]);'
  --call '80000d0=g[0]=hostCreateFence(g[1],g[2],g[8],g[9],g[4]);'
  --call '80000e0=g[0]=hostCommandQueryInterface(g[1],g[2],g[8]);'
  --call '80000f0=g[0]=hostCommandGetDevice(g[1],g[2],g[8]);'
  --call '8000100=hostQueueExecute(g[1],g[2],g[8]);'
  --call '8000110=g[0]=hostQueueSignal(g[1],g[2],g[8]);'
  --call '8000120=g[0]=hostCommandAllocatorReset(g[1]);'
  --call '8000130=g[0]=hostCommandListClose(g[1]);'
  --call '8000140=g[0]=hostCommandListReset(g[1],g[2],g[8]);'
  --call '8000150=hostCommandListCopy(g[1],g[2],g[8],g[9],g[4]);'
  --call '8000160=hostCommandListBarrier(g[1],g[2],g[8]);'
  --call '8000170=g[0]=hostFenceCompleted(g[1]);'
  --call '8000180=g[0]=hostFenceEvent(g[1],g[2],g[8]);'

  --entry '1f435f0=liftedWindowMessage=rcx:u64,rdx:u32,r8:u64,r9:u64->rax'
  --icall '5121f9c=g[0]=hostXInputGetState(g[1],g[2]);'  # Installed XINPUT1_4 ordinal2; actual borrowed device provider.
  --icall '5121fa4=g[0]=hostXInputSetState(g[1],g[2]);'  # Ordinal3 motor request; native adapter preserves focus/read gates.
  --icall '5121f54=hostUnportedImport("ImmGetCandidateListW",g[4]);'
  --icall '5121f6c=hostUnportedImport("ImmGetConversionStatus",g[4]);'
  --icall '5121f74=hostUnportedImport("ImmNotifyIME",g[4]);'
  --icall '5121f84=hostUnportedImport("ImmSetCompositionStringW",g[4]);'
  --icall '5121f8c=hostUnportedImport("ImmSetConversionStatus",g[4]);'
  --icall '5121f7c=hostUnportedImport("ImmReleaseContext",g[4]);'
  --icall '5121f64=hostUnportedImport("ImmGetContext",g[4]);'
  --icall '5121f5c=hostUnportedImport("ImmGetCompositionStringW",g[4]);'
  --icall '51217cc=hostUnportedImport("ActivateKeyboardLayout",g[4]);'
  --icall '512188c=g[0]=hostGetKeyboardLayoutList(g[1],g[2]);'
  --icall '51218ec=hostUnportedImport("LoadKeyboardLayoutW",g[4]);'
  --icall '51219bc=hostUnportedImport("UnloadKeyboardLayout",g[4]);'
  --icall '51219ac=hostUnportedImport("SystemParametersInfoA",g[4]);'
  --icall '283cd10=hostUnportedImport("GetSystemMetrics",g[4]);'
  --icall '51221f4=hostUnportedImport("GetProcessDpiAwareness",g[4]);'
  --icall '5121884=g[0]=hostGetKeyboardLayout(g[1]);'
  --icall '51218f4=g[0]=hostLogicalToPhysicalPoint(g[1],g[2]);'
  --icall '51218a4=hostUnportedImport("GetRawInputData",g[4]);'
  --icall '512187c=hostUnportedImport("GetKeyState",g[4]);'
  --icall '5121854=hostUnportedImport("GetCursorPos",g[4]);'
  --icall '512195c=hostUnportedImport("SetCursorPos",g[4]);'
  --icall '512197c=hostUnportedImport("SetTimer",g[4]);'
  --icall '5121984=hostUnportedImport("SetWindowLongPtrA",g[4]);'
  --icall '5121944=hostUnportedImport("SendMessageW",g[4]);'
  --icall '512194c=hostUnportedImport("SetActiveWindow",g[4]);'
  --icall '5121934=hostUnportedImport("RegisterRawInputDevices",g[4]);'
  --icall '5121804=g[0]=hostDefWindowProcW(g[1],g[2],g[8],g[9]);'
  --icall '512180c=g[0]=hostDestroyWindow(g[1]);'
  --icall '512181c=g[0]=hostEnableNonClientDpiScaling(g[1]);'
  --icall '51218cc=g[0]=hostGetWindowLongPtrA(g[1],g[2]);'
  --icall '51218d4=g[0]=hostGetWindowRect(g[1],g[2]);'
  --root 1f43400
  --icall '51216f4=hostUnportedImport("SetThreadExecutionState",g[4]);'
  --icall '51217ec=hostUnportedImport("ClientToScreen",g[4]);'
  --icall '51217f4=hostUnportedImport("ClipCursor",g[4]);'
  --icall '5121844=g[0]=hostGetClientRect(g[1],g[2]);'
  --icall '512199c=hostUnportedImport("ShowCursor",g[4]);'
  --icall '51219cc=g[0]=hostWaitMessage();'
  --icall '512191c=g[0]=hostPeekMessage(g[1],g[2],g[8],g[9],g[4]);'
  --icall '51219b4=g[0]=hostTranslateMessage(g[1]);'
  --icall '5121814=g[0]=hostDispatchMessage(g[1]);'
  --icall '512184c=hostUnportedImport("GetCursorInfo",g[4]);'
  --icall '512183c=hostUnportedImport("GetCapture",g[4]);'
  --icall '5121954=hostUnportedImport("SetCapture",g[4]);'
  --icall '512193c=hostUnportedImport("ReleaseCapture",g[4]);'
  --icall '5121874=hostUnportedImport("GetForegroundWindow",g[4]);'
  --icall '512189c=hostUnportedImport("GetParent",g[4]);'
  --icall '51212ec=g[0]=hostCreateEventExA(g[1],g[2],g[8],g[9]);'
  --icall '5121914=g[0]=hostMonitorFromWindow(g[1],g[2]);'
  --icall '4e87ad8=g[0]=hostD3d12CreateDevice(rd<uint64_t>(G(0x4e87ad8)),g[1],g[2],g[8],g[9]);'
  --site '1e7ffc0=g[0]=hostDeviceQueryInterface(g[1],g[2],g[8]);'
  --site '1e7ffda=g[0]=hostDeviceQueryInterface(g[1],g[2],g[8]);'
  --site '1e7fff4=g[0]=hostDeviceQueryInterface(g[1],g[2],g[8]);'
  --site '1e8000e=g[0]=hostDeviceQueryInterface(g[1],g[2],g[8]);'
  --site '1e80028=g[0]=hostDeviceQueryInterface(g[1],g[2],g[8]);'
  --site '1e80042=g[0]=hostDeviceQueryInterface(g[1],g[2],g[8]);'
  # Blend-state cache vf+2b0 118dc1a creates only80B CPU metadata, like the sampler vf+2b8.
  --site '118dc1a=@1e87b00'
  # Declaration cache1190374 vf+a0 allocates its CPU object and trailing4B-per-element array.
  --site '1190374=@1e7a380'
  --site '119055c=@1e87930'  # Packed declaration elements -> CPU D3D input-element records, no GPU call.
  --site '11929ce=@1e89450'  # Index-buffer CPU placement; native resource calls remain explicit backend boundaries.
  --site '1ea2a5e=@1e9f460'  # Buffer allocation callback builds the native committed-resource request.
  --site '148424=g[0]=hostCreateDxgiFactory2(rd<uint64_t>(G(0x2e89650)),g[1],g[2],g[8]);'
  --site '148464=g[0]=hostRegisterAdaptersChangedEvent(g[1],g[2],g[8]);'
  --site '148526=g[0]=hostFactoryCheckFeatureSupport(g[1],g[2],g[8],g[9]);'
  # Display init uses the same adapter4/12_0 queries measured by d3d_probe.c's 1ecd390 order.
  --site '147163=g[0]=hostGetDisplayModeList1(g[1],g[2],g[8],g[9],g[4]);'
  --site '14718a=g[0]=hostGetDisplayModeList1(g[1],g[2],g[8],g[9],g[4]);'
  --site '1474bd=g[0]=hostGetDisplayModeList1(g[1],g[2],g[8],g[9],g[4]);'
  --site '147241=g[0]=hostGetOutputDesc(g[1],g[2]);'
  --site '146f9b=g[0]=hostOutputQueryInterface(g[1],g[2],g[8]);'
  --site '147311=g[0]=hostOutputQueryInterface(g[1],g[2],g[8]);'
  --site '146fae=g[0]=hostGetOutputDesc1(g[1],g[2]);'
  --site '146ffb=g[0]=hostComRelease(g[1]);'
  --site '147bca=g[0]=hostGetDesc1(g[1],g[2]);'
  --site '147bda=g[0]=hostEnumOutputs(g[1],g[2],g[8]);'
  --site '147c09=g[0]=hostEnumOutputs(g[1],g[2],g[8]);'
  --site '147b78=g[0]=hostComRelease(g[1]);'
  --site '147bf8=g[0]=hostComRelease(g[1]);'
  --site '147c36=g[0]=hostGetOutputDesc(g[1],g[2]);'
  --site '147b09=g[0]=hostEnumAdapterByGpuPreference(g[1],g[2],g[8],g[9],g[4]);'
  --site '147ba0=g[0]=hostEnumAdapterByGpuPreference(g[1],g[2],g[8],g[9],g[4]);'
  --site '148572=g[0]=hostEnumAdapterByGpuPreference(g[1],g[2],g[8],g[9],g[4]);'
  --site '14860c=g[0]=hostEnumAdapterByGpuPreference(g[1],g[2],g[8],g[9],g[4]);'
  --site '14862a=g[0]=hostGetDesc3(g[1],g[2]);' --site '1486f8=g[0]=hostGetDesc3(g[1],g[2]);'
  --site '14869b=g[0]=hostD3d12CreateDevice(g[3],g[1],g[2],g[8],g[9]);'
  --site '14875b=g[0]=hostComRelease(g[1]);' --site '148785=g[0]=hostComRelease(g[1]);'
  --site '1487de=g[0]=hostComRelease(g[1]);'
  --entry '107f1b0=liftedAddFixedObject=rcx:ptr,rdx:ptr->eax'
)
# vtables of objects the boot calls virtually (the local device 0x24892c0, the relative device 0x2489490, the
# packfile 0x2488e90, the memory: device 0x2489660 the parser reads buffers with, the multi-allocator 0x248e3b0 and
# its allocators 0x248e050, the config 0x25ef878, 0x25eef80 the parser's functions build, the pool allocator
# 0x247cf90 of the constant .data object 0x286a310 that the pool constructor 0x15a490 allocates with, and the
# multi-allocator's allocator 5 0x248ec80, constructor 0x141560, it allocates from, the factory 0x2736960 of the
# object 0x4f5eb40 = [0x294efd8], static init 0x22ca340, that the streaming init 0x1276b90 calls). GTA has no RTTI:
# a vtable ends at a slot that is not a .text address or at the next 8-aligned address the code references
# (gta-re/xref.py's riprel.npz); every slot's function is a root.
vtables=(24892c0 2489490 2488e90 2489660 248e3b0 248e050 25ef878 25eef80 247cf90 248ec80 2736960)
# the game config load runs rage's parser (0xa90000-0xb20000), whose streams (xml 0x261ebf0, rbf 0x261ec80, ...),
# instance visitors (0x261e420) and member handlers it calls virtually: every vtable that code takes with lea
vtables+=($(python3 -c "
import sys; sys.path.insert(0, 'gta-re')
import numpy as np
from gta5 import img, BASE, DATA
im = img()
r = np.load(DATA + '/riprel.npz')
t = np.unique(r['tgt'][(r['pos'] >= 0xa90000) & (r['pos'] < 0xb20000)])
print(' '.join(f'{v:x}' for v in t if im.section_of(int(v)) == '.rdata'
               and im.section_of((im.u64(int(v)) - BASE) % 2**64) == '.text'))"))
# the C and C++ initializers the CRT's startup runs, from the tables of lifted.cpp's kInitTables
inits=$(python3 -c "
import sys; sys.path.insert(0, 'gta-re')
from gta5 import img, BASE
im = img()
print(' '.join(f'{im.u64(a) - BASE:x}' for b, e in ((0x283abb8, 0x283abd8), (0x28386f8, 0x283aba0))
               for a in range(b, e, 8) if im.u64(a)))")
listed=$(python3 engine/tools/boot/init_list.py $inits)
# gameconfig.xml's structures: fwAllConfigs (registered by 0x15d7d0) and the one type its items name, CGameConfig
# (0x12bb4e0, name hash 0xfbc958e3): their registrations, the static initializers that list them (and store their
# members' container factories), the callbacks those take, and the vtables the callbacks build
{ read -r config_taken; read -r config_vtables; } < <(
  python3 engine/tools/boot/registrations.py 15d7d0 12bb4e0 --inits $inits)
vtables+=($config_vtables)
# the objects CPhysics init builds (the level, its broadphase 0x2657eb0, the simulator, the material manager, ...)
# and the globals the static init 0x5198f0 builds (the asset folder object 0x25ef2a0 the material manager reads
# through, ...): the vtables their direct-call closures take
vtables+=($(python3 engine/tools/boot/code_refs.py 10460e0 5198f0))
# functions the startup 0xff7c0 calls through pointers: slot 0 of the exit file object 0x2e88f60 (vtable 0x247b010,
# static init 0x21c0), which formats the exit file's path (the other slots write the file when GTA exits), and the
# hook 0x2b03e80 it calls last; the parser's format handlers 0xac20f0 registers (xml, rbf and pso readers and
# writers) and the callbacks the parser's functions take with lea (0xac37c0, 0xaeeee0 and 0x101720 store them)
indirect=(1ff0 1f00 ac3730 ac37c0 ac3940 ac3a30 ac3a80 ac3af0 ac3b00 ac3ba0 ac3d00 ac3d60 ac3de0 ac8530 ac8710
  ac8730 acb590 acb630 acb7a0 103bc0)
methods=$(python3 -c "
import sys; sys.path.insert(0, 'gta-re')
import numpy as np
from gta5 import img, BASE, DATA
im = img()
t = np.unique(np.load(DATA + '/riprel.npz')['tgt'])
t = t[t % 8 == 0]
fs = set()
for vt in (int(a, 16) for a in sys.argv[1:]):
    end = int(t[t > vt][0])
    a = vt
    while a < end and im.section_of((im.u64(a) - BASE) % 2**64) == '.text':
        fs.add(im.u64(a) - BASE)
        a += 8
print(' '.join(f'{f:x}' for f in sorted(fs)))" "${vtables[@]}")
# 0xaa2f70 fills the allocator function table 0x41518b0; zlib's inflateInit2_ 0x11f060 its stream's default
# zalloc/zfree (0x11cbb0, 0x11cbc0) for the packfile's entries, the streaming's 0x22ca100 and 0x22c9f20 theirs
# (0x22ca330 ...); the config's registrations, static initializers and callbacks take the parser callbacks, the
# container factories and what the constructors install
roots=(--taken aa2f70 --taken ae97f0 --taken af0ab0 --taken 1ed5f20 --taken 11f060 --taken 22ca100 --taken 22c9f20)
# The streamer's request wrapper stores completion callback 0x1275780 at 0x1275850.
roots+=(--taken 12757e0)
# 0x1275940/0x1276000 store this pdata-less completion callback (0x1275976/0x1276028).
roots+=(--root 1276350)
# Fragment manager loader 0xd39210 passes its callback at 0xd39244 to the async parser.
roots+=(--taken d39210)
# Adapter-selection singleton passes its initializer as a function pointer at 15b8eab.
roots+=(--taken 15b8ea0)
# Adapter-selection 15b916d calls device vf+60: pdata-less1eccd90 sets ready+40 and clears+8.
roots+=(--root 1eccd90)
# Native startup3030 first retains/prepares the enum registry, before system registration78e0.
roots+=(--root aa52f0)
# Native3030 then registers the system init phases through this scattered whole closure.
roots+=(--root 78e0)
# Native3030 executes its registered core phase here; remaining services retain actual CALL-entry CPU state.
roots+=(--root 156e00
  --call 'ac30e0=requiredExternal(c,0xac30e0,{entry_rsp});'
  --call 'ac27b0=requiredExternal(c,0xac27b0,{entry_rsp});'
  --call '12f8e0=requiredExternal(c,0x12f8e0,{entry_rsp});'
  --call 'ce16b0=requiredExternal(c,0xce16b0,{entry_rsp});')
# Native3030 ordinary registry/poll/creation steps; actual singleton fields and constructors, no domain init.
roots+=(--root 6ebec0 --root 4d9a80 --root fe60f0 --root ff0080 --root ff0040)
# Stream collectors ac30e0/ac27b0 insert retained work here, using the existing allocator/TLS bodies.
roots+=(--root ac2d70 --root ac30e0 --root ac27b0)
# Native phase156e00 timing poll: actual QPC service + registered callback, no frame-clock shortcut.
roots+=(--root ce16b0)
# Native file line wrapper uses the existing buffered reader103bd0/refill1037e0 and device size service.
roots+=(--root 4f92a0)
# Native phase156e00 debug drain/barrier and its32-entry message enqueue.
# Register-held imports retain their actual API identity; callback pointers stay dynamic.
roots+=(--root 12f8e0 --root 12f620
  --site '12f794=wr<uint64_t>(g[4]-8,G(0x12f796));g[0]=hostWaitForSingleObject(g[1],g[2]);'
  --site '12fa88=wr<uint64_t>(g[4]-8,G(0x12fa8a));g[0]=hostWaitForSingleObject(g[1],g[2]);'
  --site '12fa9f=wr<uint64_t>(g[4]-8,G(0x12faa1));g[0]=hostReleaseSemaphore(g[1],g[2],g[8]);'
  --site '12fab1=wr<uint64_t>(g[4]-8,G(0x12fab3));g[0]=hostWaitForSingleObject(g[1],g[2]);'
  --site '12fac6=wr<uint64_t>(g[4]-8,G(0x12fac8));g[0]=hostWaitForSingleObject(g[1],g[2]);'
  --site '12fad4=wr<uint64_t>(g[4]-8,G(0x12fad6));g[0]=hostReleaseSemaphore(g[1],g[2],g[8]);'
  --site '12fadf=wr<uint64_t>(g[4]-8,G(0x12fae1));g[0]=hostWaitForSingleObject(g[1],g[2]);'
  --site '12fc69=wr<uint64_t>(g[4]-8,G(0x12fc6b));g[0]=hostReleaseSemaphore(g[1],g[2],g[8]);')
for f in $config_taken; do roots+=(--taken "$f"); done
# the routines of the threads the tree creates (the first argument of 0x12c930 and 0x138370, which the thread
# wrapper 0x138660 calls): the streaming init 0x1276b90's (0x1279090 RageHddStreamer, 0x127a6b0 the request queue's),
# 0x1277030's 0x1277210, the async shape test manager's 0x10835f0 (0x10832a0), 0x10eb30's 0x10ec70 and the hang
# watchdog 0x12c4c0 (0x12c8e0, at the end of the startup), the dependency workers 0x142760 (0x142620, one per
# logical processor but 2); and the thread Breakpad's ExceptionHandler::Initialize 0x241d890 creates directly,
# 0x241dd80, which waits for a crash.
roots+=(--root 1279090 --root 127a6b0 --root 1277210 --root 10835f0 --root 10ec70 --root 12c4c0 --root 142760
  --root 241dd80)
# where the protection's guards return to: engine/tools/boot/guards.py boot.inc prints those not yet in the tree
guarded=(599509 4d6be 522ca c33e5 142bf40 148ce60 1493b40 1522740 15d1700 15d78ca 15d7910 15d7918 15d79ec 15d7a60
  15d7a68 15d7af4 15d7b6a 15d7bb0 15d7bb8 15d7c8c 15d7cf0 53e72e4 56c2afd 571d903 59257df 4c8f4 543ab 543c9 54580)
for f in $methods "${indirect[@]}" $inits $listed "${guarded[@]}"; do roots+=(--root "$f"); done
args=(10460e0 liftedPhysicsInit '->void' --follow --gs gTeb --rsp-arg --vtables-global --rdata-global --open-sites
      --return-rewrites --text-pool
      --call-entry liftedCall --import-entry liftedImport --dispatch-fallback 'dispatchExternal(c,target)'
      "${entries[@]}" "${roots[@]}" "${host[@]}")
if [ "${1:-}" = check ]; then
  python3 engine/tools/lift.py "${args[@]}" --check
  exit
fi
# A missing import/instruction must not truncate the last complete generated translation.
mkdir -p data/scratch/engine-ambient/boot
boot_output=$(mktemp data/scratch/engine-ambient/boot/lift.XXXXXX.inc)
trap 'command rm -f "$boot_output"' EXIT
python3 engine/tools/lift.py "${args[@]}" > "$boot_output"
mv "$boot_output" engine/src/boot/boot.inc
wc -l engine/src/boot/boot.inc
# GTA's two code sections from the same dump, for tse::mapGtaCode: records {u32 rva, u32 size, bytes}
python3 -c "
import struct, sys; sys.path.insert(0, 'gta-re')
from gta5 import img
im = img()
with open('data/engine/cache/gta_code.bin', 'wb') as f:
    for rva, size in [(s[1], s[2]) for s in im.sections if s[0] == '.text']:
        f.write(struct.pack('<II', rva, size) + im.bytes(rva, size))"
