/*
 * branchless_bench.c — Reproducible ISO C17 Artifact for ZND-09
 * "Branchless vs. Branch-Predicted Code in ISO C17: Empirical Class-C
 *  Entropy Crossover Curves Across Modern x86-64 Predictors"
 *
 * Author:  R. Morbeck (Merun Labs, Brasilia, DF, Brazil)
 * ORCID:   0009-0009-8291-4263
 * License: MIT
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#define _CRT_SECURE_NO_WARNINGS

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
#else
  #include <pthread.h>
  #include <sched.h>
  #include <time.h>
#endif

#if defined(_MSC_VER)
  #define NOINLINE __declspec(noinline)
#else
  #define NOINLINE __attribute__((noinline))
#endif

static volatile uint64_t g_sink = 0;

/* --- Portable Timer + Core-2 Pinning --- */
#ifdef _WIN32
static double g_qpc_ns = 0.0;
static void timer_init(void) {
    LARGE_INTEGER f; QueryPerformanceFrequency(&f);
    g_qpc_ns = 1e9 / (double)f.QuadPart;
}
static inline double now_ns(void) {
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return (double)c.QuadPart * g_qpc_ns;
}
static int pin_core2(void) {
    DWORD_PTR pm = 0, sm = 0;
    if (GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm) && (pm & ((DWORD_PTR)1u << 2)))
        return SetThreadAffinityMask(GetCurrentThread(), (DWORD_PTR)1u << 2) != 0 ? 2 : -1;
    return SetThreadAffinityMask(GetCurrentThread(), (DWORD_PTR)1u) != 0 ? 0 : -1;
}
#else
static void timer_init(void) {}
static inline double now_ns(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}
static int pin_core2(void) {
    cpu_set_t s; CPU_ZERO(&s); CPU_SET(2, &s);
    if (pthread_setaffinity_np(pthread_self(), sizeof(s), &s) == 0) return 2;
    CPU_ZERO(&s); CPU_SET(0, &s);
    return pthread_setaffinity_np(pthread_self(), sizeof(s), &s) == 0 ? 0 : -1;
}
#endif

