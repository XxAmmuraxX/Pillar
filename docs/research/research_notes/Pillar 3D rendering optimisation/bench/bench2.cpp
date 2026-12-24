// Scratch benchmark 2: P-core vs E-core, fork-join overhead, parallel hierarchy/cull, write-combined-like dirty-range copy
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <immintrin.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <numeric>
#include <random>
#include <thread>
#include <vector>
#pragma comment(lib, "Synchronization.lib")
static double fq; static double now() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart * fq; } // us
template <class F> void rep(const char* n, F&& f, int reps = 300) { std::vector<double> v; for (int i = 0; i < 20; i++) f(); for (int i = 0; i < reps; i++) { double a = now(); f(); v.push_back(now() - a); } std::sort(v.begin(), v.end()); printf("%-62s med %9.2f us  min %9.2f  p95 %9.2f  p99 %9.2f\n", n, v[reps / 2], v[0], v[reps * 95 / 100], v[reps * 99 / 100]); fflush(stdout); }

struct alignas(16) Aff { __m128 r[3]; };
struct T { float p[3], q[4], s[3]; };
static inline Aff mul(const Aff& a, const Aff& b) { Aff o; const __m128 k = _mm_castsi128_ps(_mm_set_epi32(-1, 0, 0, 0)); for (int i = 0; i < 3; i++) { __m128 x = _mm_shuffle_ps(a.r[i], a.r[i], 0), y = _mm_shuffle_ps(a.r[i], a.r[i], 0x55), z = _mm_shuffle_ps(a.r[i], a.r[i], 0xAA); o.r[i] = _mm_add_ps(_mm_add_ps(_mm_mul_ps(x, b.r[0]), _mm_mul_ps(y, b.r[1])), _mm_add_ps(_mm_mul_ps(z, b.r[2]), _mm_and_ps(a.r[i], k))); } return o; }
static inline Aff mk(const T& l) { float x = l.q[0], y = l.q[1], z = l.q[2], w = l.q[3], sx = l.s[0], sy = l.s[1], sz = l.s[2]; Aff o; o.r[0] = _mm_setr_ps((1 - 2 * (y * y + z * z)) * sx, 2 * (x * y - w * z) * sy, 2 * (x * z + w * y) * sz, l.p[0]); o.r[1] = _mm_setr_ps(2 * (x * y + w * z) * sx, (1 - 2 * (x * x + z * z)) * sy, 2 * (y * z - w * x) * sz, l.p[1]); o.r[2] = _mm_setr_ps(2 * (x * z - w * y) * sx, 2 * (y * z + w * x) * sy, (1 - 2 * (x * x + y * y)) * sz, l.p[2]); return o; }

// minimal fork-join pool: workers sleep with WaitOnAddress, optional spin before sleeping
struct Pool {
    std::vector<std::thread> th; std::atomic<uint32_t> gen{ 0 }, left{ 0 }; std::atomic<int> next{ 0 }; std::function<void(int, int)> fn; int n = 0, chunk = 1; std::atomic<bool> quit{ false }; int spin;
    void work() { for (;;) { int b = next.fetch_add(chunk); if (b >= n) break; fn(b, std::min(n, b + chunk)); } }
    Pool(int workers, int sp) : spin(sp) { for (int i = 0; i < workers; i++) th.emplace_back([this] { uint32_t seen = 0; for (;;) { int s = spin; while (gen.load(std::memory_order_acquire) == seen) { if (s-- > 0) _mm_pause(); else { uint32_t c = seen; WaitOnAddress(&gen, &c, 4, INFINITE); } } seen = gen.load(); if (quit) return; work(); left.fetch_sub(1); } }); }
    void run(int count, int ch, std::function<void(int, int)> f) { fn = std::move(f); n = count; chunk = ch; next = 0; left = (uint32_t)th.size(); gen.fetch_add(1); WakeByAddressAll(&gen); work(); while (left.load(std::memory_order_acquire)) _mm_pause(); }
    ~Pool() { quit = true; gen.fetch_add(1); WakeByAddressAll(&gen); for (auto& t : th) t.join(); }
};

