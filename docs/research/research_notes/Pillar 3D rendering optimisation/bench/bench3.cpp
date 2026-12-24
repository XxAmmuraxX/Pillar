// Scratch micro-benchmark: transform hierarchy, culling, sorting, lookups.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <immintrin.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <numeric>
#include <random>
#include <unordered_map>
#include <vector>
#ifdef GLMSIMD
#define GLM_FORCE_INTRINSICS
#define GLM_FORCE_DEFAULT_ALIGNED_GENTYPES
#endif
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <entt/entt.hpp>

static double freqMs;
static double nowMs() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart * freqMs; }
static volatile float g_sinkF; static volatile uint64_t g_sinkU;

struct R { double med, mn; };
template <class F, class P> R run(P&& prep, F&& f, int reps = 60) {
    std::vector<double> v;
    for (int i = 0; i < 5; i++) { prep(); f(); }
    for (int i = 0; i < reps; i++) { prep(); double a = nowMs(); f(); v.push_back(nowMs() - a); }
    std::sort(v.begin(), v.end());
    return { v[v.size() / 2], v[0] };
}
static void rep(const char* name, int n, R r) {
    printf("%-58s N=%-7d med %9.4f ms  min %9.4f ms  %8.2f ns/item\n", name, n, r.med, r.mn, r.med * 1e6 / n);
    fflush(stdout);
}
auto nop = [] {};

// ---------- hierarchy ----------
struct LocalTRS { glm::vec3 p; glm::quat q; glm::vec3 s; };
struct World { glm::mat4 m; };
struct Hier { entt::entity parent{ entt::null }, first{ entt::null }, next{ entt::null }; uint32_t depth = 0; };
struct Uuid { uint64_t id; };
struct HierUuid { uint64_t parent = 0; };

static glm::mat4 trs(const LocalTRS& l) {
    glm::mat3 r = glm::mat3_cast(l.q);
    return glm::mat4(glm::vec4(r[0] * l.s.x, 0), glm::vec4(r[1] * l.s.y, 0), glm::vec4(r[2] * l.s.z, 0), glm::vec4(l.p, 1));
}
// 3 rows of 4 floats (row-major affine). SSE.
struct alignas(16) Aff { __m128 r[3]; };
static inline Aff affMul(const Aff& a, const Aff& b) {
    Aff o; const __m128 mask = _mm_castsi128_ps(_mm_set_epi32(-1, 0, 0, 0));
    for (int i = 0; i < 3; i++) {
        __m128 x = _mm_shuffle_ps(a.r[i], a.r[i], 0x00), y = _mm_shuffle_ps(a.r[i], a.r[i], 0x55), z = _mm_shuffle_ps(a.r[i], a.r[i], 0xAA);
        o.r[i] = _mm_add_ps(_mm_add_ps(_mm_mul_ps(x, b.r[0]), _mm_mul_ps(y, b.r[1])), _mm_add_ps(_mm_mul_ps(z, b.r[2]), _mm_and_ps(a.r[i], mask)));
    }
    return o;
}
static inline Aff affTrs(const LocalTRS& l) {
    float x = l.q.x, y = l.q.y, z = l.q.z, w = l.q.w;
    float sx = l.s.x, sy = l.s.y, sz = l.s.z;
    Aff o;
    o.r[0] = _mm_setr_ps((1 - 2 * (y * y + z * z)) * sx, 2 * (x * y - w * z) * sy, 2 * (x * z + w * y) * sz, l.p.x);
    o.r[1] = _mm_setr_ps(2 * (x * y + w * z) * sx, (1 - 2 * (x * x + z * z)) * sy, 2 * (y * z - w * x) * sz, l.p.y);
    o.r[2] = _mm_setr_ps(2 * (x * z - w * y) * sx, 2 * (y * z + w * x) * sy, (1 - 2 * (x * x + y * y)) * sz, l.p.z);
    return o;
}

