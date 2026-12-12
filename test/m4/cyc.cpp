// Cycle trace scenario: one case, a few blocks between two markers (see cycles.py).
#include "fd_engine.h"
using namespace fd;
extern "C" __attribute__((noinline)) void fd_mark_start() { __asm volatile("nop"); }
extern "C" __attribute__((noinline)) void fd_mark_stop() { __asm volatile("nop"); }
static Pattern pat;
static Engine eng;
static float L[kBlockSize], R[kBlockSize];
#ifndef CASE
#define CASE 0
#endif
int main()
{
    eng.init(&pat);
    const int c = CASE;
    if (c == 1) // default groove
        eng.play();
    if (c == 2 || c == 3)
    {
        for (int i = 0; i < kInstrumentCount; i++)
        {
            pat.tracks[i].euclidOn = 1;
            pat.tracks[i].euclidHits = 32;
            for (int d = 0; d < kDistTypeCount; d++)
                pat.tracks[i].dist[d] = (d == i % 6) ? 4 : 0;
            pat.tracks[i].dist[(i + 3) % 6] = 2;
        }
        pat.sherman[kShOn] = c == 3;
        eng.play();
    }
    for (int b = 0; b < 40; b++) // warm-up: voices sounding, glides settled
        eng.render(L, R, kBlockSize);
    fd_mark_start();
    for (int b = 0; b < BLOCKS; b++)
        eng.render(L, R, kBlockSize);
    fd_mark_stop();
    return 0;
}
