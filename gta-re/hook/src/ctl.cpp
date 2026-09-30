// Line-based control server on 127.0.0.1:<port from TrevorSwingRE.ini>. One command per line, one reply line each.
//   ping                                  -> ok
//   frame                                 -> <frame index>
//   qpc                                   -> <QueryPerformanceCounter now>
//   pad on|off                            -> ok               (own pad index 0 or pass through)
//   live <buttons> <lt> <rt> <lx> <ly> <rx> <ry>  -> ok       (state used when no script runs)
//   script <windows path>                 -> ok <frames> <start frame>
//   wait_script                           -> done <frame>     (blocks until the script ends)
//   wait_frames <n>                       -> ok <frame>       (blocks until n more frames passed)
//   rec_start <session>                   -> ok
//   rec_stop                              -> ok <frames>
//   load <windows path to spec>           -> ok <hooks installed>
//   probe                                 -> real XInputGetState results for pads 0-3
//   polls                                 -> XInputGetState calls per pad index, polling thread, game call sites
//   dump <windows path>                   -> ok base= size= zero_bytes= holes=   (mapped image, see tools.cpp)
//   natives <rva> <hash file> <out file>  -> ok <in image>/<total>   (calls InitNativeTables with a fake program)
//   crc <rva> <size>                      -> ok <fnv1a64>    (checksum of mapped bytes)
//   peek <expr> <size>                    -> ok <addr> <hex>  (expression syntax as in specs, no spaces)
//   base                                  -> ok <image base> <image size>
//   watchw|watchrw <expr> <len> <ms>      -> ok addr= threads= hits=rva <rip>:<count>:t<tid>:<value>,...
//                                            (DR0 write / read-write breakpoint on all threads for <ms>)
//   stats                                 -> pad status and per-hook call counts
//   calls                                 -> ok <hook>=<calls since install> ...
#include <winsock2.h>
#include <ws2tcpip.h>

#include <sstream>

#include "common.h"

static uint16_t parse_u16_buttons(const std::string& s) {
    return (uint16_t)strtoul(s.c_str(), nullptr, 0);
}

static std::string handle(const std::string& line) {
    std::istringstream ls(line);
    std::string cmd;
    ls >> cmd;
    if (cmd == "ping") return "ok";
    if (cmd == "frame") return std::to_string((long long)g_frame);
    if (cmd == "qpc") {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return std::to_string((long long)t.QuadPart);
    }
    if (cmd == "pad") {
        std::string v;
        ls >> v;
        pad_set_enabled(v == "on");
        return "ok";
    }
    if (cmd == "live") {
        std::string b;
        long lt, rt, lx, ly, rx, ry;
        if (!(ls >> b >> lt >> rt >> lx >> ly >> rx >> ry)) return "err usage";
        pad_set_live({parse_u16_buttons(b), (uint8_t)lt, (uint8_t)rt, (int16_t)lx, (int16_t)ly, (int16_t)rx, (int16_t)ry});
        return "ok";
    }
    if (cmd == "script") {
        std::string path;
        std::getline(ls >> std::ws, path);
        int n = pad_load_script(path);
        uint64_t end;
        pad_script_running(&end);
        return "ok " + std::to_string(n) + " " + std::to_string(end - n);
    }
    if (cmd == "wait_script") {
        uint64_t end;
        while (pad_script_running(&end)) Sleep(5);
        return "done " + std::to_string((long long)g_frame);
    }
    if (cmd == "wait_frames") {
        long long n;
        ls >> n;
        long long target = g_frame + n;
        while (g_frame < target) Sleep(2);
        return "ok " + std::to_string((long long)g_frame);
    }
    if (cmd == "rec_start") {
        std::string s;
        ls >> s;
        rec_start(s);
        return "ok";
    }
    if (cmd == "rec_stop") return "ok " + std::to_string(rec_stop());
    if (cmd == "load") {
        std::string path;
        std::getline(ls >> std::ws, path);
        return "ok " + std::to_string(load_spec(path));
    }
    if (cmd == "probe") return pad_probe();
    if (cmd == "polls") return pad_poll_stats();
    if (cmd == "dump") {
        std::string path;
        std::getline(ls >> std::ws, path);
        return dump_image(path);
    }
    if (cmd == "natives") {
        std::string rva, in, out;
        if (!(ls >> rva >> in >> out)) return "err usage: natives <rva> <hash file> <out file>";
        return init_natives(strtoull(rva.c_str(), nullptr, 16), in, out);
    }
    if (cmd == "crc") {
        std::string rva, size;
        if (!(ls >> rva >> size)) return "err usage: crc <rva> <size>";
        return crc_range(strtoull(rva.c_str(), nullptr, 16), strtoull(size.c_str(), nullptr, 0));
    }
    if (cmd == "peek") {
        std::string expr, size;
        if (!(ls >> expr >> size)) return "err usage: peek <expr without spaces> <size>";
        return peek(expr, (uint32_t)strtoul(size.c_str(), nullptr, 0));
    }
    if (cmd == "watchw" || cmd == "watchrw") {
        std::string expr, len, ms;
        if (!(ls >> expr >> len >> ms)) return "err usage: watchw|watchrw <expr> <len 1|2|4|8> <ms>";
        return watch_writes(expr, (uint32_t)atoi(len.c_str()), (uint32_t)atoi(ms.c_str()), cmd == "watchrw");
    }
    if (cmd == "base") {
        char buf[64];
        snprintf(buf, sizeof buf, "ok %llx %llx", (unsigned long long)g_image_base, (unsigned long long)g_image_size);
        return buf;
    }
    if (cmd == "stats") {
        std::string r = pad_status();
        for (Hook* h : hooks_snapshot()) r += " | " + h->name + "=" + std::to_string((long long)h->calls);
        return r;
    }
    return "err unknown command";
}

static DWORD WINAPI server(LPVOID p) {
    int port = (int)(intptr_t)p;
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    SOCKET ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    BOOL yes = TRUE;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof yes);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((u_short)port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(ls, (sockaddr*)&a, sizeof a) != 0 || listen(ls, 4) != 0) fatal("control server cannot bind port %d", port);
    log("control server listening on 127.0.0.1:%d", port);
    for (;;) {
        SOCKET c = accept(ls, nullptr, nullptr);
        if (c == INVALID_SOCKET) continue;
        std::string buf;
        char chunk[4096];
        int n;
        while ((n = recv(c, chunk, sizeof chunk, 0)) > 0) {
            buf.append(chunk, n);
            size_t k;
            while ((k = buf.find('\n')) != std::string::npos) {
                std::string line = buf.substr(0, k);
                buf.erase(0, k + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                log("ctl: %s", line.c_str());
                std::string reply = handle(line) + "\n";
                send(c, reply.data(), (int)reply.size(), 0);
            }
        }
        closesocket(c);
    }
}

void ctl_start(int port) {
    CreateThread(nullptr, 0, server, (LPVOID)(intptr_t)port, 0, nullptr);
}
