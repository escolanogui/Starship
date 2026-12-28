// Checks of what the policy sees and is paid for. No training. Args: none.
#define STARSHIP_HEADLESS
#include "starship.h"
#include <omp.h>

static int fails;
static void verdict(const char* n, int ok, const char* fmt, double a, double b) {
    char s[128]; snprintf(s, sizeof s, fmt, a, b); fails += !ok;
    printf("%-44s %-46s %s\n", n, s, ok ? "ok" : "FAIL");
}
typedef struct { float o[OBS_SIZE], a[NUM_ATNS], r, d; } Io;
static void setup(Env* e, Io* io, unsigned seed, int task, float dr) {
    memset(e, 0, sizeof *e); memset(io, 0, sizeof *io); env_defaults(e);
    e->agents[0].observations = io->o; e->agents[0].actions = io->a; e->agents[0].rewards = &io->r; e->agents[0].terminals = &io->d;
    e->exam_frac = 1; e->dr = dr; e->forced_task = task; e->hold_steps = 1e9f;      // stop at the outcome instead of resetting
    e->rng = (seed + 500000u) * 2654435761u + 0x9E3779B9u;                          // not the seeds the autopilot was tuned on
}

// Pilots: the autopilot, and simple ones that must not be paid well
enum { P_AUTO, P_RANDOM, P_NOTHING, P_FULL, P_HOVER, P_JITTER, NUM_P };
static const char* PN[] = {"autopilot", "random", "never ignites", "full throttle", "hover until empty", "autopilot, slammed controls"};
static void pilot(Env* e, int p, float* a, unsigned* g) {
    for (int i = 0; i < 8; i++) a[i] = 0;
#define RND ((*g = *g * 1664525u + 1013904223u, (float)(*g >> 8) / 16777216.0f) * 2 - 1)
    if (p == P_RANDOM) for (int i = 0; i < 8; i++) a[i] = 1.4f * (RND + RND);       // roughly the untrained policy: std ~1.1
    if (p == P_FULL) { a[ACT_THROTTLE] = 1; a[ACT_ENGINES] = 1; }
    if (p == P_HOVER || p == P_JITTER) {
        autopilot(&e->ap, e->task, &e->v, &e->b, &e->t, &e->ct, 0.05f, a);
        float h = env_pin(e).y - e->t.y;
        if (p == P_HOVER && h < 40.0f && e->b.live) {   // hold height, never go in
            a[ACT_THROTTLE] = 2 * (e->b.mass * (S_G - 0.8f * e->b.vel.y + 0.1f * (30 - h)) / (e->b.live * e->v.thrust) - e->v.throttle_min) / (1 - e->v.throttle_min) - 1;
            a[ACT_ENGINES] = 0;
        }
        if (p == P_JITTER) { a[5] = RND > 0 ? 1 : -1; a[6] = RND > 0 ? 1 : -1; a[7] = RND > 0 ? 1 : -1; }
    }
}

typedef struct { int lit; double ret, prog, jerk, aim, hover, fast, end, q, d; int out, bad, big; float omax; double burn, off, lean, v67, load, s1, s2; int fail; float worst; } Res;
static Res fly(unsigned seed, int task, int p, float dr, double* osum) {
    Env e; Io io; setup(&e, &io, seed, task, dr); if (p == P_AUTO) e.scripted = 1;
    unsigned g = seed; Res r; memset(&r, 0, sizeof r); puf_reset(&e);
    while (e.outcome == OUT_FLYING) {
        for (int i = 0; i < OBS_SIZE; i++) { if (!isfinite(io.o[i])) r.bad++; if (fabsf(io.o[i]) > 3) r.big++; r.omax = fmaxf(r.omax, fabsf(io.o[i])); if (osum) osum[i] = fmax(osum[i], fabsf(io.o[i])); }
        if (p != P_AUTO) pilot(&e, p, io.a, &g);
        puf_step(&e); r.worst = fmaxf(r.worst, fabsf(io.r)); if (!isfinite(io.r)) r.bad++;
    }
    SVec d = sv_sub(env_pin(&e), sv(CATCH_X, e.t.y, 0));
    r.ret = e.ep_return; r.prog = e.ep_progress; r.jerk = e.ep_jerk; r.aim = e.ep_aim; r.hover = e.ep_hover; r.fast = e.ep_fast; r.end = e.ep_end; r.q = e.quality; r.out = e.outcome; r.d = sv_len(d); r.fail = e.b.failed != 0; r.lit = e.b.burned;
    r.burn = e.burn_time; r.off = e.offset100; r.lean = e.lean; r.v67 = e.speed67; r.load = e.q_load; r.s1 = e.first_step; r.s2 = e.last_step;
    return r;
}