/* --- Non-Parametric Stats --- */
static int cmp_dbl(const void *a, const void *b) {
    double da = *(const double *)a, db = *(const double *)b;
    return (da > db) - (da < db);
}
static double pct_sorted(const double *s, size_t n, double p) {
    double idx = p * (double)(n - 1u);
    size_t lo = (size_t)idx, hi = (lo + 1u < n) ? lo + 1u : lo;
    double frac = idx - (double)lo;
    return s[lo] * (1.0 - frac) + s[hi] * frac;
}
static uint64_t splitmix64(uint64_t *st) {
    uint64_t z = (*st += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
static void boot_ci95(const double *vals, size_t n, double *lo, double *hi) {
    enum { B = 4000 };
    static double meds[B];
    double tmp[64];
    uint64_t rng = 0x243f6a8885a308d3ULL;
    for (int b = 0; b < B; ++b) {
        for (size_t i = 0; i < n; ++i) tmp[i] = vals[splitmix64(&rng) % n];
        qsort(tmp, n, sizeof(double), cmp_dbl);
        meds[b] = pct_sorted(tmp, n, 0.50);
    }
    qsort(meds, B, sizeof(double), cmp_dbl);
    *lo = pct_sorted(meds, B, 0.025);
    *hi = pct_sorted(meds, B, 0.975);
}
static double exact_wilcoxon_p(const double *ratios, size_t n) {
    double d[32], ranks[32], absd[32];
    for (size_t i = 0; i < n; ++i) {
        d[i] = log(ratios[i] > 1e-12 ? ratios[i] : 1e-12);
        absd[i] = fabs(d[i]);
    }
    for (size_t i = 0; i < n; ++i) {
        int lt = 0, eq = 0;
        for (size_t j = 0; j < n; ++j) {
            if (absd[j] < absd[i]) lt++;
            else if (absd[j] == absd[i]) eq++;
        }
        ranks[i] = (double)lt + 0.5 * (double)(eq + 1);
    }
    double w_obs = 0.0, w_tot = 0.0;
    for (size_t i = 0; i < n; ++i) { w_tot += ranks[i]; if (d[i] > 0.0) w_obs += ranks[i]; }
    double t_obs = fabs(w_obs - 0.5 * w_tot);
    uint32_t total = 1u << (unsigned)n, ge = 0;
    for (uint32_t m = 0; m < total; ++m) {
        double wp = 0.0;
        for (size_t i = 0; i < n; ++i) if ((m >> i) & 1u) wp += ranks[i];
        if (fabs(wp - 0.5 * w_tot) >= t_obs - 1e-12) ge++;
    }
    return (double)ge / (double)total;
}
static double cliffs_delta(const double *a, const double *b, size_t n) {
    int64_t gt = 0, lt = 0;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) {
            if (a[i] > b[j]) gt++;
            else if (a[i] < b[j]) lt++;
        }
    return (double)(gt - lt) / (double)(n * n);
}

#define ARR_N 65536u
static uint32_t g_u32[ARR_N];
static int32_t  g_i32[ARR_N];
static uint32_t g_out_a[ARR_N], g_out_b[ARR_N];

/* Workload 1: Conditional Sum (data-dependent branch forced via opaque side-work) */
NOINLINE uint64_t filter_sum_branchy(const uint32_t *a, size_t n, uint32_t thresh) {
    uint64_t acc = 0, cnt = 0;
    for (size_t i = 0; i < n; ++i) {
        uint32_t v = a[i];
        if (v >= thresh) {
            /* Dual accumulator update prevents compiler from collapsing to single cmov */
            acc += (uint64_t)v * 3u + 1u;
            cnt++;
        }
    }
    return acc ^ (cnt << 32);
}

NOINLINE uint64_t filter_sum_branchless(const uint32_t *a, size_t n, uint32_t thresh) {
    uint64_t acc = 0, cnt = 0;
    for (size_t i = 0; i < n; ++i) {
        uint32_t v = a[i];
        uint64_t take = (uint64_t)(v >= thresh);
        uint64_t mask = 0ULL - take;
        acc += (((uint64_t)v * 3u + 1u) & mask);
        cnt += take;
    }
    return acc ^ (cnt << 32);
}

/* Workload 2: Signed-to-Unsigned ZigZag + Saturating Clamp */
NOINLINE uint64_t zigzag_clamp_branchy(const int32_t *in, uint32_t *out, size_t n, int32_t lo, int32_t hi) {
    uint64_t h = 0;
    for (size_t i = 0; i < n; ++i) {
        int32_t v = in[i];
        if (v < lo) v = lo;
        else if (v > hi) v = hi;
        uint32_t zz;
        if (v < 0) zz = ((uint32_t)(-(int64_t)v) << 1) - 1u;
        else zz = ((uint32_t)v) << 1;
        out[i] = zz;
        h += zz;
    }
    return h;
}

NOINLINE uint64_t zigzag_clamp_branchless(const int32_t *in, uint32_t *out, size_t n, int32_t lo, int32_t hi) {
    uint64_t h = 0;
    for (size_t i = 0; i < n; ++i) {
        int32_t v = in[i];
        int32_t dlo = v - lo;
        v = lo + (dlo & ~(dlo >> 31)); /* if v < lo -> lo (safe for range <= 1e8) */
        int32_t dhi = hi - v;
        v = hi - (dhi & ~(dhi >> 31)); /* if v > hi -> hi */
        uint32_t uv = (uint32_t)v;
        uint32_t zz = (uv << 1) ^ (uint32_t)(v >> 31);
        out[i] = zz;
        h += zz;
    }
    return h;
}

static void fill_prob(uint32_t pct_taken, int sorted_mode) {
    uint64_t st = 0x517cc1b727220a95ULL ^ ((uint64_t)pct_taken << 16);
    uint32_t cutoff = (uint32_t)((pct_taken * 1000u) / 100u); /* threshold = 1000 - cutoff */
    (void)cutoff;
    for (size_t i = 0; i < ARR_N; ++i) {
        uint32_t r = (uint32_t)(splitmix64(&st) % 1000u);
        g_u32[i] = r;
    }
    if (sorted_mode) {
        /* Sort ascending so branch predictor sees at most 1 transition in 65,536 iterations */
        size_t n_lo = (ARR_N * (100u - pct_taken)) / 100u;
        for (size_t i = 0; i < ARR_N; ++i) g_u32[i] = (i < n_lo) ? 100u : 900u;
    }
}

static void run_filter_case(const char *tag, uint32_t pct_taken, int sorted_mode) {
    fill_prob(pct_taken, sorted_mode);
    uint32_t thresh = (pct_taken == 0u) ? 1001u : (pct_taken == 100u ? 0u : (1000u - pct_taken * 10u));
    if (sorted_mode) thresh = 500u;

    uint64_t pa = filter_sum_branchy(g_u32, ARR_N, thresh);
    uint64_t pb = filter_sum_branchless(g_u32, ARR_N, thresh);
    if (pa != pb) {
        fprintf(stderr, "PARITY FAIL %s: %llu != %llu\n", tag, (unsigned long long)pa, (unsigned long long)pb);
        exit(2);
    }

    enum { R = 15, BATCH = 6 };
    double ta[R], tb[R], rat[R];
    for (int w = 0; w < 3; ++w) {
        g_sink ^= filter_sum_branchy(g_u32, ARR_N, thresh);
        g_sink ^= filter_sum_branchless(g_u32, ARR_N, thresh);
    }
    for (int r = 0; r < R; ++r) {
        double t0 = now_ns();
        for (int b = 0; b < BATCH; ++b) g_sink ^= filter_sum_branchy(g_u32, ARR_N, thresh);
        double t1 = now_ns();
        for (int b = 0; b < BATCH; ++b) g_sink ^= filter_sum_branchless(g_u32, ARR_N, thresh);
        double t2 = now_ns();
        for (int b = 0; b < BATCH; ++b) g_sink ^= filter_sum_branchless(g_u32, ARR_N, thresh);
        double t3 = now_ns();
        for (int b = 0; b < BATCH; ++b) g_sink ^= filter_sum_branchy(g_u32, ARR_N, thresh);
        double t4 = now_ns();
        ta[r] = ((t1 - t0) + (t4 - t3)) / (2.0 * BATCH);
        tb[r] = ((t2 - t1) + (t3 - t2)) / (2.0 * BATCH);
        rat[r] = ta[r] / tb[r];
    }
    double sa[R], sb[R], sr[R];
    memcpy(sa, ta, sizeof(ta)); memcpy(sb, tb, sizeof(tb)); memcpy(sr, rat, sizeof(rat));
    qsort(sa, R, sizeof(double), cmp_dbl);
    qsort(sb, R, sizeof(double), cmp_dbl);
    qsort(sr, R, sizeof(double), cmp_dbl);
    double med_a = pct_sorted(sa, R, 0.50), med_b = pct_sorted(sb, R, 0.50), med_r = pct_sorted(sr, R, 0.50);
    double riqr = 100.0 * (pct_sorted(sr, R, 0.75) - pct_sorted(sr, R, 0.25)) / med_r;
    double lo = 0.0, hi = 0.0; boot_ci95(rat, R, &lo, &hi);
    double pval = exact_wilcoxon_p(rat, R);
    double cd = cliffs_delta(ta, tb, R);
    printf("FILTER %-14s | br=%7.2f us | bl=%7.2f us | speedup=%6.3fx [%6.3f, %6.3f] | rIQR=%5.2f%% | p=%.2e | d=%+.2f | %s\n",
           tag, med_a / 1000.0, med_b / 1000.0, med_r, lo, hi, riqr, pval, cd, riqr <= 5.0 ? "PASS" : "NOISY");
}

static void run_zigzag_case(const char *tag, int random_mode) {
    uint64_t st = 0xabcdef0123456789ULL ^ (uint64_t)random_mode;
    for (size_t i = 0; i < ARR_N; ++i) {
        if (random_mode) g_i32[i] = (int32_t)(splitmix64(&st) % 400001u) - 200000;
        else g_i32[i] = (int32_t)(i & 1023u); /* strictly positive, within clamp bounds */
    }
    uint64_t pa = zigzag_clamp_branchy(g_i32, g_out_a, ARR_N, -100000, 100000);
    uint64_t pb = zigzag_clamp_branchless(g_i32, g_out_b, ARR_N, -100000, 100000);
    if (pa != pb || memcmp(g_out_a, g_out_b, sizeof(g_out_a)) != 0) {
        fprintf(stderr, "ZIGZAG PARITY FAIL %s\n", tag);
        exit(2);
    }
    enum { R = 15, BATCH = 6 };
    double ta[R], tb[R], rat[R];
    for (int w = 0; w < 3; ++w) {
        g_sink ^= zigzag_clamp_branchy(g_i32, g_out_a, ARR_N, -100000, 100000);
        g_sink ^= zigzag_clamp_branchless(g_i32, g_out_b, ARR_N, -100000, 100000);
    }
    for (int r = 0; r < R; ++r) {
        double t0 = now_ns();
        for (int b = 0; b < BATCH; ++b) g_sink ^= zigzag_clamp_branchy(g_i32, g_out_a, ARR_N, -100000, 100000);
        double t1 = now_ns();
        for (int b = 0; b < BATCH; ++b) g_sink ^= zigzag_clamp_branchless(g_i32, g_out_b, ARR_N, -100000, 100000);
        double t2 = now_ns();
        for (int b = 0; b < BATCH; ++b) g_sink ^= zigzag_clamp_branchless(g_i32, g_out_b, ARR_N, -100000, 100000);
        double t3 = now_ns();
        for (int b = 0; b < BATCH; ++b) g_sink ^= zigzag_clamp_branchy(g_i32, g_out_a, ARR_N, -100000, 100000);
        double t4 = now_ns();
        ta[r] = ((t1 - t0) + (t4 - t3)) / (2.0 * BATCH);
        tb[r] = ((t2 - t1) + (t3 - t2)) / (2.0 * BATCH);
        rat[r] = ta[r] / tb[r];
    }
    double sa[R], sb[R], sr[R];
    memcpy(sa, ta, sizeof(ta)); memcpy(sb, tb, sizeof(tb)); memcpy(sr, rat, sizeof(rat));
    qsort(sa, R, sizeof(double), cmp_dbl);
    qsort(sb, R, sizeof(double), cmp_dbl);
    qsort(sr, R, sizeof(double), cmp_dbl);
    double med_a = pct_sorted(sa, R, 0.50), med_b = pct_sorted(sb, R, 0.50), med_r = pct_sorted(sr, R, 0.50);
    double riqr = 100.0 * (pct_sorted(sr, R, 0.75) - pct_sorted(sr, R, 0.25)) / med_r;
    double lo = 0.0, hi = 0.0; boot_ci95(rat, R, &lo, &hi);
    double pval = exact_wilcoxon_p(rat, R);
    double cd = cliffs_delta(ta, tb, R);
    printf("ZIGZAG %-14s | br=%7.2f us | bl=%7.2f us | speedup=%6.3fx [%6.3f, %6.3f] | rIQR=%5.2f%% | p=%.2e | d=%+.2f | %s\n",
           tag, med_a / 1000.0, med_b / 1000.0, med_r, lo, hi, riqr, pval, cd, riqr <= 5.0 ? "PASS" : "NOISY");
}

int main(void) {
    timer_init();
    int core = pin_core2();
    printf("BRANCHLESS_CROSSOVER v1.1 | pinned_core=%d | N=%u | rounds=15\n", core, (unsigned)ARR_N);

    const uint32_t probs[] = { 0, 1, 5, 10, 25, 50, 75, 90, 99, 100 };
    for (size_t i = 0; i < sizeof(probs) / sizeof(probs[0]); ++i) {
        char lbl[24];
        snprintf(lbl, sizeof(lbl), "rand_p=%u%%", probs[i]);
        run_filter_case(lbl, probs[i], 0);
    }
    run_filter_case("sorted_p=50%", 50u, 1);
    run_zigzag_case("predictable", 0);
    run_zigzag_case("random_50%",  1);
    printf("PARITY_ALL_OK | SINK=0x%016llx\n", (unsigned long long)g_sink);
    return 0;
}
