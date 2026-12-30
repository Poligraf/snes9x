// Development only: runs the core without SDL, screen or sound, as fast as it can, and prints what a frame costs.
// usage: bench ROM [frames=1500] [left out of the timing=300]
// S9X_BENCH_THREAD=1: with the drawing thread, as in the game; the time is then what the main core's frame takes, waiting included.
// S9X_BENCH_HASH=<file>: per frame a checksum of picture and sound, every 60 frames one of the whole machine (save state).
// Two builds that emulate the same thing write the same file. S9X_SAMPLE=<file> with SAMPLER=1: see sampler.cpp.
#include "../../../libretro/libretro.h"
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <vector>

static std::map<std::string, std::string> opts;
static unsigned frame_no;
static uint64_t pic, snd;
static bool hashing;
static uint64_t mix(uint64_t h, const void *p, size_t n) {
    const uint8_t *b = (const uint8_t *)p;
    while (n >= 4) { uint32_t w; memcpy(&w, b, 4); h = (h ^ w) * 1099511628211ULL; b += 4; n -= 4; }
    while (n--) h = (h ^ *b++) * 1099511628211ULL;
    return h;
}
static void Log(retro_log_level l, const char *f, ...) { if (l < RETRO_LOG_WARN) return; va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); }
static bool Env(unsigned cmd, void *d) {
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: return *(const retro_pixel_format *)d == RETRO_PIXEL_FORMAT_RGB565;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)d = "."; return true;
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((retro_log_callback *)d)->log = Log; return true;
    case RETRO_ENVIRONMENT_SET_VARIABLES:
        for (const retro_variable *v = (const retro_variable *)d; v && v->key && v->value; v++)
            if (const char *p = strstr(v->value, "; ")) { p += 2; const char *e = strchr(p, '|'); opts[v->key] = e ? std::string(p, e - p) : std::string(p); }
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        retro_variable *v = (retro_variable *)d; auto i = opts.find(v->key); if (i == opts.end()) return false; v->value = i->second.c_str(); return true; }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool *)d = false; return true;
    case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE: *(int *)d = 3; return true;
    default: return false;
    }
}
static void Video(const void *d, unsigned w, unsigned h, size_t pitch) {
    if (!d || !hashing) return;
    pic = 1469598103934665603ULL ^ w ^ (uint64_t)h << 16;
    for (unsigned y = 0; y < h; y++) pic = mix(pic, (const uint8_t *)d + y * pitch, w * 2);
}
static size_t Batch(const int16_t *d, size_t n) { if (hashing) snd = mix(snd, d, n * 4); return n; }
static void Sample(int16_t l, int16_t r) { const int16_t s[2] = {l, r}; Batch(s, 1); }
static void Poll() {}
// Start and buttons in turn to get past titles and menus, then walk, jump and fire
static int16_t State(unsigned port, unsigned dev, unsigned, unsigned id) {
    if (port || (dev & 0xff) != RETRO_DEVICE_JOYPAD) return 0;
    if (frame_no < 200) return 0;
    unsigned k = 0; const unsigned f = frame_no - 200;
    if (f < 1000) { const unsigned p = f % 120; k = p < 8 ? 1u << RETRO_DEVICE_ID_JOYPAD_START : p >= 40 && p < 48 ? 1u << RETRO_DEVICE_ID_JOYPAD_A : p >= 80 && p < 88 ? 1u << RETRO_DEVICE_ID_JOYPAD_B : 0; }
    else { k = 1u << ((f / 400) % 4 == 3 ? RETRO_DEVICE_ID_JOYPAD_LEFT : RETRO_DEVICE_ID_JOYPAD_RIGHT);
           if (f % 100 < 20) k |= 1u << RETRO_DEVICE_ID_JOYPAD_B; if (f % 40 < 10) k |= 1u << RETRO_DEVICE_ID_JOYPAD_Y; if (f % 600 < 8) k |= 1u << RETRO_DEVICE_ID_JOYPAD_START; }
    return id == RETRO_DEVICE_ID_JOYPAD_MASK ? (int16_t)k : (k >> id) & 1;
}
#ifdef PANDORY_DRAW_THREAD
bool S9xDrawStart(bool threaded);
void S9xDrawStop(void);
#endif
static double Wall() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static double Cpu() { timespec t; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(int n, char **a) {
    if (n < 2) return 2;
    const unsigned frames = n > 2 ? atoi(a[2]) : 1500, skip = n > 3 ? atoi(a[3]) : 300;
    std::vector<uint8_t> rom; FILE *f = fopen(a[1], "rb"); if (!f) { perror(a[1]); return 2; }
    fseek(f, 0, SEEK_END); rom.resize(ftell(f)); fseek(f, 0, SEEK_SET); if (fread(rom.data(), 1, rom.size(), f) != rom.size()) return 2; fclose(f);
    retro_set_environment(Env); retro_set_video_refresh(Video); retro_set_audio_sample(Sample); retro_set_audio_sample_batch(Batch);
    retro_set_input_poll(Poll); retro_set_input_state(State); retro_init();
    retro_game_info g = {a[1], rom.data(), rom.size(), nullptr};
    if (!retro_load_game(&g)) { fprintf(stderr, "the core refused the ROM\n"); return 3; }
    retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
    const char *hf = getenv("S9X_BENCH_HASH"); FILE *h = hf ? fopen(hf, "w") : nullptr; hashing = h != nullptr;
    std::vector<uint8_t> st(h ? retro_serialize_size() : 0);
    double (*Now)() = Cpu;
#ifdef PANDORY_DRAW_THREAD
    if (getenv("S9X_BENCH_THREAD")) { if (!S9xDrawStart(true)) { fprintf(stderr, "no drawing thread\n"); return 4; } Now = Wall; }
#endif
    double t0 = Now(), worst = 0, last = t0;
    for (frame_no = 1; frame_no <= frames; frame_no++) {
        if (frame_no == skip + 1) { t0 = last = Now(); worst = 0; }
        pic = 0; snd = 1469598103934665603ULL; retro_run();
        if (h) { fprintf(h, "%u %016llx %016llx", frame_no, (unsigned long long)pic, (unsigned long long)snd);
                 if (frame_no % 60 == 0) { retro_serialize(st.data(), st.size()); fprintf(h, " %016llx", (unsigned long long)mix(1, st.data(), st.size())); }
                 fputc('\n', h); }
        else { const double t = Now(); if (t - last > worst) worst = t - last; last = t; }
    }
    const double ms = Now() - t0; const char *b = strrchr(a[1], '/');
    printf("%-44.44s %6.2f ms a frame, worst %6.2f, over %u frames\n", b ? b + 1 : a[1], ms / (frames - skip), worst, frames - skip);
    if (h) fclose(h);
    if (getenv("S9X_BENCH_RAM"))   // the first bytes of work RAM, where the test ROMs keep their counters
        if (const uint8_t *r = (const uint8_t *)retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM)) { printf("ram:"); for (int i = 0; i < 20; i++) printf(" %02x", r[i]); printf("\n"); }
#ifdef PANDORY_DRAW_THREAD
    if (Now == Wall) S9xDrawStop();
#endif
    exit(0);   // the sampler writes its file at exit
}
