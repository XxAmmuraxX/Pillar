#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <algorithm>
#include <vector>
int main(int c, char** v) {
  int core = atoi(v[1]); bool high = c > 2; if (high) SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
  DWORD_PTR old = SetThreadAffinityMask(GetCurrentThread(), 1ull << core); printf("req LP%d prio=%s old=%llx err=%lu\n", core, high?"high":"normal", (unsigned long long)old, old?0:GetLastError());
  LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f);
  for (int s = 0; s < 8; s++) { int hist[64] = {}; double best = 1e9; LARGE_INTEGER t0; QueryPerformanceCounter(&t0);
    for (;;) { QueryPerformanceCounter(&a); uint64_t x = 1; for (int i = 0; i < 2000000; i++) x = x * 6364136223846793005ull + 1; volatile uint64_t k = x; (void)k; QueryPerformanceCounter(&b); best = std::min(best, (b.QuadPart - a.QuadPart) * 1e3 / f.QuadPart); hist[GetCurrentProcessorNumber()]++; if ((b.QuadPart - t0.QuadPart) > f.QuadPart / 2) break; }
    GROUP_AFFINITY g; GetThreadGroupAffinity(GetCurrentThread(), &g); printf("  t=%.1fs best=%.3f ms mask=%llx on:", (s + 1) * .5, best, (unsigned long long)g.Mask); for (int i = 0; i < 64; i++) if (hist[i]) printf(" LP%d(%d)", i, hist[i]); printf("\n"); }
}
