// Pandory port: what one drawing job holds, and the copies the drawing code works from.
// Include after snes9x.h, ppu.h and gfx.h.
#ifndef PANDORY_DRAWSTATE_H
#define PANDORY_DRAWSTATE_H
#include "drawsync.h"

struct SDrawIPPU // the parts of IPPU the drawing code reads, under the same names
{
	struct ClipData Clip[2][6];
	uint8	*TileCache[7];
	uint8	*TileCached[7];
	bool8	DoubleWidthPixels;
	bool8	DoubleHeightPixels;
	bool8	Interlace;
	bool8	PseudoHires;
	uint8	MaxBrightness;
	uint8	*XB;
	uint16	ScreenColors[256];
};

struct SDrawJob
{
	struct SPPU		ppu;
	struct SDrawIPPU	ippu;
	uint8	regs[0x40]; // $2100-$213F
	uint16	*Screen, *SubScreen, *ZERO;
	uint8	*ZBuffer, *SubZBuffer;
	uint32	PPL, LinesPerTile, FixedColour, StartY, EndY, ObjGeneration;
	uint8	DoInterlace;
	bool8	Sub; // draw the sub screen first
};

struct SDrawState
{
	struct SPPU		ppu;
	struct SDrawIPPU	ippu;
	uint8			regs[0x40];
	struct SGFX		gfx;
};
extern struct SDrawState g_draw;

#define DREG(address) (g_draw.regs[(address) - 0x2100])

SDrawJob *S9xDrawSlot(void);                  // main core: the job to fill in
void S9xDrawSubmit(void);                     // main core: hand it over (or draw it now if there is no thread)
void S9xDrawExecute(const SDrawJob &job);     // in gfx.cpp
bool S9xDrawStart(bool threaded);             // returns true if a drawing thread is running
void S9xDrawStop(void);
void S9xDrawTakeStats(double *draw_ms, double *wait_ms); // totals since the last call
#endif