int main() {
    LARGE_INTEGER f; QueryPerformanceFrequency(&f); fq = 1e6 / f.QuadPart; SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    ULONG len = 0; GetSystemCpuSetInformation(nullptr, 0, &len, GetCurrentProcess(), 0); std::vector<char> buf(len); GetSystemCpuSetInformation((PSYSTEM_CPU_SET_INFORMATION)buf.data(), len, &len, GetCurrentProcess(), 0);
    int pc = -1, ec = -1; for (ULONG o = 0; o < len;) { auto* c = (PSYSTEM_CPU_SET_INFORMATION)(buf.data() + o); printf("LP%d core%d eff%d  ", c->CpuSet.LogicalProcessorIndex, c->CpuSet.CoreIndex, c->CpuSet.EfficiencyClass); if (c->CpuSet.EfficiencyClass > 0 && c->CpuSet.LogicalProcessorIndex >= 2 && pc < 0) pc = c->CpuSet.LogicalProcessorIndex; if (c->CpuSet.EfficiencyClass == 0) ec = c->CpuSet.LogicalProcessorIndex; o += c->Size; } printf("\nP=%d E=%d\n", pc, ec);
    const int N = 105000, TR = N / 21; std::mt19937 rng(1); std::uniform_real_distribution<float> U(-1, 1);
    // two layouts: breadth-first across the world, and one contiguous block per tree
    std::vector<T> loc(N); std::vector<int> parBF(N), parTree(N); std::vector<Aff> w(N);
    for (auto& l : loc) l = { { U(rng), U(rng), U(rng) }, { .1f, .2f, .3f, .927f }, { 1, 1, 1 } };
    for (int t = 0; t < TR; t++) for (int k = 0; k < 21; k++) { parTree[t * 21 + k] = k == 0 ? -1 : (k <= 4 ? t * 21 : t * 21 + 1 + (k - 5) / 4); int bf = k == 0 ? t : (k <= 4 ? TR + t * 4 + k - 1 : TR * 5 + t * 16 + k - 5); parBF[bf] = k == 0 ? -1 : (k <= 4 ? t : TR + t * 4 + (k - 5) / 4); }
    auto upd = [&](const std::vector<int>& p, int b, int e) { for (int i = b; i < e; i++) { Aff m = mk(loc[i]); w[i] = p[i] < 0 ? m : mul(w[p[i]], m); } };
    for (int c : { pc, ec }) { SetThreadAffinityMask(GetCurrentThread(), 1ull << c); Sleep(50); printf("-- pinned to %s-core\n", c == pc ? "P" : "E");
        rep("105k matrices, breadth-first array", [&] { upd(parBF, 0, N); }); rep("105k matrices, one contiguous block per tree", [&] { upd(parTree, 0, N); }); rep("10.5k matrices, one block per tree", [&] { upd(parTree, 0, 10500); }); }
    SetThreadAffinityMask(GetCurrentThread(), 0xFFF);
    for (int workers : { 1, 3, 7, 11 }) for (int spin : { 0, 20000 }) { Pool p(workers, spin); char nm[128]; printf("-- %d workers + caller, %s\n", workers, spin ? "spin before sleeping" : "sleep at once");
        snprintf(nm, 128, "empty fork-join"); rep(nm, [&] { p.run(workers + 1, 1, [](int, int) {}); });
        rep("empty fork-join after 2 ms idle", [&] { double t = now(); while (now() - t < 2000) _mm_pause(); p.run(workers + 1, 1, [](int, int) {}); }, 100);
        rep("2.1k matrices (100 trees)", [&] { p.run(100, 10, [&](int b, int e) { upd(parTree, b * 21, e * 21); }); });
        rep("10.5k matrices (500 trees)", [&] { p.run(500, 25, [&](int b, int e) { upd(parTree, b * 21, e * 21); }); });
        rep("105k matrices (5000 trees)", [&] { p.run(TR, 125, [&](int b, int e) { upd(parTree, b * 21, e * 21); }); }); }
}
