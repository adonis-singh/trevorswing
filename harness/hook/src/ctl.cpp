// Line-based control server on 127.0.0.1:<TS_CTL_PORT>. One command per line, one reply line each.
//   ping                                  -> ok
//   frame                                 -> <frame index>
//   qpc                                   -> <QueryPerformanceCounter now>
//   pad on|off                            -> ok               (own pad index 0 or pass through)
//   live <buttons> <lt> <rt> <lx> <ly> <rx> <ry>  -> ok       (state used when no script runs)
//   script <windows path>                 -> ok <lines> <start frame>
//   script_state                          -> running|done <frame>
//   wait_script                           -> done <frame>     (blocks until the script ends)
//   wait_frames <n>                       -> ok <frame>       (blocks until n more frames passed)
//   rec_start <session>                   -> ok
//   rec_stop                              -> ok <frames>
//   load <windows path to spec>           -> ok <hooks installed>
//   scan_dt <frames> [stall_ms]           -> ok               (writes data\hook\scan_dt.bin, see scan.cpp)
//   stall <period> <ms,ms,...> | stall 0  -> ok               (sleep in the game thread every period frames)
//   probe                                 -> real XInputGetState results for pads 0-3
//   stats                                 -> pad status and per-hook call counts
//   calls                                 -> ok <hook>=<calls since install> ...
//   watch                                 -> ok none | ok addr=... sites=... changes=<n>  (see watch.cpp)
//   ak_post <event hex> <game object hex> -> ok <playing id>  (AK::SoundEngine::PostEvent export 0x4d5d620 on
//                                            an existing game object; rumble bakes post haptic events alone)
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
        uint64_t start;
        pad_script_running(&start);
        return "ok " + std::to_string(n) + " " + std::to_string(start);
    }
    if (cmd == "script_state") {
        uint64_t start;
        return (pad_script_running(&start) ? "running " : "done ") + std::to_string((long long)g_frame);
    }
    if (cmd == "wait_script") {
        uint64_t start;
        while (pad_script_running(&start)) Sleep(5);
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
    if (cmd == "scan_dt") {
        int n, stall = 0;
        ls >> n >> stall;
        scan_dt(n, stall);
        return "ok";
    }
    if (cmd == "stall") {
        uint64_t period = 0;
        std::string list;
        ls >> period >> list;
        std::vector<int> ms;
        std::stringstream ss(list);
        for (std::string t; std::getline(ss, t, ',');) ms.push_back(atoi(t.c_str()));
        if (period && ms.empty()) return "err usage: stall <period> <ms,ms,...> | stall 0";
        stall_set(period, ms);
        return "ok";
    }
    if (cmd == "watch") return watch_report();
    if (cmd == "ak_post") {
        std::string e, o;
        if (!(ls >> e >> o)) return "err usage: ak_post <event hex> <game object hex>";
        // PostEvent(AkUniqueID, AkGameObjectID, flags, callback, cookie, externals count, externals, playing id)
        using PostEvent = uint32_t (*)(uint32_t, uint64_t, uint32_t, void*, void*, uint32_t, void*, uint32_t);
        uint32_t id = ((PostEvent)(g_image_base + 0x4d5d620))((uint32_t)strtoul(e.c_str(), nullptr, 16),
                                                              strtoull(o.c_str(), nullptr, 16), 0, nullptr, nullptr, 0,
                                                              nullptr, 0);
        return "ok " + std::to_string(id);
    }
    if (cmd == "calls") {
        std::string r = "ok";
        for (Hook* h : hooks_snapshot()) r += " " + h->name + "=" + std::to_string((long long)h->calls);
        return r;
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