static void hierarchy(int N) {
    std::mt19937 rng(1); std::uniform_real_distribution<float> U(-1, 1);
    // trees of 21 nodes: 1 root, 4 children, each 4 children (depth 0..2) => glTF-like small models
    const int T = 21; int trees = N / T; N = trees * T;
    entt::registry reg;
    std::vector<int> order(N); std::iota(order.begin(), order.end(), 0);
    std::shuffle(order.begin(), order.end(), rng); // creation order is unrelated to hierarchy
    std::vector<entt::entity> ent(N);
    for (int i : order) ent[i] = reg.create();
    std::unordered_map<uint64_t, entt::entity> umap; umap.reserve(N);
    std::mt19937_64 r64(7); std::vector<uint64_t> ids(N); for (auto& x : ids) x = r64() | 1;
    auto parentOf = [&](int i) { int t = i / T, k = i % T; return k == 0 ? -1 : (k <= 4 ? t * T : t * T + 1 + (k - 5) / 4); };
    for (int i : order) {
        LocalTRS l; l.p = { U(rng) * 5, U(rng) * 5, U(rng) * 5 }; l.q = glm::normalize(glm::quat(U(rng) + 1.5f, U(rng), U(rng), U(rng))); l.s = { 1, 1, 1 };
        reg.emplace<LocalTRS>(ent[i], l); reg.emplace<World>(ent[i], World{ glm::mat4(1) });
        reg.emplace<Uuid>(ent[i], ids[i]); umap[ids[i]] = ent[i];
        int p = parentOf(i); Hier h; if (p >= 0) { h.parent = ent[p]; h.depth = (i % T) <= 4 ? 1 : 2; }
        reg.emplace<Hier>(ent[i], h); reg.emplace<HierUuid>(ent[i], HierUuid{ p >= 0 ? ids[p] : 0 });
    }
    for (int i = N - 1; i >= 0; i--) { int p = parentOf(i); if (p >= 0) { auto& ph = reg.get<Hier>(ent[p]); reg.get<Hier>(ent[i]).next = ph.first; ph.first = ent[i]; } }

    printf("\n== hierarchy: trees of 21 nodes, depth 3, creation order shuffled, sizeof(LocalTRS)=%zu sizeof(vec3)=%zu\n", sizeof(LocalTRS), sizeof(glm::vec3));
    if (N <= 3000) {
        auto find = [&](uint64_t id) { auto v = reg.view<Uuid>(); for (auto e : v) if (v.get<Uuid>(e).id == id) return e; return entt::entity(entt::null); };
        rep("A linear-scan UUID lookup, walk to root per entity", N, run(nop, [&] {
            auto v = reg.view<LocalTRS, HierUuid, World>();
            for (auto [e, l, h, w] : v.each()) { glm::mat4 m = trs(l); uint64_t p = h.parent; while (p) { auto pe = find(p); m = trs(reg.get<LocalTRS>(pe)) * m; p = reg.get<HierUuid>(pe).parent; } w.m = m; } }, 11));
    }
    rep("B hash-map UUID lookup, walk to root per entity", N, run(nop, [&] {
        auto v = reg.view<LocalTRS, HierUuid, World>();
        for (auto [e, l, h, w] : v.each()) { glm::mat4 m = trs(l); uint64_t p = h.parent; while (p) { auto pe = umap.find(p)->second; m = trs(reg.get<LocalTRS>(pe)) * m; p = reg.get<HierUuid>(pe).parent; } w.m = m; } }));
    rep("C entity-handle parent, walk to root per entity", N, run(nop, [&] {
        auto v = reg.view<LocalTRS, Hier, World>();
        for (auto [e, l, h, w] : v.each()) { glm::mat4 m = trs(l); auto p = h.parent; while (p != entt::null) { m = trs(reg.get<LocalTRS>(p)) * m; p = reg.get<Hier>(p).parent; } w.m = m; } }));
    {
        std::function<void(entt::entity, const glm::mat4&)> dummy;
        struct Rec { entt::registry& r; void go(entt::entity e, const glm::mat4& pw) { auto [l, h, w] = r.get<LocalTRS, Hier, World>(e); w.m = pw * trs(l); for (auto c = h.first; c != entt::null; c = r.get<Hier>(c).next) go(c, w.m); } };
        rep("D recursion from roots via child links (registry.get)", N, run(nop, [&] {
            Rec rc{ reg }; auto v = reg.view<Hier>(); glm::mat4 I(1); for (auto e : v) if (v.get<Hier>(e).parent == entt::null) rc.go(e, I); }));
    }
    // sort pools by depth
    double a = nowMs();
    reg.sort<Hier>([](const Hier& x, const Hier& y) { return x.depth < y.depth; });
    double b = nowMs();
    reg.sort<LocalTRS, Hier>(); reg.sort<World, Hier>();
    double c = nowMs();
    printf("   one-off: registry.sort<Hier>(depth) %.3f ms, sort_as two more pools %.3f ms\n", b - a, c - b);
    auto fnE = [&] {
        auto v = reg.view<Hier, LocalTRS, World>(); v.use<Hier>();
        auto& ws = reg.storage<World>();
        for (auto [e, h, l, w] : v.each()) { glm::mat4 m = trs(l); w.m = h.parent == entt::null ? m : ws.get(h.parent).m * m; } };
    rep("E EnTT pools sorted by depth, single linear pass", N, run(nop, fnE));
    rep("E2 same after re-sorting an already sorted pool (sort cost)", N, run(nop, [&] { reg.sort<Hier>([](const Hier& x, const Hier& y) { return x.depth < y.depth; }, entt::insertion_sort{}); }));

    // flat arrays, breadth-first
    std::vector<int> flat(N), inv(N); std::iota(flat.begin(), flat.end(), 0);
    auto depthOf = [&](int i) { int k = i % T; return k == 0 ? 0 : (k <= 4 ? 1 : 2); };
    std::stable_sort(flat.begin(), flat.end(), [&](int x, int y) { return depthOf(x) < depthOf(y); });
    for (int i = 0; i < N; i++) inv[flat[i]] = i;
    std::vector<int> par(N); std::vector<LocalTRS> loc(N); std::vector<World> wor(N);
    std::vector<Aff> wa(N);
    for (int i = 0; i < N; i++) { int p = parentOf(flat[i]); par[i] = p < 0 ? -1 : inv[p]; loc[i] = reg.get<LocalTRS>(ent[flat[i]]); }
    rep("F flat depth-ordered arrays, glm mat4, recompute all", N, run(nop, [&] {
        for (int i = 0; i < N; i++) { glm::mat4 m = trs(loc[i]); wor[i].m = par[i] < 0 ? m : wor[par[i]].m * m; } }));
    rep("G flat arrays, 3x4 affine + SSE, recompute all", N, run(nop, [&] {
        for (int i = 0; i < N; i++) { Aff m = affTrs(loc[i]); wa[i] = par[i] < 0 ? m : affMul(wa[par[i]], m); } }));
    std::vector<uint8_t> dirty(N), src(N);
    for (double frac : { 0.0, 0.01, 0.1, 0.5, 1.0 }) {
        std::fill(src.begin(), src.end(), 0); std::uniform_real_distribution<double> P(0, 1);
        for (int i = 0; i < N; i++) if (P(rng) < frac) src[i] = 1;
        size_t updated = 0;
        auto r = run([&] { std::memcpy(dirty.data(), src.data(), N); }, [&] {
            size_t u = 0;
            for (int i = 0; i < N; i++) { int p = par[i]; uint8_t d = dirty[i] | (p < 0 ? 0 : dirty[p]); dirty[i] = d; if (!d) continue; u++; Aff m = affTrs(loc[i]); wa[i] = p < 0 ? m : affMul(wa[p], m); }
            updated = u; });
        char nm[128]; snprintf(nm, sizeof nm, "H flat+SSE+dirty byte, %.0f%% locals changed (%.0f%% updated)", frac * 100, 100.0 * updated / N);
        rep(nm, N, r);
    }
    // matrix copy cost: gather to a staging-like buffer
    std::vector<char> dst(size_t(N) * 64 + 64);
    rep("I memcpy all world matrices 64 B each (cached RAM)", N, run(nop, [&] { std::memcpy(dst.data(), wor.data(), size_t(N) * 64); g_sinkU = dst[5]; }));
    rep("I2 memcpy all world matrices 48 B each (cached RAM)", N, run(nop, [&] { std::memcpy(dst.data(), wa.data(), size_t(N) * 48); g_sinkU = dst[5]; }));
    // lookups
    std::vector<int> look(N); std::iota(look.begin(), look.end(), 0); std::shuffle(look.begin(), look.end(), rng);
    rep("L1 random lookup: unordered_map<uuid,entity>", N, run(nop, [&] { uint64_t s = 0; for (int i : look) s += (uint64_t)entt::to_integral(umap.find(ids[i])->second); g_sinkU = s; }));
    rep("L2 random lookup: registry.get<LocalTRS>(entity)", N, run(nop, [&] { float s = 0; for (int i : look) s += reg.get<LocalTRS>(ent[i]).p.x; g_sinkF = s; }));
    rep("L3 random lookup: flat array index", N, run(nop, [&] { float s = 0; for (int i : look) s += loc[i].p.x; g_sinkF = s; }));
}

