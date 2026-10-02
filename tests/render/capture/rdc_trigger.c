// Frame captures of MSM2 with RenderDoc. Preloaded into the game (LD_PRELOAD, with ENABLE_VULKAN_RENDERDOC_CAPTURE=1
// and TS_RDC_DIR set): in the process running Spider-Man2.exe, once RenderDoc's layer is loaded, captures go to
// $TS_RDC_DIR/msm2_*.rdc and each time $TS_RDC_DIR/trigger appears it is removed and the next frame is captured.
// Build: cc -shared -fPIC -O2 -I ~/Games/tools/renderdoc/renderdoc/api/app rdc_trigger.c -o rdc_trigger.so
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "renderdoc_app.h"

static char dir[3072];

static void Log(const char* what) {
  char path[4096];
  snprintf(path, sizeof path, "%s/trigger.log", dir);
  FILE* f = fopen(path, "a");
  if (!f) return;
  fprintf(f, "%d %s\n", getpid(), what);
  fclose(f);
}

static void* Poll(void* unused) {
  (void)unused;
  char trigger[4096], capture[4096];
  snprintf(trigger, sizeof trigger, "%s/trigger", dir);
  snprintf(capture, sizeof capture, "%s/msm2", dir);
  RENDERDOC_API_1_6_0* api = NULL;
  for (;;) {
    usleep(100000);
    if (!api) {
      void* m = dlopen("librenderdoc.so", RTLD_NOW | RTLD_NOLOAD);
      if (!m) continue;
      pRENDERDOC_GetAPI get = (pRENDERDOC_GetAPI)dlsym(m, "RENDERDOC_GetAPI");
      if (!get || !get(eRENDERDOC_API_Version_1_6_0, (void**)&api)) {
        api = NULL;
        continue;
      }
      api->SetCaptureFilePathTemplate(capture);
      Log("renderdoc loaded");
    }
    if (access(trigger, F_OK) != 0) continue;
    unlink(trigger);
    api->TriggerCapture();
    Log("capture triggered");
  }
  return NULL;
}

__attribute__((constructor)) static void Init(void) {
  const char* d = getenv("TS_RDC_DIR");
  if (!d) return;
  // gamescope and umu-run also have the exe path among their arguments; the game is a Wine binary
  char exe[4096] = {0};
  if (readlink("/proc/self/exe", exe, sizeof exe - 1) < 0) return;
  const char* base = strrchr(exe, '/');
  if (!base || strncmp(base + 1, "wine", 4) != 0) return;
  char cmd[8192] = {0};
  const int fd = open("/proc/self/cmdline", O_RDONLY);
  if (fd < 0) return;
  const ssize_t n = read(fd, cmd, sizeof cmd - 1);
  close(fd);
  for (ssize_t i = 0; i < n; ++i)
    if (cmd[i] == 0) cmd[i] = ' ';
  if (!strstr(cmd, "Spider-Man2.exe")) return;
  snprintf(dir, sizeof dir, "%s", d);
  pthread_t t;
  pthread_create(&t, NULL, Poll, NULL);
  pthread_detach(t);
  Log(cmd);
}
