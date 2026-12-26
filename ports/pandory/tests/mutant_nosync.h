// Mutant for the thread tests (never built for the device): S9xDrawSync() does nothing, so the emulation changes VRAM,
// the tile cache and the colour maps while the drawing thread still reads them. TSan and the picture-hash test must fail.
#if defined(__cplusplus) && !defined(PANDORY_DRAWSYNC_H)
#define PANDORY_DRAWSYNC_H
#include <atomic>
#include <stdint.h>
extern std::atomic<uint32_t> g_draw_head, g_draw_tail;
void S9xDrawWaitSlow(void);
static inline void S9xDrawSync(void) {}
#endif
