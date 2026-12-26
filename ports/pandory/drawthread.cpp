// Pandory port: the drawing thread and its queue. One producer (the emulation) and one consumer.
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <stdlib.h>
#include "snes9x.h"
#include "ppu.h"
#include "gfx.h"
#include "drawstate.h"

std::atomic<uint32_t> g_draw_head(0), g_draw_tail(0);
struct SDrawState g_draw;

namespace {
const uint32_t kJobs = 16;
SDrawJob jobs[kJobs];
pthread_t thread;
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
std::atomic<bool> sleeping(false), quit(false);
bool running = false;
std::atomic<uint32_t> draw_us(0);
uint32_t wait_us = 0;

uint64_t NowUs()
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t) t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

void Draw(const SDrawJob &job)
{
#ifdef PANDORY_TEST // test builds only: S9X_TEST_DRAW_DELAY_US slows the drawing thread so that the emulation runs ahead of it
	static const int delay_us = getenv("S9X_TEST_DRAW_DELAY_US") ? atoi(getenv("S9X_TEST_DRAW_DELAY_US")) : 0;
	if (delay_us > 0 && running)
	{
		struct timespec d = {delay_us / 1000000, (delay_us % 1000000) * 1000L};
		nanosleep(&d, NULL);
	}
#endif
	const uint64_t t = NowUs();
	S9xDrawExecute(job);
	draw_us.fetch_add((uint32_t) (NowUs() - t), std::memory_order_relaxed);
}

void *Worker(void *)
{
	for (;;)
	{
		const uint32_t tail = g_draw_tail.load(std::memory_order_relaxed);
		for (int spin = 0; spin < 200 && g_draw_head.load(std::memory_order_acquire) == tail; spin++)
			sched_yield(); // lines arrive close together: stay awake for a moment
		if (g_draw_head.load(std::memory_order_acquire) == tail)
		{
			pthread_mutex_lock(&lock);
			sleeping.store(true);
			while (g_draw_head.load() == tail && !quit.load())
				pthread_cond_wait(&wake, &lock);
			sleeping.store(false);
			pthread_mutex_unlock(&lock);
			if (g_draw_head.load(std::memory_order_acquire) == tail)
				return NULL; // told to quit and nothing left
		}
		Draw(jobs[tail % kJobs]);
		g_draw_tail.store(tail + 1, std::memory_order_release);
	}
}
} // namespace

void S9xDrawWaitSlow(void)
{
	const uint64_t t = NowUs();
	const uint32_t head = g_draw_head.load(std::memory_order_relaxed);
	while (g_draw_tail.load(std::memory_order_acquire) != head)
		sched_yield();
	wait_us += (uint32_t) (NowUs() - t);
}

SDrawJob *S9xDrawSlot(void)
{
	const uint32_t head = g_draw_head.load(std::memory_order_relaxed);
	if (head - g_draw_tail.load(std::memory_order_acquire) >= kJobs)
	{
		const uint64_t t = NowUs();
		while (head - g_draw_tail.load(std::memory_order_acquire) >= kJobs)
			sched_yield();
		wait_us += (uint32_t) (NowUs() - t);
	}
	return &jobs[head % kJobs];
}

void S9xDrawSubmit(void)
{
	const uint32_t head = g_draw_head.load(std::memory_order_relaxed);
	if (!running)
	{
		Draw(jobs[head % kJobs]);
		return;
	}
	g_draw_head.store(head + 1); // sequentially consistent, pairs with "sleeping" in the worker
	if (sleeping.load())
	{
		pthread_mutex_lock(&lock);
		pthread_cond_signal(&wake);
		pthread_mutex_unlock(&lock);
	}
}

bool S9xDrawStart(bool threaded)
{
	if (threaded && !running)
	{
		quit.store(false);
		running = pthread_create(&thread, NULL, Worker, NULL) == 0;
	}
	return running;
}

void S9xDrawStop(void)
{
	if (!running)
		return;
	S9xDrawSync();
	pthread_mutex_lock(&lock);
	quit.store(true);
	pthread_cond_signal(&wake);
	pthread_mutex_unlock(&lock);
	pthread_join(thread, NULL);
	running = false;
}

void S9xDrawTakeStats(double *draw_ms, double *wait_ms)
{
	*draw_ms = draw_us.exchange(0) / 1000.0;
	*wait_ms = wait_us / 1000.0;
	wait_us = 0;
}