// ---------- ECS iteration ----------
struct Big { float pad0[3]; glm::vec3 p; float pad[44]; }; // 200 B
struct Pos { glm::vec3 p; };
struct Vel { glm::vec3 v; };
struct PosG { glm::vec3 p; };
struct VelG { glm::vec3 v; };
static void ecs(int N) {
    std::mt19937 rng(2); entt::registry reg; std::vector<entt::entity> e(N); for (auto& x : e) x = reg.create();
    std::vector<int> o(N); std::iota(o.begin(), o.end(), 0);
    std::shuffle(o.begin(), o.end(), rng); for (int i : o) { reg.emplace<Pos>(e[i], Pos{ { 1, 2, 3 } }); reg.emplace<Big>(e[i]); }
    auto grp = reg.group<PosG, VelG>();
    std::shuffle(o.begin(), o.end(), rng); for (int i : o) reg.emplace<PosG>(e[i], PosG{ { 1, 2, 3 } });
    std::shuffle(o.begin(), o.end(), rng); for (int i : o) { reg.emplace<Vel>(e[i], Vel{ { .1f, .2f, .3f } }); reg.emplace<VelG>(e[i], VelG{ { .1f, .2f, .3f } }); }
    printf("\n== ECS iteration (EnTT %s), pools filled in different random orders\n", ENTT_VERSION);
    rep("view<Pos,Vel> two unsorted pools", N, run(nop, [&] { for (auto [x, p, v] : reg.view<Pos, Vel>().each()) p.p += v.v * 0.016f; }));
    reg.sort<Pos, Vel>();
    rep("view<Pos,Vel> after sort<Pos,Vel>", N, run(nop, [&] { for (auto [x, p, v] : reg.view<Pos, Vel>().each()) p.p += v.v * 0.016f; }));
    rep("owning group<Pos,Vel>", N, run(nop, [&] { for (auto [x, p, v] : grp.each()) p.p += v.v * 0.016f; }));
    rep("single view, 12 B component", N, run(nop, [&] { float s = 0; for (auto [x, p] : reg.view<Pos>().each()) s += p.p.x; g_sinkF = s; }));
    rep("single view, same field inside a 200 B component", N, run(nop, [&] { float s = 0; for (auto [x, p] : reg.view<Big>().each()) s += p.p.x; g_sinkF = s; }));
    std::vector<glm::vec3> pv(N, { 1, 2, 3 }), vv(N, { .1f, .2f, .3f });
    rep("plain arrays, same work", N, run(nop, [&] { for (int i = 0; i < N; i++) pv[i] += vv[i] * 0.016f; g_sinkF = pv[N / 2].x; }));
}

