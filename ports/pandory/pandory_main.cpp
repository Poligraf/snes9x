// Pandory DX front end for Snes9x: the libretro core linked in, driven through SDL 2.0.7.
// Copyright of the emulator: see LICENSE (the Snes9x licence, non-commercial).
#include <SDL.h>
#include <zlib.h>

#include <algorithm>
#include <cstdarg>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "libretro.h"
#include "font.h"
#include "start_filter.h"

#ifdef PANDORY_DRAW_THREAD
// drawthread.cpp: the emulator's picture is drawn on a second core
bool S9xDrawStart(bool threaded);
void S9xDrawStop(void);
void S9xDrawTakeStats(double *draw_ms, double *wait_ms);
#else
static bool S9xDrawStart(bool) { return false; }
static void S9xDrawStop(void) {}
static void S9xDrawTakeStats(double *draw_ms, double *wait_ms) { *draw_ms = *wait_ms = 0; }
#endif

namespace {

const int kMaxW = 640, kMaxH = 512;
const int kAudioFrames = 1024;

double NowMs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

int EnvInt(const char *name, int def) {
    const char *v = getenv(name);
    return v && *v ? atoi(v) : def;
}

volatile sig_atomic_t g_quit = 0;
void OnStopSignal(int) { g_quit = 1; }

// ---------------------------------------------------------------- crash note
void Put(const char *s) { if (write(2, s, strlen(s)) < 0) {} }
void PutHex(uintptr_t v) {
    char b[11] = "0x00000000";
    for (int i = 9; i >= 2; i--, v >>= 4) b[i] = "0123456789abcdef"[v & 15];
    Put(b);
}
void PutFile(const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return;
    char buf[512];
    ssize_t n;
    while ((n = read(fd, buf, sizeof buf)) > 0)
        if (write(2, buf, n) < 0) break;
    close(fd);
}
void OnCrash(int sig, siginfo_t *info, void *ctx) {
    Put("\n=== crash: signal "); PutHex(sig); Put(" at address "); PutHex((uintptr_t)info->si_addr);
#ifdef __arm__
    const mcontext_t &m = ((ucontext_t *)ctx)->uc_mcontext;
    Put("\npc "); PutHex(m.arm_pc); Put(" lr "); PutHex(m.arm_lr); Put(" sp "); PutHex(m.arm_sp);
#else
    (void)ctx;
#endif
    Put("\n--- maps\n"); PutFile("/proc/self/maps");
    Put("--- status\n"); PutFile("/proc/self/status");
    Put("--- meminfo\n"); PutFile("/proc/meminfo");
}
void InstallCrashNote() {
    static char stack[65536];
    stack_t ss = {};
    ss.ss_sp = stack;
    ss.ss_size = sizeof stack;
    sigaltstack(&ss, nullptr);
    struct sigaction sa = {};
    sa.sa_sigaction = OnCrash;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
    for (int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) sigaction(s, &sa, nullptr);
}

// ---------------------------------------------------------------- settings
struct FrontSettings {
    int volume = 1;      // 0..10 (the mixer may be at its maximum: start at a tenth)
    int frameskip = 1;
    int fullscreen43 = 1; // 1: 640x480, 0: 2x pixels (512x448) centred
    int smooth = 1;
    int slot = 0;
    int show_speed = 0;
    int hold_select = 1; // holding Start is Select (for cabinets without one)
} g_set;

double g_frame_ms = 1000.0 / 60.0988;

std::map<std::string, std::string> ReadPairs(const char *path) {
    std::map<std::string, std::string> m;
    FILE *f = fopen(path, "r");
    if (!f) return m;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        std::string s(line);
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
        size_t eq = s.find('=');
        if (s.empty() || s[0] == '#' || eq == std::string::npos) continue;
        m[s.substr(0, eq)] = s.substr(eq + 1);
    }
    fclose(f);
    return m;
}

bool WriteFileAtomic(const std::string &path, const void *data, size_t size) {
    std::string tmp = path + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size;
    ok = fflush(f) == 0 && ok;
    ok = fsync(fileno(f)) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(tmp.c_str(), path.c_str()) != 0) {
        remove(tmp.c_str());
        return false;
    }
    return true;
}

void LoadSettings() {
    auto m = ReadPairs("snes9x.ini");
    auto get = [&](const char *k, int &v, int lo, int hi) {
        if (m.count(k)) v = std::max(lo, std::min(hi, atoi(m[k].c_str())));
    };
    get("volume", g_set.volume, 0, 10);
    get("frameskip", g_set.frameskip, 0, 1);
    get("fullscreen43", g_set.fullscreen43, 0, 1);
    get("smooth", g_set.smooth, 0, 1);
    get("slot", g_set.slot, 0, 3);
    get("show_speed", g_set.show_speed, 0, 1);
    get("hold_select", g_set.hold_select, 0, 1);
}
void SaveSettings() {
    char b[256];
    int n = snprintf(b, sizeof b, "volume=%d\nframeskip=%d\nfullscreen43=%d\nsmooth=%d\nslot=%d\nshow_speed=%d\nhold_select=%d\n",
                     g_set.volume, g_set.frameskip, g_set.fullscreen43, g_set.smooth, g_set.slot, g_set.show_speed, g_set.hold_select);
    WriteFileAtomic("snes9x.ini", b, n);
}

// ---------------------------------------------------------------- keys
// SNES pad buttons, by libretro id
const char *const kButtonName[12] = {"B", "Y", "Select", "Start", "Up", "Down", "Left", "Right", "A", "X", "L", "R"};
SDL_Scancode g_key[2][12];

// Cabinet buttons 1 to 6 are the keys A to F (player 2: K to P). Buttons 1 to 4 are SNES Y, B, A, X.
void DefaultKeys() {
    const SDL_Scancode p1[12] = {SDL_SCANCODE_B, SDL_SCANCODE_A, SDL_SCANCODE_I, SDL_SCANCODE_1, SDL_SCANCODE_UP,
                                 SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_C,
                                 SDL_SCANCODE_D, SDL_SCANCODE_E, SDL_SCANCODE_F};
    const SDL_Scancode p2[12] = {SDL_SCANCODE_L, SDL_SCANCODE_K, SDL_SCANCODE_9, SDL_SCANCODE_2, SDL_SCANCODE_PAGEUP,
                                 SDL_SCANCODE_PAGEDOWN, SDL_SCANCODE_HOME, SDL_SCANCODE_END, SDL_SCANCODE_M,
                                 SDL_SCANCODE_N, SDL_SCANCODE_O, SDL_SCANCODE_P};
    memcpy(g_key[0], p1, sizeof p1);
    memcpy(g_key[1], p2, sizeof p2);
}