#define N 1000
static Res R[NUM_P][2][N];
static double OM[2][OBS_SIZE];
static int byret(const void* a, const void* b) { double d = ((const Res*)a)->ret - ((const Res*)b)->ret; return (d > 0) - (d < 0); }

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    static const char* TN[] = {"booster", "ship"};
    {   // the ini holds the same settings as the table in starship.h
        FILE* f = fopen("config/starship.ini", "r"); char ln[256], k[64], sec[32] = ""; float v; int miss = 0, seen = 0; Env e; env_defaults(&e);
        while (f && fgets(ln, sizeof ln, f)) {
            if (sscanf(ln, "[%31[^]]]", sec) == 1) continue;
            if (strcmp(sec, "env") || sscanf(ln, " %63[a-z_0-9] = %f", k, &v) != 2) continue;
            int hit = 0;
#define X(name, def) if (!strcmp(k, #name)) { hit = 1; seen++; if (fabsf(e.name - v) > 1e-6f) { printf("  %s: ini %g, code %g\n", k, v, e.name); miss++; } }
            STARSHIP_CONFIG(X)
#undef X
            if (!hit) { printf("  unknown setting %s\n", k); miss++; }
        }
        if (f) fclose(f);
        int want = 0;
#define X(name, def) want++;
        STARSHIP_CONFIG(X)
#undef X
        verdict("ini matches the code", !miss && seen == want, "%.0f of %.0f settings", seen, want);
    }
    double w0 = omp_get_wtime(); bank_build(); printf("snapshot bank built in %.2f s\n", omp_get_wtime() - w0);

    // --- scripted flights through the policy's 20 Hz loop
    for (int di = 0; di < 3; di++) for (int t = 0; t < 2; t++) {
        float dr = di * 0.5f; static Res A[N]; int out[NUM_OUT] = {0}, nf = 0, cf = 0; double q = 0, b = 0, o = 0, l = 0, v = 0, ld = 0, s1 = 0, s2 = 0;
        #pragma omp parallel for schedule(dynamic) num_threads(8)
        for (int s = 0; s < N; s++) A[s] = fly(s, t, P_AUTO, dr, NULL);
        for (int s = 0; s < N; s++) { Res* r = &A[s]; out[r->out]++; nf += r->fail; cf += r->fail && r->out == OUT_CAUGHT; if (r->out == OUT_CAUGHT) { q += r->q; b += r->burn; o += r->off; l += r->lean; v += r->v67; ld += r->load; s1 += r->s1; s2 += r->s2; } }
        double c = fmax(out[1], 1);
        printf("autopilot dr %.1f %-7s caught %4d crashed %d tower %d overload %d lost %d | engine lost in %d, caught %d\n", dr, TN[t], out[1], out[2], out[3], out[4], out[5], nf, cf);
        printf("    quality %.2f, load %.2f g, burn %.1f s, steps at %.1f..%.1f s, offset at 100 m %.0f m, lean %.1f deg, %.1f m/s at 67 m\n", q / c, ld / c, b / c, s1 / c, s2 / c, o / c, l / c, v / c);
    }

    // --- who gets paid what
    for (int p = 0; p < NUM_P; p++) for (int t = 0; t < 2; t++) {
        #pragma omp parallel for schedule(dynamic) num_threads(8)
        for (int s = 0; s < N; s++) R[p][t][s] = fly(s, t, p, p == P_RANDOM ? 1.0f : 0.5f, NULL);
    }
    printf("\n%-28s %-8s %6s %8s %8s %8s %8s %8s %8s\n", "pilot (dr 0.5, random dr 1)", "", "caught", "return", "progress", "jerk", "aim", "end", "best");
    double lo_catch = 9, hi_miss = -9; int bad = 0; float worst = 0, omax = 0, jmax = 0, amax = 0, hmax = 0, fmax_ = 0; long big = 0;
    for (int p = 0; p < NUM_P; p++) for (int t = 0; t < 2; t++) {
        double m[6] = {0}; int c = 0; qsort(R[p][t], N, sizeof(Res), byret);
        for (int s = 0; s < N; s++) { Res* r = &R[p][t][s]; m[0] += r->ret; m[1] += r->prog; m[2] += r->jerk; m[3] += r->aim; m[4] += r->end; c += r->out == 1;
            if (r->out == 1) lo_catch = fmin(lo_catch, r->ret); else hi_miss = fmax(hi_miss, r->ret);
            bad += r->bad; big += r->big; worst = fmaxf(worst, r->worst); omax = fmaxf(omax, r->omax); jmax = fmaxf(jmax, -r->jerk); amax = fmaxf(amax, -r->aim); hmax = fmaxf(hmax, -r->hover); fmax_ = fmaxf(fmax_, -r->fast); }
        printf("%-28s %-8s %6d %8.3f %8.3f %8.3f %8.3f %8.3f %8.3f\n", PN[p], TN[t], c, m[0] / N, m[1] / N, m[2] / N, m[3] / N, m[4] / N, R[p][t][N - 1].ret);
    }
    puts("");
    verdict("every catch beats every failure", lo_catch > hi_miss, "worst catch %.3f, best failure %.3f", lo_catch, hi_miss);
    {   // softer catches pay more, nearer misses pay more
        double q[2] = {0}, qr[2] = {0}, dn[2] = {0}, dr_[2] = {0}; int nq[2] = {0}, nd[2] = {0};
        for (int p = 0; p < NUM_P; p++) for (int t = 0; t < 2; t++) for (int s = 0; s < N; s++) { Res* r = &R[p][t][s];
            if (r->out == 1) { int k = r->load < 1.5; q[k] += r->ret; qr[k] += r->load; nq[k]++; }
            else if (r->out != OUT_LOST) { int k = r->d < 40; dn[k] += r->ret; dr_[k] += r->d; nd[k]++; } }
        verdict("soft catch beats hard catch", nq[0] && nq[1] && q[1] / nq[1] > q[0] / nq[0], "%.3f vs %.3f", q[1] / fmax(nq[1], 1), q[0] / fmax(nq[0], 1));
        verdict("near miss beats distant crash", nd[0] && nd[1] && dn[1] / nd[1] > dn[0] / nd[0], "%.3f vs %.3f", dn[1] / fmax(nd[1], 1), dn[0] / fmax(nd[0], 1));
    }
    verdict("no step reward beyond 1", worst <= 1.0f, "largest %.3f", worst, 0);
    verdict("jerk cost stays small", jmax <= 0.1001f, "worst flight %.3f", jmax, 0);
    verdict("aim cost stays small", amax <= 0.2001f, "worst flight %.3f", amax, 0);
    verdict("hover cost stays within its limit", hmax <= 0.4001f, "worst flight %.3f", hmax, 0);
    verdict("speed cost stays within its limit", fmax_ <= 0.3001f, "worst flight %.3f", fmax_, 0);
    verdict("observations finite", bad == 0, "%.0f bad values", bad, 0);
    {   // sizes on sensible flights; runaway ones are cut at 4
        double m = 0; int mi = 0, small = 0; for (int s = 0; s < 200; s++) fly(s, s & 1, P_AUTO, 1.0f, OM[0]);
        for (int i = 0; i < OBS_SIZE; i++) { if (OM[0][i] > m) { m = OM[0][i]; mi = i; } small += OM[0][i] < 0.05; }
        verdict("observations within 3 on autopilot flights", m <= 3, "largest %.2f (index %.0f)", m, mi);
        verdict("no observation is always near zero", !small, "%.0f of %.0f unused", small, OBS_SIZE);
        verdict("observations never beyond 4", omax <= 4, "largest %.2f, %.0f values beyond 3", omax, big);
        int lit[2] = {0}; for (int t = 0; t < 2; t++) for (int s = 0; s < N; s++) lit[t] += R[P_RANDOM][t][s].lit;
        printf("    random pilot ignites in %.0f%% of booster and %.0f%% of ship flights\n", lit[0] * 100.0 / N, lit[1] * 100.0 / N);
        printf("    random pilot from the easiest practice starts, caught:"); for (int t = 0; t < 2; t++) { int c = 0; double rt = 0;
            for (int s = 0; s < N; s++) { Env e; Io io; unsigned g = s; setup(&e, &io, s, t, 1); e.exam_frac = 0; puf_reset(&e); while (e.outcome == OUT_FLYING) { pilot(&e, P_RANDOM, io.a, &g); puf_step(&e); } c += e.outcome == OUT_CAUGHT; rt += e.ep_return; }
            printf("  %s %.1f%% (return %.2f)", TN[t], c * 100.0 / N, rt / N); } puts("");
    }

    {   // progress sums to end minus start, so a closed path pays nothing
        double err = 0; for (int s = 0; s < 40; s++) { Env e; Io io; setup(&e, &io, s, s & 1, 0.5f); e.scripted = 1; puf_reset(&e); float p0 = e.phi; while (e.outcome == OUT_FLYING) puf_step(&e); err = fmax(err, fabs(e.ep_progress - (reward_phi(&e) - p0))); }
        verdict("progress depends only on start and end", err < 1e-4, "largest error %.1e", err, 0);
    }
    {   // same seed, same everything, across resets and the ramp
        static Env a, b; Io ia, ib; int same = 1; setup(&a, &ia, 9, -1, 1); setup(&b, &ib, 9, -1, 1); a.exam_frac = b.exam_frac = 0.2f; a.hold_steps = b.hold_steps = 0;
        puf_reset(&a); puf_reset(&b); unsigned g = 3, h = 3;
        for (int i = 0; i < 20000 && same; i++) { pilot(&a, P_RANDOM, ia.a, &g); pilot(&b, P_RANDOM, ib.a, &h); puf_step(&a); puf_step(&b); same = !memcmp(ia.o, ib.o, sizeof ia.o) && ia.r == ib.r && ia.d == ib.d; }
        verdict("same seed, same result over 20,000 steps", same, "%.0f flights", a.log.n, 0);
    }
    {   // one 3-tick step equals three 1-tick steps (trainer against CPU player)
        static Env a, b; Io ia, ib; setup(&a, &ia, 5, 0, 1); setup(&b, &ib, 5, 0, 1); b.ticks_per_step = 1; puf_reset(&a); puf_reset(&b); unsigned g = 3; int same = 1; double ra = 0, rb = 0;
        while (a.outcome == OUT_FLYING && same) { pilot(&a, P_RANDOM, ia.a, &g); memcpy(ib.a, ia.a, sizeof ia.a); puf_step(&a); ra += ia.r; for (int k = 0; k < 3 && b.outcome == OUT_FLYING; k++) { puf_step(&b); rb += ib.r; } same = !memcmp(&a.b, &b.b, sizeof a.b); }
        verdict("trainer and player step alike", same && a.outcome == b.outcome && fabs(ra - rb) < 1e-3, "returns %.4f and %.4f", ra, rb);
    }
    {   // snapshots: full banks, exact restore, flyable from every level
        int full = 1; for (int t = 0; t < 2; t++) for (int f = 0; f < BANK_FLIGHTS; f++) full &= g_bank[t][f].n > 20;
        verdict("snapshot bank full", full, "%.0f flights, %.1f MB", 2 * BANK_FLIGHTS, sizeof g_bank / 1e6);
        for (int t = 0; t < 2; t++) { printf("    %-7s caught by the autopilot from practice starts, by level:", TN[t]);
            for (int li = 0; li <= 4; li++) { int c = 0;
                #pragma omp parallel for reduction(+:c) schedule(dynamic) num_threads(8)
                for (int s = 0; s < 400; s++) { Env e; Io io; setup(&e, &io, s, t, 1); e.exam_frac = 0; e.level[0] = e.level[1] = li / 4.0f; e.scripted = 1; puf_reset(&e); if (e.b.burned) { e.ap.phase = 1; e.ap.group = e.b.stage; e.ap.t_burn = 5; e.ap.t_slow = 5; } while (e.outcome == OUT_FLYING) puf_step(&e); c += e.outcome == OUT_CAUGHT; }
                printf("  %.2f: %.0f%%", li / 4.0, c / 4.0); if (li == 0 && c < 300) fails++; }
            puts(""); }
    }
    {   // speed, as the trainer drives it
        static Env E[256]; static Io I[256]; for (int i = 0; i < 256; i++) { setup(&E[i], &I[i], i, -1, 1); E[i].hold_steps = 0; E[i].exam_frac = 0.2f; E[i].level[0] = E[i].level[1] = 0.5f; E[i].scripted = 1; puf_reset(&E[i]); }
        double sps = 0; for (int rep = 0; rep < 3; rep++) { double t0 = omp_get_wtime();
        #pragma omp parallel for schedule(static) num_threads(8)
        for (int i = 0; i < 256; i++) for (int k = 0; k < 16000; k++) puf_step(&E[i]);
        sps = fmax(sps, 256.0 * 16000 / (omp_get_wtime() - t0) / 1e6); }
        verdict("speed on 8 threads", sps > 1.0, "%.2fM decisions/s (sanity floor %.1fM, varies with machine load)", sps, 1.0);
    }
    printf(fails ? "FAILED %d\n" : "ALL OK\n", fails); return fails != 0;
}