// ---------- culling ----------
struct AABBc { glm::vec3 c; glm::vec3 e; };
struct Soa { std::vector<float> cx, cy, cz, ex, ey, ez; void resize(size_t n) { for (auto* v : { &cx, &cy, &cz, &ex, &ey, &ez }) v->resize((n + 15) & ~size_t(7)); } };
struct Planes { float a[6], b[6], c[6], d[6]; };
static Planes extract(const glm::mat4& m) { // rows; z in [0,1]
    auto row = [&](int i) { return glm::vec4(m[0][i], m[1][i], m[2][i], m[3][i]); };
    glm::vec4 p[6] = { row(3) + row(0), row(3) - row(0), row(3) + row(1), row(3) - row(1), row(2), row(3) - row(2) };
    Planes o; for (int i = 0; i < 6; i++) { float l = glm::length(glm::vec3(p[i])); o.a[i] = p[i].x / l; o.b[i] = p[i].y / l; o.c[i] = p[i].z / l; o.d[i] = p[i].w / l; } return o;
}
static int cullSSE(const Soa& s, int b, int e, const Planes& P, uint32_t* out, int k) {
    __m128 A[6], B[6], C[6], D[6], aA[6], aB[6], aC[6]; const __m128 sg = _mm_set1_ps(-0.f);
    for (int p = 0; p < 6; p++) { A[p] = _mm_set1_ps(P.a[p]); B[p] = _mm_set1_ps(P.b[p]); C[p] = _mm_set1_ps(P.c[p]); D[p] = _mm_set1_ps(P.d[p]); aA[p] = _mm_andnot_ps(sg, A[p]); aB[p] = _mm_andnot_ps(sg, B[p]); aC[p] = _mm_andnot_ps(sg, C[p]); }
    for (int i = b; i < e; i += 4) {
        __m128 cx = _mm_loadu_ps(&s.cx[i]), cy = _mm_loadu_ps(&s.cy[i]), cz = _mm_loadu_ps(&s.cz[i]), ex = _mm_loadu_ps(&s.ex[i]), ey = _mm_loadu_ps(&s.ey[i]), ez = _mm_loadu_ps(&s.ez[i]);
        __m128 bad = _mm_setzero_ps();
        for (int p = 0; p < 6; p++) {
            __m128 d = _mm_add_ps(_mm_add_ps(_mm_mul_ps(cx, A[p]), _mm_mul_ps(cy, B[p])), _mm_add_ps(_mm_mul_ps(cz, C[p]), D[p]));
            __m128 r = _mm_add_ps(_mm_add_ps(_mm_mul_ps(ex, aA[p]), _mm_mul_ps(ey, aB[p])), _mm_mul_ps(ez, aC[p]));
            bad = _mm_or_ps(bad, _mm_add_ps(d, r)); }
        int m = ~_mm_movemask_ps(bad) & 15;
        for (int j = 0; j < 4; j++) { out[k] = i + j; k += (m >> j) & 1; }
    }
    return k;
}
#ifdef __AVX2__
static uint32_t g_lut[256][8];
static void initLut() { for (int m = 0; m < 256; m++) { int k = 0; for (int j = 0; j < 8; j++) if (m >> j & 1) g_lut[m][k++] = j; } }
static int cullAVX(const Soa& s, int b, int e, const Planes& P, uint32_t* out, int k) {
    __m256 A[6], B[6], C[6], D[6], aA[6], aB[6], aC[6]; const __m256 sg = _mm256_set1_ps(-0.f);
    for (int p = 0; p < 6; p++) { A[p] = _mm256_set1_ps(P.a[p]); B[p] = _mm256_set1_ps(P.b[p]); C[p] = _mm256_set1_ps(P.c[p]); D[p] = _mm256_set1_ps(P.d[p]); aA[p] = _mm256_andnot_ps(sg, A[p]); aB[p] = _mm256_andnot_ps(sg, B[p]); aC[p] = _mm256_andnot_ps(sg, C[p]); }
    for (int i = b; i < e; i += 8) {
        __m256 cx = _mm256_loadu_ps(&s.cx[i]), cy = _mm256_loadu_ps(&s.cy[i]), cz = _mm256_loadu_ps(&s.cz[i]), ex = _mm256_loadu_ps(&s.ex[i]), ey = _mm256_loadu_ps(&s.ey[i]), ez = _mm256_loadu_ps(&s.ez[i]);
        __m256 bad = _mm256_setzero_ps();
        for (int p = 0; p < 6; p++) {
            __m256 d = _mm256_fmadd_ps(cx, A[p], _mm256_fmadd_ps(cy, B[p], _mm256_fmadd_ps(cz, C[p], D[p])));
            d = _mm256_fmadd_ps(ex, aA[p], _mm256_fmadd_ps(ey, aB[p], _mm256_fmadd_ps(ez, aC[p], d)));
            bad = _mm256_or_ps(bad, d); }
        int m = ~_mm256_movemask_ps(bad) & 255;
        __m256i idx = _mm256_add_epi32(_mm256_loadu_si256((const __m256i*)g_lut[m]), _mm256_set1_epi32(i));
        _mm256_storeu_si256((__m256i*)(out + k), idx); k += (int)_mm_popcnt_u32(m);
    }
    return k;
}
#define CULLW cullAVX
#else
static void initLut() {}
#define CULLW cullSSE
#endif
struct Node { glm::vec3 c, e; int begin, end, left, right; };
struct Bvh {
    std::vector<Node> n; std::vector<int> idx; const std::vector<AABBc>* s; int leaf;
    int build(int b, int e) {
        glm::vec3 lo(1e30f), hi(-1e30f), cl(1e30f), ch(-1e30f);
        for (int i = b; i < e; i++) { auto& a = (*s)[idx[i]]; lo = glm::min(lo, a.c - a.e); hi = glm::max(hi, a.c + a.e); cl = glm::min(cl, a.c); ch = glm::max(ch, a.c); }
        int id = (int)n.size(); n.push_back({ (lo + hi) * .5f, (hi - lo) * .5f, b, e, -1, -1 });
        if (e - b <= leaf) return id;
        glm::vec3 d = ch - cl; int ax = d.x > d.y ? (d.x > d.z ? 0 : 2) : (d.y > d.z ? 1 : 2);
        int m = b + (((e - b) / 2 + 7) & ~7); if (m >= e) m = (b + e) / 2;
        std::nth_element(idx.begin() + b, idx.begin() + m, idx.begin() + e, [&](int x, int y) { return (*s)[x].c[ax] < (*s)[y].c[ax]; });
        int l = build(b, m), r = build(m, e); n[id].left = l; n[id].right = r; return id;
    }
};
static void culling(int N, float fovDeg, const char* tag) {
    std::mt19937 rng(3); float W = 500.f; std::uniform_real_distribution<float> X(-W, W), Y(-20, 20), S(.3f, 3.f);
    std::vector<AABBc> a(N); std::vector<glm::mat4> mats(N);
    for (int i = 0; i < N; i++) { a[i].c = { X(rng), Y(rng), X(rng) }; a[i].e = { S(rng), S(rng), S(rng) }; mats[i] = glm::translate(glm::mat4(1), a[i].c); }
    glm::mat4 vp = glm::perspectiveRH_ZO(glm::radians(fovDeg), 16.f / 9, .1f, 1000.f) * glm::lookAtRH(glm::vec3(0, 5, 0), glm::vec3(1, 4.9f, .3f), glm::vec3(0, 1, 0));
    Planes P = extract(vp); std::vector<uint32_t> out(N + 64); Soa s; s.resize(N);
    for (int i = 0; i < N; i++) { s.cx[i] = a[i].c.x; s.cy[i] = a[i].c.y; s.cz[i] = a[i].c.z; s.ex[i] = a[i].e.x; s.ey[i] = a[i].e.y; s.ez[i] = a[i].e.z; }
    int vis = 0;
    auto r0 = run(nop, [&] { int k = 0; for (int i = 0; i < N; i++) { glm::mat4 m = vp * mats[i]; int o[6] = {}; for (int j = 0; j < 8; j++) { glm::vec4 v = m * glm::vec4((j & 1 ? 1 : -1) * a[i].e.x, (j & 2 ? 1 : -1) * a[i].e.y, (j & 4 ? 1 : -1) * a[i].e.z, 1); o[0] += v.x < -v.w; o[1] += v.x > v.w; o[2] += v.y < -v.w; o[3] += v.y > v.w; o[4] += v.z < 0; o[5] += v.z > v.w; } bool in = true; for (int q : o) in &= q != 8; if (in) out[k++] = i; } vis = k; });
    printf("\n== culling %s: %d objects, %.1f%% visible\n", tag, N, 100.0 * vis / N);
    rep("naive: transform 8 corners per object (glm)", N, r0);
    rep("scalar AoS centre/extent, 6 planes, early-out", N, run(nop, [&] { int k = 0; for (int i = 0; i < N; i++) { bool in = true; for (int p = 0; p < 6 && in; p++) { float d = P.a[p] * a[i].c.x + P.b[p] * a[i].c.y + P.c[p] * a[i].c.z + P.d[p]; float r = fabsf(P.a[p]) * a[i].e.x + fabsf(P.b[p]) * a[i].e.y + fabsf(P.c[p]) * a[i].e.z; in = d + r >= 0; } if (in) out[k++] = i; } g_sinkU = k; }));
    int v1 = 0; rep("SoA SSE 4-wide brute force", N, run(nop, [&] { v1 = cullSSE(s, 0, N, P, out.data(), 0); g_sinkU = v1; }));
#ifdef __AVX2__
    rep("SoA AVX2+FMA 8-wide brute force", N, run(nop, [&] { g_sinkU = cullAVX(s, 0, N, P, out.data(), 0); }));
#endif
    for (int leaf : { 64 }) {
        Bvh b; b.s = &a; b.leaf = leaf; b.idx.resize(N); std::iota(b.idx.begin(), b.idx.end(), 0); double t0 = nowMs(); b.build(0, N); double t1 = nowMs();
        Soa q; q.resize(N); for (int i = 0; i < N; i++) { auto& o = a[b.idx[i]]; q.cx[i] = o.c.x; q.cy[i] = o.c.y; q.cz[i] = o.c.z; q.ex[i] = o.e.x; q.ey[i] = o.e.y; q.ez[i] = o.e.z; }
        int bv = 0;
        rep("BVH (median split, leaf<=64, SIMD leaves)", N, run(nop, [&] {
            int k = 0; int st[64], sp = 0; st[sp++] = 0;
            while (sp) { const Node& nd = b.n[st[--sp]]; bool outF = false, full = true; for (int p = 0; p < 6; p++) { float d = P.a[p] * nd.c.x + P.b[p] * nd.c.y + P.c[p] * nd.c.z + P.d[p]; float r = fabsf(P.a[p]) * nd.e.x + fabsf(P.b[p]) * nd.e.y + fabsf(P.c[p]) * nd.e.z; if (d + r < 0) { outF = true; break; } if (d - r < 0) full = false; }
                if (outF) continue; if (full) { for (int i = nd.begin; i < nd.end; i++) out[k++] = i; continue; }
                if (nd.left < 0) { int e2 = k; e2 = CULLW(q, nd.begin, nd.end, P, out.data(), k); while (e2 > k && (int)out[e2 - 1] >= nd.end) e2--; k = e2; continue; } st[sp++] = nd.right; st[sp++] = nd.left; }
            bv = k; g_sinkU = k; }));
        printf("   BVH build %.3f ms (%zu nodes); visible brute=%d bvh=%d naive=%d\n", t1 - t0, b.n.size(), v1, bv, vis);
    }
}