// A controls.ini still holding the first test build's layout was never edited: it gets the new one.
bool IsFirstLayout() {
    const SDL_Scancode face[2][4] = {{SDL_SCANCODE_B, SDL_SCANCODE_D, SDL_SCANCODE_A, SDL_SCANCODE_C},   // B Y A X
                                     {SDL_SCANCODE_L, SDL_SCANCODE_N, SDL_SCANCODE_K, SDL_SCANCODE_M}};
    const int id[4] = {RETRO_DEVICE_ID_JOYPAD_B, RETRO_DEVICE_ID_JOYPAD_Y, RETRO_DEVICE_ID_JOYPAD_A, RETRO_DEVICE_ID_JOYPAD_X};
    SDL_Scancode now[2][12];
    memcpy(now, g_key, sizeof now);
    DefaultKeys();
    for (int p = 0; p < 2; p++)
        for (int i = 0; i < 4; i++) g_key[p][id[i]] = face[p][i];
    const bool same = memcmp(now, g_key, sizeof now) == 0;
    memcpy(g_key, now, sizeof now);
    return same;
}

void WriteKeys() {
    std::string s = "# SNES button=cabinet key (SDL key name). Delete this file to get the defaults back.\n";
    for (int p = 0; p < 2; p++)
        for (int i = 0; i < 12; i++)
            s += "p" + std::to_string(p + 1) + "." + kButtonName[i] + "=" + SDL_GetScancodeName(g_key[p][i]) + "\n";
    WriteFileAtomic("controls.ini", s.data(), s.size());
}

// RetroArch on this cabinet uses 5 and 6 for Select, so those work too unless controls.ini uses them.
bool SelectAlias(int p, const bool *down) {
    const SDL_Scancode alias = p ? SDL_SCANCODE_6 : SDL_SCANCODE_5;
    for (int q = 0; q < 2; q++)
        for (int i = 0; i < 12; i++)
            if (g_key[q][i] == alias) return false;
    return down[alias];
}

void LoadKeys() {
    DefaultKeys();
    auto m = ReadPairs("controls.ini");
    if (m.empty()) {
        if (access("controls.ini", F_OK) != 0) WriteKeys();
        return;
    }
    for (int p = 0; p < 2; p++)
        for (int i = 0; i < 12; i++) {
            std::string k = "p" + std::to_string(p + 1) + "." + kButtonName[i];
            if (!m.count(k)) continue;
            SDL_Scancode sc = SDL_GetScancodeFromName(m[k].c_str());
            if (sc != SDL_SCANCODE_UNKNOWN) g_key[p][i] = sc;
            else fprintf(stderr, "controls.ini: unknown key '%s' for %s\n", m[k].c_str(), k.c_str());
        }
    if (IsFirstLayout()) {
        fprintf(stderr, "controls.ini: first layout, replaced by the new one\n");
        DefaultKeys();
        WriteKeys();
    }
}

// ---------------------------------------------------------------- picture
struct Frame {
    uint16_t px[kMaxW * kMaxH];
    int w = 256, h = 224;
    bool full = false; // menu pictures fill the screen
};

struct Video {
    SDL_Window *window = nullptr;
    SDL_Renderer *renderer = nullptr;
    SDL_Texture *texture = nullptr;
    int texture_smooth = -1;
    SDL_GLContext context = nullptr;
    SDL_Thread *thread = nullptr;
    SDL_mutex *lock = nullptr;
    SDL_cond *cond = nullptr;
    Frame *buf[2] = {nullptr, nullptr};
    int fill = 0;          // the buffer the emulation writes
    bool pending = false;  // buf[1 - fill] waits for the picture thread
    bool stop = false;
    int thread_state = 0;  // 0 starting, 1 running, -1 could not take the context
    double upload_ms = 0, present_ms = 0;
} g_vid;

void Draw(const Frame &f) {
    const double t0 = NowMs();
    const int smooth = f.full ? 0 : g_set.smooth;
    if (!g_vid.texture || g_vid.texture_smooth != smooth) {
        if (g_vid.texture) SDL_DestroyTexture(g_vid.texture);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, smooth ? "1" : "0"); // 2.0.7: the filter is set at creation
        g_vid.texture = SDL_CreateTexture(g_vid.renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, kMaxW, kMaxH);
        g_vid.texture_smooth = smooth;
        if (!g_vid.texture) {
            fprintf(stderr, "texture: %s\n", SDL_GetError());
            return;
        }
    }
    SDL_Rect src = {0, 0, f.w, f.h};
    SDL_UpdateTexture(g_vid.texture, &src, f.px, kMaxW * 2);
    int ow = 640, oh = 480;
    SDL_GetRendererOutputSize(g_vid.renderer, &ow, &oh);
    SDL_Rect dst = {0, 0, ow, oh};
    if (!f.full && !g_set.fullscreen43) dst = {(ow - 512) / 2, (oh - 448) / 2, 512, 448};
    SDL_SetRenderDrawColor(g_vid.renderer, 0, 0, 0, 255);
    SDL_RenderClear(g_vid.renderer);
    SDL_RenderCopy(g_vid.renderer, g_vid.texture, &src, &dst);
    const double t1 = NowMs();
    SDL_RenderPresent(g_vid.renderer);
    g_vid.upload_ms += t1 - t0;
    g_vid.present_ms += NowMs() - t1;
}

int PictureThread(void *) {
    const bool ok = SDL_GL_MakeCurrent(g_vid.window, g_vid.context) == 0;
    SDL_LockMutex(g_vid.lock);
    g_vid.thread_state = ok ? 1 : -1;
    SDL_CondBroadcast(g_vid.cond);
    while (ok) {
        while (!g_vid.pending && !g_vid.stop) SDL_CondWait(g_vid.cond, g_vid.lock);
        if (!g_vid.pending) break;
        const Frame *f = g_vid.buf[1 - g_vid.fill];
        SDL_UnlockMutex(g_vid.lock);
        Draw(*f);
        SDL_LockMutex(g_vid.lock);
        g_vid.pending = false;
        SDL_CondBroadcast(g_vid.cond);
    }
    SDL_UnlockMutex(g_vid.lock);
    if (ok) SDL_GL_MakeCurrent(g_vid.window, nullptr);
    return 0;
}

