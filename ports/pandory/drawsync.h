// Pandory port: the picture is drawn on a second core. This header is the cheap "is it still drawing?" check.
// Anything the drawing code reads that is not copied into its job (VRAM, tile cache flags, colour maps,
// sprite lists, the screen) must call S9xDrawSync() before changing it.
#ifndef PANDORY_DRAWSYNC_H
#define PANDORY_DRAWSYNC_H
#include <atomic>
#include <stdint.h>

extern std::atomic<uint32_t> g_draw_head, g_draw_tail; // jobs handed over / jobs finished
void S9xDrawWaitSlow(void);

static inline void S9xDrawSync(void)
{
	if (g_draw_head.load(std::memory_order_relaxed) != g_draw_tail.load(std::memory_order_acquire))
		S9xDrawWaitSlow();
}
#endif