// ---------- sorting ----------
struct Draw { uint64_t key; uint32_t idx; uint32_t pad; };
static void radix(std::vector<Draw>& a, std::vector<Draw>& t) {
    size_t n = a.size(); static uint32_t h[8][256]; std::memset(h, 0, sizeof h);
    for (auto& d : a) for (int p = 0; p < 8; p++) h[p][(d.key >> (p * 8)) & 255]++;
    for (int p = 0; p < 8; p++) {
        if (h[p][(a[0].key >> (p * 8)) & 255] == n) continue;
        uint32_t s = 0; for (auto& c : h[p]) { uint32_t x = c; c = s; s += x; }
        for (auto& d : a) t[h[p][(d.key >> (p * 8)) & 255]++] = d; a.swap(t);
    }
}
static void sorting(int N) {
    std::mt19937_64 r(5); std::vector<Draw> base(N), a, t(N);
    for (int i = 0; i < N; i++) { uint64_t pipe = r() % 16, mat = r() % 512, mesh = r() % 1024, depth = r() & 0xFFFF; base[i] = { pipe << 48 | mat << 32 | mesh << 16 | depth, (uint32_t)i, 0 }; }
    printf("\n== sorting draws: 16-byte {64-bit key, index}; 16 pipelines, 512 materials, 1024 meshes, 16-bit depth\n");
    auto pr = [&] { a = base; };
    rep("std::sort", N, run(pr, [&] { std::sort(a.begin(), a.end(), [](auto& x, auto& y) { return x.key < y.key; }); }));
    rep("LSD radix 8-bit, skip constant bytes", N, run(pr, [&] { radix(a, t); }));
    auto sorted = base; std::sort(sorted.begin(), sorted.end(), [](auto& x, auto& y) { return x.key < y.key; });
    for (int i = 0; i < N / 100; i++) std::swap(sorted[r() % N], sorted[r() % N]);
    auto pr2 = [&] { a = sorted; };
    rep("std::sort, ~2% out of place (last frame's order)", N, run(pr2, [&] { std::sort(a.begin(), a.end(), [](auto& x, auto& y) { return x.key < y.key; }); }));
}