bool InitVideo() {
    g_vid.window = SDL_CreateWindow("Snes9x", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 640, 480,
                                    SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (!g_vid.window) return false;
    g_vid.renderer = SDL_CreateRenderer(g_vid.window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g_vid.renderer) g_vid.renderer = SDL_CreateRenderer(g_vid.window, -1, 0);
    if (!g_vid.renderer) return false;
    SDL_RendererInfo ri;
    if (SDL_GetRendererInfo(g_vid.renderer, &ri) == 0)
        fprintf(stderr, "Renderer: %s%s\n", ri.name, (ri.flags & SDL_RENDERER_ACCELERATED) ? " (accelerated)" : "");
    SDL_ShowCursor(SDL_DISABLE);
    for (auto &b : g_vid.buf) b = new Frame();
    SDL_PumpEvents();
    // One hand-over of the GL context to a picture thread, before anything is drawn (tested pattern on this device)
    g_vid.context = SDL_GL_GetCurrentContext();
    if (EnvInt("S9X_RENDER_THREAD", 1) && g_vid.context && SDL_GL_MakeCurrent(g_vid.window, nullptr) == 0) {
        g_vid.lock = SDL_CreateMutex();
        g_vid.cond = SDL_CreateCond();
        g_vid.thread = SDL_CreateThread(PictureThread, "picture", nullptr);
        if (g_vid.thread) {
            SDL_LockMutex(g_vid.lock);
            while (g_vid.thread_state == 0) SDL_CondWait(g_vid.cond, g_vid.lock);
            SDL_UnlockMutex(g_vid.lock);
        }
        if (!g_vid.thread || g_vid.thread_state < 0) {
            if (g_vid.thread) SDL_WaitThread(g_vid.thread, nullptr);
            g_vid.thread = nullptr;
            SDL_GL_MakeCurrent(g_vid.window, g_vid.context);
        }
    }
    fprintf(stderr, "picture thread: %s\n", g_vid.thread ? "on" : "off");
    return true;
}

Frame &BackBuffer() { return *g_vid.buf[g_vid.fill]; }

#ifdef PANDORY_TEST
// S9X_TEST_SHOT="n:file.ppm,...": the n-th picture handed over (game or menu)
void TestShot(const Frame &f) {
    static unsigned pictures = 0;
    pictures++;
    for (const char *p = getenv("S9X_TEST_SHOT"); p && *p;) {
        unsigned at = 0;
        char path[200];
        if (sscanf(p, "%u:%199[^,]", &at, path) == 2 && at == pictures) {
            if (FILE *o = fopen(path, "wb")) {
                fprintf(o, "P6\n%d %d\n255\n", f.w, f.h);
                for (int y = 0; y < f.h; y++)
                    for (int x = 0; x < f.w; x++) {
                        const uint16_t c = f.px[y * kMaxW + x];
                        const uint8_t rgb[3] = {uint8_t((c >> 11) << 3), uint8_t(((c >> 5) & 63) << 2), uint8_t((c & 31) << 3)};
                        fwrite(rgb, 1, 3, o);
                    }
                fclose(o);
            }
        }
        p = strchr(p, ',');
        if (p) p++;
    }
}
#endif

void Submit() {
#ifdef PANDORY_TEST
    TestShot(BackBuffer());
#endif
    if (!g_vid.thread) {
        Draw(BackBuffer());
        return;
    }
    SDL_LockMutex(g_vid.lock);
    while (g_vid.pending) SDL_CondWait(g_vid.cond, g_vid.lock);
    g_vid.fill = 1 - g_vid.fill;
    g_vid.pending = true;
    SDL_CondBroadcast(g_vid.cond);
    SDL_UnlockMutex(g_vid.lock);
}

void ShutdownVideo() {
    if (g_vid.thread) {
        SDL_LockMutex(g_vid.lock);
        g_vid.stop = true;
        SDL_CondBroadcast(g_vid.cond);
        SDL_UnlockMutex(g_vid.lock);
        SDL_WaitThread(g_vid.thread, nullptr);
        SDL_GL_MakeCurrent(g_vid.window, g_vid.context);
    }
    if (g_vid.texture) SDL_DestroyTexture(g_vid.texture);
    if (g_vid.renderer) SDL_DestroyRenderer(g_vid.renderer);
    if (g_vid.window) SDL_DestroyWindow(g_vid.window);
}

// ---------------------------------------------------------------- text
void DrawText(Frame &f, int x, int y, const std::string &s, uint16_t colour) {
    for (unsigned char c : s) {
        if (c < 32 || c > 126) c = '?';
        const int col = ((c - 32) % 16) * 8, row = ((c - 32) / 16) * 9;
        for (int gy = 0; gy < 9; gy++)
            for (int gx = 0; gx < 8; gx++) {
                const char p = font[row + gy][col + gx];
                const int px = x + gx, py = y + gy;
                if (px < 0 || py < 0 || px >= f.w || py >= f.h || p == ' ') continue;
                f.px[py * kMaxW + px] = p == '#' ? colour : 0;
            }
        x += 8;
    }
}

// ---------------------------------------------------------------- sound
struct Audio {
    SDL_AudioDeviceID dev = 0;
    SDL_AudioSpec have = {};
    std::vector<int16_t> ring; // stereo frames
    size_t size = 16384, head = 0, count = 0;
    double pos = 0, core_rate = 32040;
    int16_t last[2] = {0, 0};
    uint32_t underruns = 0, dropped = 0;
    int loudest = 0;
    double speed = 1; // fast forward: how many times faster the sound arrives
} g_au;

void AudioCallback(void *, Uint8 *stream, int len) {
    int16_t *out = (int16_t *)stream;
    for (int i = 0; i < len / 4; i++) {
        if (g_au.count) {
            out[2 * i] = g_au.ring[2 * g_au.head];
            out[2 * i + 1] = g_au.ring[2 * g_au.head + 1];
            g_au.head = (g_au.head + 1) % g_au.size;
            g_au.count--;
        } else {
            out[2 * i] = out[2 * i + 1] = 0;
            g_au.underruns++;
        }
    }
}

void InitAudio() {
    g_au.ring.assign(g_au.size * 2, 0);
    SDL_AudioSpec want = {};
    want.freq = 48000;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = kAudioFrames;
    want.callback = AudioCallback;
    // The card can be busy for a moment (a launcher that just stopped another emulator): retry, then try SDL's
    // default device. Every failure is logged. (Never an empty AUDIODEV: unsetenv, not setenv "".)
    for (int attempt = 1; attempt <= 6 && !g_au.dev; attempt++) {
        if (attempt == 4) {
            unsetenv("AUDIODEV");
            fprintf(stderr, "audio: AUDIODEV unset, trying SDL's default device\n");
        }
        g_au.dev = SDL_OpenAudioDevice(nullptr, 0, &want, &g_au.have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
        if (!g_au.dev) {
            fprintf(stderr, "audio: open attempt %d failed: %s\n", attempt, SDL_GetError());
            SDL_Delay(250);
        }
    }
    if (!g_au.dev) {
        fprintf(stderr, "audio: no sound (the game runs silently)\n");
        return;
    }
    fprintf(stderr, "audio: opened, device %d Hz, %d channels, %d frames a buffer (%s), volume %d of 10\n", g_au.have.freq,
            g_au.have.channels, g_au.have.samples, SDL_GetCurrentAudioDriver(), g_set.volume);
    SDL_PauseAudioDevice(g_au.dev, 0);
}

size_t AudioBatch(const int16_t *data, size_t frames) {
    if (!g_au.dev || !frames) return frames;
    SDL_LockAudioDevice(g_au.dev);
    // Keep about two and a half device buffers queued: bend the rate by up to half a percent to hold it there
    const double target = g_au.have.samples * 2.5;
    double err = (g_au.count - target) / target;
    err = std::max(-1.0, std::min(1.0, err));
    const double step = g_au.core_rate / g_au.have.freq * (1.0 + 0.005 * err) * g_au.speed;
    const int gain = g_set.volume * 256 / 10;
    // pos runs over the input, where index -1 is the last frame of the previous batch
    double pos = g_au.pos;
    while (pos < (double)frames - 1) {
        const int i = pos < 0 ? -1 : (int)pos;
        const int frac = (int)((pos - i) * 256);
        for (int c = 0; c < 2; c++) {
            const int a = i < 0 ? g_au.last[c] : data[2 * i + c];
            const int b = data[2 * (i + 1) + c];
            const int v = a + (((b - a) * frac) >> 8);
            if (v > g_au.loudest) g_au.loudest = v;
            if (g_au.count < g_au.size)
                g_au.ring[2 * ((g_au.head + g_au.count) % g_au.size) + c] = (int16_t)((v * gain) >> 8);
        }
        if (g_au.count < g_au.size) g_au.count++;
        else g_au.dropped++;
        pos += step;
    }
    g_au.pos = pos - frames;
    g_au.last[0] = data[2 * (frames - 1)];
    g_au.last[1] = data[2 * (frames - 1) + 1];
    SDL_UnlockAudioDevice(g_au.dev);
    return frames;
}
void AudioSample(int16_t l, int16_t r) {
    const int16_t s[2] = {l, r};
    AudioBatch(s, 1);
}

// ---------------------------------------------------------------- libretro glue
std::map<std::string, std::string> g_options;
uint16_t g_pad[2] = {0, 0};
bool g_render = true;
bool g_new_picture = false;

void CoreLog(enum retro_log_level level, const char *fmt, ...) {
    if (level < RETRO_LOG_INFO) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

bool Environment(unsigned cmd, void *data) {
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return *(const retro_pixel_format *)data == RETRO_PIXEL_FORMAT_RGB565;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        *(const char **)data = "bios";
        return true;
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *(const char **)data = "saves";
        return true;
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        ((retro_log_callback *)data)->log = CoreLog;
        return true;
    case RETRO_ENVIRONMENT_SET_VARIABLES: {
        // "Description; default|other|...": the core expects the front end to hand the defaults back
        auto user = ReadPairs("options.ini");
        for (const retro_variable *v = (const retro_variable *)data; v && v->key && v->value; v++) {
            const char *p = strstr(v->value, "; ");
            if (!p) continue;
            p += 2;
            const char *end = strchr(p, '|');
            g_options[v->key] = end ? std::string(p, end - p) : std::string(p);
            if (user.count(v->key)) g_options[v->key] = user[v->key];
        }
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        retro_variable *v = (retro_variable *)data;
        auto it = g_options.find(v->key);
        if (it == g_options.end()) return false;
        v->value = it->second.c_str();
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        *(bool *)data = false;
        return true;
    case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
        *(int *)data = (g_render ? 1 : 0) | 2;
        return true;
    default:
        return false;
    }
}

void VideoRefresh(const void *data, unsigned width, unsigned height, size_t pitch) {
    if (!data || !g_render) return;
#ifdef PANDORY_TEST
    // S9X_TEST_HASH=file: one checksum per drawn frame, to compare builds
    static FILE *hashes = getenv("S9X_TEST_HASH") ? fopen(getenv("S9X_TEST_HASH"), "w") : nullptr;
    if (hashes) {
        uint64_t h = 1469598103934665603ULL;
        for (unsigned y = 0; y < height; y++) {
            const uint8_t *row = (const uint8_t *)data + y * pitch;
            for (unsigned x = 0; x < width * 2; x++) h = (h ^ row[x]) * 1099511628211ULL;
        }
        fprintf(hashes, "%ux%u %016llx\n", width, height, (unsigned long long)h);
    }
#endif
    Frame &f = BackBuffer();
    f.w = std::min<int>(width, kMaxW);
    f.h = std::min<int>(height, kMaxH);
    f.full = false;
    for (int y = 0; y < f.h; y++)
        memcpy(f.px + y * kMaxW, (const uint8_t *)data + y * pitch, f.w * 2);
    g_new_picture = true;
}
void InputPoll() {}
int16_t InputState(unsigned port, unsigned device, unsigned, unsigned id) {
    if (port > 1 || (device & RETRO_DEVICE_MASK) != RETRO_DEVICE_JOYPAD || id >= 12) return 0;
    return (g_pad[port] >> id) & 1;
}

// ---------------------------------------------------------------- games and saves
std::string g_game_path, g_game_name;
std::vector<uint8_t> g_rom, g_sram, g_rtc;

std::string Lower(std::string s) {
    for (char &c : s) c = tolower((unsigned char)c);
    return s;
}
bool EndsWith(const std::string &s, const char *e) {
    const size_t n = strlen(e);
    return s.size() >= n && Lower(s.substr(s.size() - n)) == e;
}
bool IsRomName(const std::string &s) {
    for (const char *e : {".sfc", ".smc", ".fig", ".swc", ".bs", ".st"})
        if (EndsWith(s, e)) return true;
    return false;
}

bool ReadFile(const std::string &path, std::vector<uint8_t> &out, size_t limit) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    bool ok = n > 0 && (size_t)n <= limit;
    if (ok) {
        out.resize(n);
        ok = fread(out.data(), 1, n, f) == (size_t)n;
    }
    fclose(f);
    return ok;
}

uint32_t Le16(const uint8_t *p) { return p[0] | p[1] << 8; }
uint32_t Le32(const uint8_t *p) { return Le16(p) | Le16(p + 2) << 16; }

// The first ROM inside a zip file (stored or deflated)
bool UnzipRom(const std::vector<uint8_t> &z, std::vector<uint8_t> &out) {
    if (z.size() < 22) return false;
    size_t end = z.size() - 22;
    while (end > 0 && Le32(&z[end]) != 0x06054b50) end--;
    if (Le32(&z[end]) != 0x06054b50) return false;
    const int entries = Le16(&z[end + 10]);
    size_t p = Le32(&z[end + 16]);
    for (int i = 0; i < entries; i++) {
        if (p > z.size() || z.size() - p < 46 || Le32(&z[p]) != 0x02014b50) return false;
        const int method = Le16(&z[p + 10]);
        const size_t csize = Le32(&z[p + 20]), usize = Le32(&z[p + 24]);
        const size_t nlen = Le16(&z[p + 28]), skip = 46 + nlen + Le16(&z[p + 30]) + Le16(&z[p + 32]);
        const size_t local = Le32(&z[p + 42]);
        if (z.size() - p - 46 < nlen) return false;
        const std::string name((const char *)&z[p + 46], nlen);
        p += skip;
        if (!IsRomName(name) || usize == 0 || usize > 16u << 20) continue;
        if (local > z.size() || z.size() - local < 30) return false;
        const size_t data = local + 30 + Le16(&z[local + 26]) + Le16(&z[local + 28]);
        if (data > z.size() || csize > z.size() - data) return false;
        out.resize(usize);
        if (method == 0) {
            if (csize != usize) return false;
            memcpy(out.data(), &z[data], usize);
            return true;
        }
        if (method != 8) return false;
        z_stream s = {};
        if (inflateInit2(&s, -MAX_WBITS) != Z_OK) return false;
        s.next_in = (Bytef *)&z[data];
        s.avail_in = csize;
        s.next_out = out.data();
        s.avail_out = usize;
        const int r = inflate(&s, Z_FINISH);
        inflateEnd(&s);
        return r == Z_STREAM_END && s.total_out == usize;
    }
    return false;
}

std::string SavePath(const char *ext) { return "saves/" + g_game_name + ext; }

void LoadMemory(unsigned type, const char *ext, std::vector<uint8_t> &shadow) {
    const size_t n = retro_get_memory_size(type);
    uint8_t *m = (uint8_t *)retro_get_memory_data(type);
    shadow.clear();
    if (!n || !m) return;
    std::vector<uint8_t> in;
    if (ReadFile(SavePath(ext), in, 1 << 20)) {
        memcpy(m, in.data(), std::min(n, in.size()));
        fprintf(stderr, "save: loaded %s (%zu bytes)\n", SavePath(ext).c_str(), in.size());
    }
    shadow.assign(m, m + n);
}
void StoreMemory(unsigned type, const char *ext, std::vector<uint8_t> &shadow) {
    const size_t n = retro_get_memory_size(type);
    const uint8_t *m = (const uint8_t *)retro_get_memory_data(type);
    if (!n || !m || shadow.size() != n || memcmp(m, shadow.data(), n) == 0) return;
    if (WriteFileAtomic(SavePath(ext), m, n)) shadow.assign(m, m + n);
    else fprintf(stderr, "save: could not write %s\n", SavePath(ext).c_str());
}
void StoreSaves() {
    if (g_game_name.empty()) return;
    StoreMemory(RETRO_MEMORY_SAVE_RAM, ".srm", g_sram);
    StoreMemory(RETRO_MEMORY_RTC, ".rtc", g_rtc);
}

bool StartCore() {
    static bool asked = false;
    if (!asked) {
        asked = true;
        const char *e = getenv("S9X_DRAW_THREAD");
        const bool want = (!e || atoi(e) != 0) && sysconf(_SC_NPROCESSORS_CONF) > 1;
        fprintf(stderr, "drawing thread: %s\n", S9xDrawStart(want) ? "on" : "off");
    }
    retro_set_environment(Environment);
    retro_init();
    retro_set_video_refresh(VideoRefresh);
    retro_set_audio_sample(AudioSample);
    retro_set_audio_sample_batch(AudioBatch);
    retro_set_input_poll(InputPoll);
    retro_set_input_state(InputState);
    return true;
}

bool g_loaded = false;
int g_ff = 1; // fast forward: game frames per picture. Not saved: a game always starts at normal speed.
void CloseGame() {
    if (!g_loaded) return;
    StoreSaves();
    retro_unload_game();
    retro_deinit();
    g_loaded = false;
    g_game_name.clear();
}

bool LoadGame(const std::string &path) {
    std::vector<uint8_t> file, rom;
    if (!ReadFile(path, file, 32u << 20)) {
        fprintf(stderr, "rom: cannot read %s\n", path.c_str());
        return false;
    }
    if (EndsWith(path, ".zip")) {
        if (!UnzipRom(file, rom)) {
            fprintf(stderr, "rom: no SNES game found in %s\n", path.c_str());
            return false;
        }
    } else {
        rom.swap(file);
    }
    CloseGame();
    StartCore();
    g_rom.swap(rom);
    g_game_path = path;
    const size_t rom_size = g_rom.size();
    if (rom_size < 0x10000) g_rom.resize(0x10000, 0); // the core's BS-X check reads up to 64 KB whatever the size
    retro_game_info info = {g_game_path.c_str(), g_rom.data(), rom_size, nullptr};
    if (!retro_load_game(&info)) {
        fprintf(stderr, "rom: refused %s (%zu bytes)\n", path.c_str(), rom_size);
        retro_deinit();
        return false;
    }
    g_loaded = true;
    g_ff = 1;
    size_t slash = path.find_last_of('/');
    g_game_name = path.substr(slash == std::string::npos ? 0 : slash + 1);
    size_t dot = g_game_name.find_last_of('.');
    if (dot != std::string::npos && dot) g_game_name.resize(dot);
    LoadMemory(RETRO_MEMORY_SAVE_RAM, ".srm", g_sram);
    LoadMemory(RETRO_MEMORY_RTC, ".rtc", g_rtc);
    retro_system_av_info av;
    retro_get_system_av_info(&av);
    g_au.core_rate = av.timing.sample_rate;
    g_frame_ms = 1000.0 / av.timing.fps;
    fprintf(stderr, "rom: loaded %s (%zu bytes), %.3f fps, %.0f Hz sound\n", path.c_str(), rom_size, av.timing.fps,
            av.timing.sample_rate);
    return true;
}

std::string SaveState() {
    std::vector<uint8_t> s(retro_serialize_size());
    const std::string path = SavePath((".s" + std::to_string(g_set.slot)).c_str());
    if (s.empty() || !retro_serialize(s.data(), s.size()) || !WriteFileAtomic(path, s.data(), s.size()))
        return "COULD NOT SAVE";
    fprintf(stderr, "state: saved %s (%zu bytes)\n", path.c_str(), s.size());
    return "SAVED";
}
std::string LoadState() {
    std::vector<uint8_t> s;
    if (!ReadFile(SavePath((".s" + std::to_string(g_set.slot)).c_str()), s, 8u << 20)) return "SLOT IS EMPTY";
    const bool ok = retro_unserialize(s.data(), s.size());
    fprintf(stderr, "state: load %s (%zu bytes)\n", ok ? "ok" : "failed", s.size());
    return ok ? "LOADED" : "COULD NOT LOAD";
}

std::string BaseName(const std::string &path) { return path.substr(path.find_last_of('/') + 1); }

// Games come from <card>/roms_sfc (the emulator runs in <card>/pandory/snes9x, so the first entry is that card's;
// the others cover games kept on a different card) and from the emulator's own roms folder. Returns full paths.
std::vector<std::string> ListGames() {
    const char *const dirs[] = {"../../roms_sfc", "/media/usb0/roms_sfc", "/media/sdcard/roms_sfc",
                                "/mnt/sdcard/roms_sfc", "/media/mmcblk1p1/roms_sfc", "roms"};
    std::vector<std::string> v;
    std::vector<std::pair<dev_t, ino_t>> seen; // two paths can be one folder
    for (const char *dir : dirs) {
        struct stat st;
        if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        const std::pair<dev_t, ino_t> id(st.st_dev, st.st_ino);
        if (std::find(seen.begin(), seen.end(), id) != seen.end()) continue;
        seen.push_back(id);
        DIR *d = opendir(dir);
        if (!d) continue;
        size_t found = 0;
        while (dirent *e = readdir(d)) {
            const std::string n = e->d_name;
            if (n[0] != '.' && (IsRomName(n) || EndsWith(n, ".zip"))) {
                v.push_back(std::string(dir) + "/" + n);
                found++;
            }
        }
        closedir(d);
        fprintf(stderr, "games: %zu in %s\n", found, dir);
    }
    std::sort(v.begin(), v.end(), [](const std::string &a, const std::string &b) {
        return Lower(BaseName(a)) < Lower(BaseName(b));
    });
    return v;
}

// ---------------------------------------------------------------- menu
enum Screen { PLAYING, MENU, GAMES };
struct Menu {
    Screen screen = GAMES;
    int sel = 0;
    std::vector<std::string> games;
    std::string note;
} g_menu;

enum Item { RESUME, SAVE, LOAD, FAST, SLOT, SELECT, HOLD, SKIP, PICTURE, SMOOTH, VOLUME, SPEED, RESET, OTHER, QUIT, ITEMS };

std::string ItemText(int i) {
    switch (i) {
    case RESUME: return "Resume";
    case SAVE: return "Save state";
    case LOAD: return "Load state";
    case FAST: return std::string("Fast forward  < ") + (g_ff == 1 ? "off" : g_ff == 2 ? "2x" : "3x") + " >";
    case SLOT: return "Slot  < " + std::to_string(g_set.slot + 1) + " >";
    case SELECT: return "Press SNES Select";
    case HOLD: return std::string("Hold Start = Select  < ") + (g_set.hold_select ? "on" : "off") + " >";
    case SKIP: return std::string("Frame skip  < ") + (g_set.frameskip ? "on" : "off") + " >";
    case PICTURE: return std::string("Picture  < ") + (g_set.fullscreen43 ? "full screen" : "512x448") + " >";
    case SMOOTH: return std::string("Smoothing  < ") + (g_set.smooth ? "on" : "off") + " >";
    case VOLUME: return "Volume  < " + std::to_string(g_set.volume) + " >";
    case SPEED: return std::string("Show speed  < ") + (g_set.show_speed ? "on" : "off") + " >";
    case RESET: return "Reset game";
    case OTHER: return "Choose another game";
    default: return "Quit";
    }
}

void DrawMenu() {
    Frame &f = BackBuffer();
    f.w = 320;
    f.h = 240;
    f.full = true;
    for (int y = 0; y < f.h; y++)
        for (int x = 0; x < f.w; x++) f.px[y * kMaxW + x] = 0x0008;
    const uint16_t white = 0xFFFF, yellow = 0xFFE0, grey = 0x9CD3;
    if (g_menu.screen == MENU) {
        DrawText(f, 16, 10, g_game_name.substr(0, 36), grey);
        for (int i = 0; i < ITEMS; i++)
            DrawText(f, 32, 24 + i * 12, (i == g_menu.sel ? "> " : "  ") + ItemText(i), i == g_menu.sel ? yellow : white);
    } else {
        DrawText(f, 16, 10, "SNES9X - choose a game", grey);
        const int total = g_menu.games.size() + 1, rows = 13;
        const int first = std::max(0, std::min(g_menu.sel - rows / 2, total - rows));
        for (int r = 0; r < rows && first + r < total; r++) {
            const int i = first + r;
            std::string t = i < (int)g_menu.games.size() ? BaseName(g_menu.games[i]).substr(0, 35) : std::string("[ Quit ]");
            DrawText(f, 16, 30 + r * 14, (i == g_menu.sel ? "> " : "  ") + t, i == g_menu.sel ? yellow : white);
        }
        if (g_menu.games.empty()) DrawText(f, 16, 70, "Put games in the roms_sfc folder", white);
    }
    DrawText(f, 16, 216, g_menu.note.empty() ? std::string("1/3: choose  2: back  Select+4: quit") : g_menu.note, grey);
    Submit();
}

void OpenGameList() {
    g_menu.games = ListGames();
    g_menu.screen = GAMES;
    g_menu.sel = 0;
}

} // namespace

int main(int argc, char **argv) {
    InstallCrashNote();
    signal(SIGTERM, OnStopSignal);
    signal(SIGINT, OnStopSignal);
    signal(SIGHUP, OnStopSignal);
    setvbuf(stderr, nullptr, _IOLBF, 0);
    mkdir("roms", 0755);
    mkdir("saves", 0755);
    mkdir("bios", 0755);
    LoadSettings();

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    LoadKeys();
    if (!InitVideo()) {
        fprintf(stderr, "video: %s\n", SDL_GetError());
        return 1;
    }
    InitAudio();
    const bool profile = EnvInt("S9X_PROFILE", 0) != 0;
    const int skip_env = EnvInt("S9X_FRAMESKIP", -1);
    fprintf(stderr, "frame skip: %s; profile: %s\n",
            (skip_env >= 0 ? skip_env : g_set.frameskip) ? "on (1 in a row at most)" : "off",
            profile ? "on" : "off (set S9X_PROFILE=1 in the launcher)");

    if (argc > 1 && LoadGame(argv[1])) g_menu.screen = PLAYING;
    else {
        OpenGameList();
        fprintf(stderr, "games in the list: %zu\n", g_menu.games.size());
    }

    pandory::StartFilter start[2];
    bool chord_latched = false;
    uint16_t held_block[2] = {0, 0};
    int select_frames = 0, keys_logged = 0;
    double deadline = NowMs();
    bool late = false;
    // profile window
    double win_start = NowMs(), run_ms = 0, hand_ms = 0, wait_ms = 0;
    int win_frames = 0, win_skipped = 0, autosave = 0;
    double speed_fps = 0, speed_start = NowMs(), loop_ms = 1000.0 / 60;
    bool drew_last = true;
    int speed_frames = 0;
    bool running = true;
    uint32_t frame_no = 0;
#ifdef PANDORY_TEST
    // Test builds only: S9X_TEST_KEYS="frame:keyname:1|0,..." injects keys, S9X_TEST_SHOT="frame:file.ppm", S9X_TEST_FRAMES=n
    const char *test_keys = getenv("S9X_TEST_KEYS");
#endif

    while (running && !g_quit) {
        frame_no++;
#ifdef PANDORY_TEST
        {
            static int last_screen = -1;
            if ((int)g_menu.screen != last_screen) {
                last_screen = g_menu.screen;
                fprintf(stderr, "test: frame %u screen %s\n", frame_no,
                        g_menu.screen == PLAYING ? "playing" : g_menu.screen == MENU ? "menu" : "games");
            }
        }
#endif
#ifdef PANDORY_TEST
        for (const char *p = test_keys; p && *p;) {
            unsigned at = 0;
            int down = 0;
            char name[32] = {0};
            if (sscanf(p, "%u:%31[^:]:%d", &at, name, &down) == 3 && at == frame_no) {
                SDL_Event e = {};
                e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
                e.key.keysym.scancode = SDL_GetScancodeFromName(name);
                SDL_PushEvent(&e);
            }
            p = strchr(p, ',');
            if (p) p++;
        }
        if (EnvInt("S9X_TEST_FRAMES", 0) && (int)frame_no > EnvInt("S9X_TEST_FRAMES", 0)) break;
#endif
        static bool down[SDL_NUM_SCANCODES];
        std::vector<SDL_Scancode> pressed;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type != SDL_KEYDOWN && e.type != SDL_KEYUP) continue;
            const SDL_Scancode sc = e.key.keysym.scancode;
            if (sc >= SDL_NUM_SCANCODES) continue;
            down[sc] = e.type == SDL_KEYDOWN;
            if (e.type != SDL_KEYDOWN) continue;
            if (!e.key.repeat && keys_logged < 24) {
                bool bound = false;
                for (int p = 0; p < 2; p++)
                    for (int i = 0; i < 12; i++) bound |= g_key[p][i] == sc;
                fprintf(stderr, "key: scancode %d (%s)%s\n", sc, SDL_GetScancodeName(sc), bound ? ", the game's" : "");
                keys_logged++;
            }
            // hold Select or Start and press button 4: quit, as in the other emulators
            if (!e.key.repeat && ((sc == SDL_SCANCODE_D && (down[SDL_SCANCODE_1] || down[SDL_SCANCODE_I])) ||
                                  (sc == SDL_SCANCODE_N && down[SDL_SCANCODE_9]))) {
                running = false;
                break;
            }
            // the menu: Select + Start of one player, or 1+2
            const bool is_one = sc == g_key[0][RETRO_DEVICE_ID_JOYPAD_START];
            const bool is_two = sc == g_key[1][RETRO_DEVICE_ID_JOYPAD_START];
            const bool one = down[g_key[0][RETRO_DEVICE_ID_JOYPAD_START]], two = down[g_key[1][RETRO_DEVICE_ID_JOYPAD_START]];
            const bool sel_start = (sc == SDL_SCANCODE_I && one) || (sc == SDL_SCANCODE_9 && two);
            const bool other = sel_start || (is_one ? two || down[SDL_SCANCODE_I] : one || down[SDL_SCANCODE_9]);
            const bool chord = pandory::ChordDown(is_one || is_two || sel_start, e.key.repeat != 0, other, chord_latched);
            if (chord || sc == SDL_SCANCODE_F1) {
                start[0].Cancel();
                start[1].Cancel();
                if (g_menu.screen == PLAYING) {
                    g_menu.screen = MENU;
                    g_menu.sel = RESUME;
                    g_menu.note.clear();
                    StoreSaves();
                } else if (g_menu.screen == MENU) {
                    g_menu.screen = PLAYING;
                    held_block[0] = held_block[1] = 0xFFFF;
                    deadline = NowMs();
                }
                continue;
            }
            pressed.push_back(sc);
        }
        pandory::ChordRelease(down[g_key[0][RETRO_DEVICE_ID_JOYPAD_START]], down[g_key[1][RETRO_DEVICE_ID_JOYPAD_START]],
                              chord_latched);

        if (g_menu.screen != PLAYING) {
            start[0].Cancel();
            start[1].Cancel();
            for (SDL_Scancode sc : pressed) {
                auto is = [&](int p, int id) { return sc == g_key[p][id]; };
                const bool up = is(0, RETRO_DEVICE_ID_JOYPAD_UP) || is(1, RETRO_DEVICE_ID_JOYPAD_UP);
                const bool dn = is(0, RETRO_DEVICE_ID_JOYPAD_DOWN) || is(1, RETRO_DEVICE_ID_JOYPAD_DOWN);
                const bool lf = is(0, RETRO_DEVICE_ID_JOYPAD_LEFT) || is(1, RETRO_DEVICE_ID_JOYPAD_LEFT);
                const bool rt = is(0, RETRO_DEVICE_ID_JOYPAD_RIGHT) || is(1, RETRO_DEVICE_ID_JOYPAD_RIGHT);
                // cabinet buttons 1 and 3 choose and button 2 goes back, whatever they are bound to in the game
                const bool ok = sc == SDL_SCANCODE_A || sc == SDL_SCANCODE_C || sc == SDL_SCANCODE_K ||
                                sc == SDL_SCANCODE_M || sc == SDL_SCANCODE_RETURN;
                const bool back = sc == SDL_SCANCODE_B || sc == SDL_SCANCODE_L || sc == SDL_SCANCODE_ESCAPE;
                const int count = g_menu.screen == MENU ? (int)ITEMS : (int)g_menu.games.size() + 1;
                if (up) g_menu.sel = (g_menu.sel + count - 1) % count;
                if (dn) g_menu.sel = (g_menu.sel + 1) % count;
                if (g_menu.screen == GAMES) {
                    if (lf) g_menu.sel = std::max(0, g_menu.sel - 13);
                    if (rt) g_menu.sel = std::min(count - 1, g_menu.sel + 13);
                    if (back && g_loaded) g_menu.screen = MENU, g_menu.sel = RESUME;
                    if (ok) {
                        if (g_menu.sel >= (int)g_menu.games.size()) running = false;
                        else if (LoadGame(g_menu.games[g_menu.sel])) {
                            g_menu.screen = PLAYING;
                            held_block[0] = held_block[1] = 0xFFFF;
                            deadline = NowMs();
                        } else {
                            g_menu.note = "COULD NOT LOAD THAT GAME";
                        }
                    }
                    continue;
                }
                const int d = rt || ok ? 1 : lf ? -1 : 0;
                bool close = back;
                if (d) {
                    switch (g_menu.sel) {
                    case SLOT: g_set.slot = (g_set.slot + 4 + d) % 4; break;
                    case HOLD: g_set.hold_select ^= 1; break;
                    case SKIP: g_set.frameskip ^= 1; break;
                    case PICTURE: g_set.fullscreen43 ^= 1; break;
                    case SMOOTH: g_set.smooth ^= 1; break;
                    case VOLUME: g_set.volume = std::max(0, std::min(10, g_set.volume + d)); break;
                    case SPEED: g_set.show_speed ^= 1; break;
                    case FAST: g_ff = 1 + (g_ff - 1 + 3 + d) % 3; break;
                    default: break;
                    }
                    if (g_menu.sel >= SLOT && g_menu.sel <= SPEED && g_menu.sel != SELECT) SaveSettings();
                }
                if (ok) {
                    switch (g_menu.sel) {
                    case RESUME: close = true; break;
                    case SAVE: g_menu.note = SaveState(); break;
                    case LOAD: g_menu.note = LoadState(); close = g_menu.note == "LOADED"; break;
                    case SELECT: select_frames = 8; close = true; break;
                    case RESET: retro_reset(); close = true; break;
                    case OTHER: StoreSaves(); OpenGameList(); break;
                    case QUIT:
#ifdef PANDORY_TEST
                        fprintf(stderr, "test: quit item chosen at frame %u\n", frame_no);
#endif
                        running = false;
                        break;
                    default: break;
                    }
                }
                if (close && g_menu.screen == MENU) {
                    g_menu.screen = PLAYING;
                    held_block[0] = held_block[1] = 0xFFFF;
                    deadline = NowMs();
                }
            }
            if (g_menu.screen != PLAYING) {
                DrawMenu();
                SDL_Delay(15);
                win_start = speed_start = NowMs();
                win_frames = speed_frames = win_skipped = 0;
                run_ms = hand_ms = wait_ms = 0;
                g_vid.upload_ms = g_vid.present_ms = 0;
                g_au.underruns = g_au.dropped = 0; // silence in the menus is not a shortage
                g_au.loudest = 0;
                continue;
            }
        }

        // the pads
        for (int p = 0; p < 2; p++) {
            uint16_t now = 0;
            for (int i = 0; i < 12; i++)
                if (down[g_key[p][i]]) now |= 1 << i;
            if (SelectAlias(p, down)) now |= 1 << RETRO_DEVICE_ID_JOYPAD_SELECT;
            held_block[p] &= now; // buttons held when the menu closed stay dead until let go
            now &= ~held_block[p];
            const pandory::StartOut s =
                start[p].Step(down[g_key[p][RETRO_DEVICE_ID_JOYPAD_START]], g_set.hold_select != 0);
            if (chord_latched) start[p].Cancel();
            now &= ~(1 << RETRO_DEVICE_ID_JOYPAD_START);
            if (s.start && !chord_latched) now |= 1 << RETRO_DEVICE_ID_JOYPAD_START;
            if (s.select && !chord_latched) now |= 1 << RETRO_DEVICE_ID_JOYPAD_SELECT;
            g_pad[p] = now;
        }
        if (select_frames > 0) {
            select_frames--;
            g_pad[0] |= 1 << RETRO_DEVICE_ID_JOYPAD_SELECT;
        }

#ifdef PANDORY_TEST
        {
            static uint16_t last[2];
            for (int p = 0; p < 2; p++)
                if (g_pad[p] != last[p]) {
                    last[p] = g_pad[p];
                    fprintf(stderr, "test: frame %u pad%d mask=%03x start=%d select=%d\n", frame_no, p + 1, g_pad[p],
                            (g_pad[p] >> RETRO_DEVICE_ID_JOYPAD_START) & 1, (g_pad[p] >> RETRO_DEVICE_ID_JOYPAD_SELECT) & 1);
                }
        }
#endif
        const bool skip_on = skip_env >= 0 ? skip_env != 0 : g_set.frameskip != 0;
        const bool draw = !(late && skip_on && drew_last);
        drew_last = draw;
        if (!draw) win_skipped++;
        g_new_picture = false;
        const double t0 = NowMs();
        for (int i = 1; i < g_ff; i++) { // fast forward: the frames in between are not drawn
            g_render = false;
            retro_run();
        }
        g_render = draw;
        retro_run();
        const double t1 = NowMs();
        if (g_new_picture) {
            if (g_set.show_speed || g_ff > 1) {
                Frame &f = BackBuffer();
                char b[32];
                if (g_ff > 1) // what is actually reached, which may be less than chosen
                    snprintf(b, sizeof b, ">> %.1fx", speed_fps * g_ff * g_frame_ms / 1000.0);
                else
                    snprintf(b, sizeof b, "%.0f fps", speed_fps);
                DrawText(f, 8, 8, b, 0xFFE0);
            }
            Submit();
        }
        const double t2 = NowMs();

        const double frame_ms = g_frame_ms;
        deadline += frame_ms;
        double now = NowMs();
        if (now < deadline - 1.0) SDL_Delay((Uint32)(deadline - now - 0.5));
        now = NowMs();
        late = now - deadline > frame_ms * 0.5;
        if (now - deadline > frame_ms * 4) deadline = now; // far behind: do not try to catch up
        const double t3 = NowMs();

        if (++autosave >= 600) {
            autosave = 0;
            StoreSaves();
        }
        speed_frames++;
        if (t3 - speed_start >= 1000) {
            speed_fps = speed_frames * 1000.0 / (t3 - speed_start);
            speed_start = t3;
            speed_frames = 0;
        }
        if (g_ff == 1) {
            loop_ms = frame_ms;
            g_au.speed = 1;
        } else if (t3 - t0 < 100) { // follow the speed really reached, so the sound does not run dry
            loop_ms += (std::max(t3 - t0, frame_ms) - loop_ms) * 0.1;
            g_au.speed = std::max(1.0, g_ff * frame_ms / loop_ms);
        }
        if (t3 - t0 > 100) { // a stall is not a speed figure
            win_start = t3;
            win_frames = win_skipped = 0;
            run_ms = hand_ms = wait_ms = 0;
            g_vid.upload_ms = g_vid.present_ms = 0;
            continue;
        }
        run_ms += t1 - t0;
        hand_ms += t2 - t1;
        wait_ms += t3 - t2;
        if (++win_frames >= 120) {
            if (profile) {
                long rss = 0;
                if (FILE *s = fopen("/proc/self/status", "r")) {
                    char l[128];
                    while (fgets(l, sizeof l, s))
                        if (sscanf(l, "VmRSS: %ld", &rss) == 1) break;
                    fclose(s);
                }
                const int drawn = std::max(1, win_frames - win_skipped);
                double draw_ms = 0, draw_wait_ms = 0;
                S9xDrawTakeStats(&draw_ms, &draw_wait_ms);
                if (g_ff > 1)
                    fprintf(stderr, "fast forward: %dx chosen, %.1fx reached\n", g_ff,
                            g_ff * win_frames * g_frame_ms / (t3 - win_start));
                fprintf(stderr, "drawing: %.1f ms a drawn picture, emulation waited %.1f ms a frame for it\n",
                        draw_ms / drawn, draw_wait_ms / win_frames);
                fprintf(stderr,
                        "profile: %.1f fps | emulation %.1f | hand-over %.1f | wait %.1f ms a frame | picture: upload %.1f present %.1f"
                        " | %d of %d pictures skipped | sound: %u short, %u dropped, loudest %d | RSS %ld kB\n",
                        win_frames * 1000.0 / (t3 - win_start), run_ms / win_frames, hand_ms / win_frames,
                        wait_ms / win_frames, g_vid.upload_ms / drawn, g_vid.present_ms / drawn, win_skipped, win_frames,
                        g_au.underruns, g_au.dropped, g_au.loudest, rss);
            }
            win_start = t3;
            win_frames = win_skipped = 0;
            run_ms = hand_ms = wait_ms = 0;
            g_vid.upload_ms = g_vid.present_ms = 0;
            g_au.underruns = g_au.dropped = 0;
            g_au.loudest = 0;
        }
    }

    CloseGame();
    SaveSettings();
    if (g_au.dev) SDL_CloseAudioDevice(g_au.dev);
    ShutdownVideo();
    S9xDrawStop();
    SDL_Quit();
    return 0;
}
