#define _GNU_SOURCE
#include <pipewire/stream.h>
#include <spa/buffer/meta.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

// Observe the real gamescope SPA header at the producer boundary; preserve every buffer and return.
static pthread_once_t once = PTHREAD_ONCE_INIT;
static int (*real_queue)(struct pw_stream *, struct pw_buffer *);
static int log_fd = -1;
static void init(void) {
    real_queue = dlsym(RTLD_NEXT, "pw_stream_queue_buffer");
    if (!real_queue) _exit(120);
    const char *path = getenv("TS_CAPTURE_PRODUCER_CLOCK");
    if (path) {
        log_fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (log_fd < 0) _exit(121);
        const char *header = "pid,source_seq,mono_before_ns,raw_ns,mono_after_ns,spa_pts_ns,result\n";
        if (write(log_fd, header, strlen(header)) != (ssize_t)strlen(header)) _exit(122);
    }
}
static uint64_t ns(struct timespec t) { return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec; }
int pw_stream_queue_buffer(struct pw_stream *stream, struct pw_buffer *buffer) {
    int entry_errno = errno;
    pthread_once(&once, init);
    if (strcmp(pw_stream_get_name(stream), "gamescope") != 0) {
        errno = entry_errno;
        return real_queue(stream, buffer);
    }
    struct spa_meta_header *header = buffer && buffer->buffer
        ? spa_buffer_find_meta_data(buffer->buffer, SPA_META_Header, sizeof(*header)) : NULL;
    uint64_t seq = header ? header->seq : UINT64_MAX;
    int64_t pts = header ? header->pts : -1;
    struct timespec before, raw, after;
    clock_gettime(CLOCK_MONOTONIC, &before);
    clock_gettime(CLOCK_MONOTONIC_RAW, &raw);
    clock_gettime(CLOCK_MONOTONIC, &after);
    errno = entry_errno;
    int result = real_queue(stream, buffer);
    int result_errno = errno;
    if (log_fd >= 0) {
        char row[256];
        int len = snprintf(row, sizeof(row), "%ld,%llu,%llu,%llu,%llu,%lld,%d\n", (long)getpid(),
            (unsigned long long)seq, (unsigned long long)ns(before), (unsigned long long)ns(raw),
            (unsigned long long)ns(after), (long long)pts, result);
        if (len < 0 || len >= (int)sizeof(row) || write(log_fd, row, len) != len) _exit(123);
    }
    errno = result_errno;
    return result;
}
