// Control channel (files, see server() below). One command per line, one reply line each.
//   ping                                  -> ok
//   frame                                 -> <frame index>
//   qpc                                   -> <QueryPerformanceCounter now>
//   pad on|off                            -> ok               (own pad index 0 or pass through)
//   live <buttons> <lt> <rt> <lx> <ly> <rx> <ry>  -> ok       (state used when no script runs)
//   script <windows path>                 -> ok <frames> <start poll frame>
//   script_at_game_frame <path> <N>        -> ok <frames> <N> (future native game frame, rejects stale starts)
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
//   poke <expr> <hex>                     -> ok <addr> <previous hex>  (writes the bytes)
//   base                                  -> ok <image base> <image size>
//   watchw|watchrw <expr> <len> <ms>      -> ok addr= threads= hits=rva <rip>:<count>:t<tid>:<value>,...
//                                            (DR0 write / read-write breakpoint on all threads for <ms>)
//   hold <hook>                           -> ok <seq>        (blocks until the hook's next recorded call, or next call
//                                            when not recording, waits in its entry after its pre dumps; that
//                                            thread stays there until release;
//                                            a hold while another is held releases that call and waits for this one)
//   release                               -> ok              (the held call continues)
//   stats                                 -> pad status and per-hook call counts
//   calls                                 -> ok <hook>=<calls since install> ...
#include <sstream>
#include <cerrno>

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
    if ((cmd == "script" || cmd == "script_at_game_frame" || cmd == "wait_script" || cmd == "wait_frames") && !g_frame_from_xinput)
        return "err no frame source: load a spec with 'frame_source xinput' first";
    if (cmd == "script_at_game_frame") {
        std::string args;
        std::getline(ls >> std::ws, args);
        const auto end = args.find_last_not_of(" \t");
        if (end == std::string::npos) return "err usage: script_at_game_frame <path> <N>";
        args.resize(end + 1);
        const auto split = args.find_last_of(" \t");
        if (split == std::string::npos || split == 0) return "err usage: script_at_game_frame <path> <N>";
        const std::string number = args.substr(split + 1);
        if (number.empty() || number[0] < '0' || number[0] > '9') return "err invalid game frame";
        char* rest;
        errno = 0;
        const auto start = strtoull(number.c_str(), &rest, 10);
        if (errno || *rest || start > UINT32_MAX) return "err invalid game frame";
        std::string path = args.substr(0, split);
        const auto path_end = path.find_last_not_of(" \t");
        if (path_end == std::string::npos) return "err usage: script_at_game_frame <path> <N>";
        path.resize(path_end + 1);
        return pad_load_script_at_game_frame(path, static_cast<uint32_t>(start));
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
        if (auto error = pad_script_error(); !error.empty()) return "err " + error;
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
    if (cmd == "dump_memory") {
        std::string path;
        std::getline(ls >> std::ws, path);
        return dump_memory(path);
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
    if (cmd == "poke") {
        std::string expr, hex;
        if (!(ls >> expr >> hex)) return "err usage: poke <expr without spaces> <hex bytes>";
        return poke(expr, hex);
    }
    if (cmd == "peek_pages") {
        std::string in, out, depth, max;
        if (!(ls >> in >> out >> depth >> max)) return "err usage: peek_pages <in> <out> <depth> <max pages>";
        return peek_pages(in, out, atoi(depth.c_str()), (uint32_t)strtoul(max.c_str(), nullptr, 0));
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
    if (cmd == "hold") {
        std::string names, memory, word, cond;
        if (!(ls >> names)) return "err usage: hold <hook>[,<hook>...] [memory path] [if <expr>]";
        ls >> memory;
        if (memory == "if") memory.clear(), word = "if";
        else ls >> word;
        if (word == "if") std::getline(ls, cond);
        else if (!word.empty()) return "err usage: hold <hook>[,<hook>...] [memory path] [if <expr>]";
        return hook_hold(names, memory, cond);
    }
    if (cmd == "hold_return") return hook_hold_return();
    if (cmd == "freeze") return hook_freeze();
    if (cmd == "thaw") return hook_thaw();
    if (cmd == "release") {
        hook_release();
        return "ok";
    }
    if (cmd == "stats") {
        std::string r = pad_status();
        for (Hook* h : hooks_snapshot()) r += " | " + h->name + "=" + std::to_string((long long)h->calls);
        return r;
    }
    return "err unknown command";
}

// File channel (GTA closes the process's Winsock sockets after startup, so a TCP server does not survive):
// requests are appended to data\gta-re\ctl\in.txt as "<id> <command>\n", replies appended to out.txt as
// "<id> <reply>\n". Both files are truncated when the DLL loads.
static std::string g_ctl;

static DWORD WINAPI server(LPVOID) {
    std::string in = g_ctl + "\\in.txt", out = g_ctl + "\\out.txt";
    long pos = 0;
    std::string buf;
    for (;;) {
        FILE* f = fopen(in.c_str(), "rb");
        if (!f) fatal("cannot open %s", in.c_str());
        fseek(f, pos, SEEK_SET);
        char chunk[4096];
        size_t n;
        while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) {
            buf.append(chunk, n);
            pos += (long)n;
        }
        fclose(f);
        size_t k;
        while ((k = buf.find('\n')) != std::string::npos) {
            std::string line = buf.substr(0, k);
            buf.erase(0, k + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            auto sp = line.find(' ');
            if (sp == std::string::npos) fatal("ctl line without id: %s", line.c_str());
            log("ctl: %s", line.c_str());
            std::string reply = line.substr(0, sp) + " " + handle(line.substr(sp + 1)) + "\n";
            FILE* o = fopen(out.c_str(), "ab");
            if (!o) fatal("cannot open %s", out.c_str());
            fwrite(reply.data(), 1, reply.size(), o);
            fclose(o);
        }
        Sleep(5);
    }
}

void ctl_start() {
    g_ctl = g_dir + "\\ctl";
    CreateDirectoryA(g_ctl.c_str(), nullptr);
    for (const char* name : {"\\in.txt", "\\out.txt"}) {
        FILE* f = fopen((g_ctl + name).c_str(), "wb");
        if (!f) fatal("cannot create %s%s", g_ctl.c_str(), name);
        fclose(f);
    }
    log("control channel %s (in.txt/out.txt)", g_ctl.c_str());
    CreateThread(nullptr, 0, server, nullptr, 0, nullptr);
}
