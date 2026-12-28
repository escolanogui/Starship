// Catch rates without graphics, one CSV line per run, or one line per flight.
//   stats [--policy FILE.bin] [--task 0|1] [--n FLIGHTS] [--dr 0-1] [--wind m/s, exact] [--fail 0|1] [--seed FIRST] [--list 1]
// Without --policy the scripted autopilot flies. --fail 1 kills one burning engine in every flight; flights that
// finish before it happens are left out. A flight here is the viewer's flight with the same seed and options.
#define STARSHIP_HEADLESS
#include "puffercpu.c"
#include "../env/starship.h"
#include <omp.h>

int main(int argc, char** argv) {
    const char* policy = NULL; int task = 0, n = 1000, fail = 0, list = 0, first = 1; float dr = 1, wind = -1;
    for (int i = 1; i + 1 < argc; i += 2) {
#define ARG(s) (!strcmp(argv[i], s))
        const char* v = argv[i + 1];
        if (ARG("--policy")) policy = v; else if (ARG("--task")) task = atoi(v); else if (ARG("--n")) n = atoi(v); else if (ARG("--dr")) dr = atof(v); else if (ARG("--wind")) wind = atof(v);
        else if (ARG("--fail")) fail = atoi(v); else if (ARG("--list")) list = atoi(v); else if (ARG("--seed")) first = atoi(v); else { fprintf(stderr, "unknown option %s\n", argv[i]); return 1; }
    }
    int count[NUM_OUT] = {0}, total = 0;
    #pragma omp parallel num_threads(16)
    {
        float o[OBS_SIZE], a[NUM_ATNS] = {0}, r = 0, d = 1; unsigned char mask[NUM_ATNS]; memset(mask, 1, sizeof mask); PufferNet* net = NULL;
        if (policy) { int act[] = ACT_SIZES; Weights* w = load_weights(policy); if (!w || w->size - 7 != 213256) { fprintf(stderr, "%s is not a 256x1 policy\n", policy); exit(1); } net = make_puffernet(w, 1, OBS_SIZE, 256, 1, act, NUM_ATNS); }
        Env* e = calloc(1, sizeof(Env));
        #pragma omp for schedule(dynamic)
        for (int s = first; s < first + n; s++) {
            memset(e, 0, sizeof *e); env_defaults(e); e->agents[0].observations = o; e->agents[0].actions = a; e->agents[0].rewards = &r; e->agents[0].terminals = &d;
            e->ticks_per_step = 1; e->exam_frac = 1; e->dr = dr; e->scripted = !policy; e->hold_steps = 1 << 20; e->fail_prob = fail ? 1e6f : wind >= 0 ? 0 : e->fail_prob; e->forced_task = task;
            e->wind_min = wind >= 0 ? wind : 8; e->rng = s * 2654435761u + 0x9E3779B9u; puf_reset(e); d = 1;
            if (wind >= 0) { float l = sv_len(e->wind.mean); e->wind.mean = l > 1e-3f ? sv_mul(e->wind.mean, wind / l) : sv(wind, 0, 0); }
            int hit = 0; float at = 0, gust = 0;
            while (e->outcome == OUT_FLYING) {
                if (net && e->tick_frames_left <= 0) { forward_puffernet(net, o, a, mask, &d); d = 0; }
                int was = e->b.failed, eng = e->b.engines; puf_step(e);
                if (e->b.failed && !was && engine_in_group(task, eng, e->b.failed - 1)) { hit = 1; at = e->time; }
                gust = fmaxf(gust, sv_len(sv_add(e->wind.mean, e->wind.gust)) * e->wind_scale);
            }
            if (fail && !hit) continue;
            #pragma omp critical
            { count[e->outcome]++; total++;
              if (list) printf("seed %d outcome %d time %.1f burn %.1f quality %.2f engine %d at %.1f wind %.1f peak %.1f\n", s, e->outcome, e->time, e->burn_time, e->quality, hit ? e->b.failed : 0, at, sv_len(e->wind.mean), gust); }
        }
    }
    if (!list) printf("%s,%s,%.2f,%.0f,%d,%d,%.4f,%d,%d,%d,%d\n", policy ? policy : "autopilot", task ? "ship" : "booster", dr, wind, fail, total, count[OUT_CAUGHT] / (double)(total ? total : 1), count[OUT_CRASHED], count[OUT_TOWER], count[OUT_OVERLOAD], count[OUT_LOST]);
    return 0;
}