// ---------- ref counting ----------
struct Mesh { uint32_t id; uint32_t gen; float d[14]; };
static void refs(int N) {
    std::mt19937 r(9); std::vector<std::shared_ptr<Mesh>> pool(200); std::vector<Mesh> slots(200);
    for (uint32_t i = 0; i < 200; i++) { pool[i] = std::make_shared<Mesh>(Mesh{ i, 1, {} }); slots[i] = { i, 1, {} }; }
    std::vector<std::shared_ptr<Mesh>> comp(N); std::vector<uint32_t> h(N); for (int i = 0; i < N; i++) { int k = r() % 200; comp[i] = pool[k]; h[i] = k | (1u << 20); }
    printf("\n== resource reference per draw, 200 shared meshes, one thread\n");
    std::vector<std::shared_ptr<Mesh>> list(N); std::vector<const Mesh*> plist(N); std::vector<uint32_t> hlist(N);
    rep("copy shared_ptr into a draw list, then clear it", N, run(nop, [&] { for (int i = 0; i < N; i++) list[i] = comp[i]; uint32_t s = 0; for (int i = 0; i < N; i++) { s += list[i]->id; list[i].reset(); } g_sinkU = s; }));
    rep("copy raw pointer", N, run(nop, [&] { for (int i = 0; i < N; i++) plist[i] = comp[i].get(); uint32_t s = 0; for (int i = 0; i < N; i++) s += plist[i]->id; g_sinkU = s; }));
    rep("copy 32-bit handle, index + generation check", N, run(nop, [&] { for (int i = 0; i < N; i++) hlist[i] = h[i]; uint32_t s = 0; for (int i = 0; i < N; i++) { const Mesh& m = slots[hlist[i] & 0xFFFFF]; if (m.gen == hlist[i] >> 20) s += m.id; } g_sinkU = s; }));
}
static void allocs(int N) {
    printf("\n== per-frame allocation: N blocks of 64 bytes, allocate all then free all\n");
    std::vector<void*> p(N); std::vector<char> arena(size_t(N) * 64 + 64);
    rep("new/delete (Windows process heap)", N, run(nop, [&] { for (int i = 0; i < N; i++) { p[i] = ::operator new(64); *(int*)p[i] = i; } for (int i = 0; i < N; i++) ::operator delete(p[i]); }));
    rep("bump arena, reset once", N, run(nop, [&] { size_t o = 0; for (int i = 0; i < N; i++) { p[i] = arena.data() + o; o += 64; *(int*)p[i] = i; } g_sinkU = o; }));
    rep("std::vector<uint64_t> push_back, no reserve", N, run(nop, [&] { std::vector<uint64_t> v; for (int i = 0; i < N; i++) v.push_back(i); g_sinkU = v.back(); }));
    std::vector<uint64_t> keep; rep("std::vector<uint64_t> kept across frames, clear()", N, run(nop, [&] { keep.clear(); for (int i = 0; i < N; i++) keep.push_back(i); g_sinkU = keep.back(); }));
}

int main(int argc, char** argv) { int core = argc > 1 ? atoi(argv[1]) : 2;
    LARGE_INTEGER f; QueryPerformanceFrequency(&f); freqMs = 1000.0 / f.QuadPart;
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS); SetThreadAffinityMask(GetCurrentThread(), 1ull << core); initLut();
#ifdef __AVX2__
    printf("BUILD: MSVC %d AVX2%s\n", _MSC_VER,
#else
    printf("BUILD: MSVC %d SSE2%s\n", _MSC_VER,
#endif
#ifdef GLMSIMD
        " GLM aligned+intrinsics");
#else
        " GLM default (packed)");
#endif
    for (int n : { 2100, 10500, 105000 }) hierarchy(n);
    for (int n : { 10000, 100000 }) ecs(n);
    for (int n : { 1000, 10000, 100000, 1000000 }) { culling(n, 60, "wide view"); }
    culling(10000, 8, "narrow view"); culling(100000, 8, "narrow view");
    for (int n : { 1000, 10000, 100000 }) sorting(n);
    refs(10000); allocs(10000);
}
