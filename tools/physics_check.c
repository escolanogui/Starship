// Headless checks: hand-computed physics, robustness, and autopilot catch rate.
#define STARSHIP_HEADLESS
#include "starship.h"
#include <time.h>
#include <omp.h>
static Env mk(unsigned seed, int task, float wind) {     // exam flight from the top, clean conditions plus wind
    Env e; memset(&e, 0, sizeof e); env_defaults(&e);
    e.exam_frac = 1; e.dr = 0; e.wind_min = wind; e.scripted = 1; e.forced_task = task; e.rng = seed * 2654435761u + 0x9E3779B9u;
    return e;
}
static int fails;
static void check(const char* n, double got, double want, double tol) {
    int ok = fabs(got - want) <= tol; fails += !ok;
    printf("%-34s got %10.3f want %10.3f  %s\n", n, got, want, ok ? "ok" : "FAIL");
}
int main(int argc, char** argv) {
    static const char* on[]  = {"flying","caught","crashed","tower","overload","lost"};
    if (argc > 2) {     // trace: physics_check TASK SEED
        Env e = mk(atoi(argv[2]), atoi(argv[1]), 8); static float a[8], r, d, o[OBS_SIZE];
        e.agents[0].actions = a; e.agents[0].rewards = &r; e.agents[0].terminals = &d; e.agents[0].observations = o;
        puf_reset(&e);
        for (int i = 0; i < 4800; i++) {
            int dn = env_tick(&e); SVec u = sq_rot(e.b.q, sv(0,1,0)), p = body_point(&e.b, sv(0, e.v.pin_y, 0));
            if (i % 60 == 0 || dn) printf("t%5.1f pin(%7.1f %7.1f %6.1f) v(%6.1f %7.1f %6.1f) up(%5.2f %5.2f %5.2f) om(%5.2f %5.2f %5.2f) N%2d T%5.2fMN gim(%5.2f %5.2f) prop%4.0ft arm %.2f %.2f touch %d%d\n",
                i/60., p.x, p.y - e.t.y, p.z, e.b.vel.x, e.b.vel.y, e.b.vel.z, u.x,u.y,u.z, e.b.omega.x,e.b.omega.y,e.b.omega.z, e.b.engines, e.b.thrust/1e6, e.b.gim[0], e.b.gim[1], e.b.prop/1e3, e.t.angle[0], e.t.angle[1], e.ct.touched[0], e.ct.touched[1]);
            if (dn) { printf("=> %s\n", on[e.outcome]); break; }
        }
        return 0;
    }
    float act[8] = {0}; Contact ct = {0}; Tower t; tower_reset(&t); t.y = -1e6f;
    {   // hover: thrust = weight at the analytic throttle, 3 engines
        Vehicle v = vehicle_get(0); Body b; memset(&b, 0, sizeof b); b.q.w = 1; b.prop = 60e3f; b.pos.y = 1000; body_mass(&v, &b);
        float m0 = b.mass, thr = m0 * S_G / (3 * v.thrust); act[4] = 0.0f; act[0] = 2 * (thr - v.throttle_min) / (1 - v.throttle_min) - 1; b.spool = 3 * thr; b.stage = 2; b.burned = 1;
        for (int i = 0; i < SUBSTEPS * 60; i++) body_substep(&v, &b, &t, act, sv(0,0,0), SIM_DT, &ct);
        check("hover: speed after 1 s (m/s)", b.vel.y, 0.0, 0.05);
        check("hover: propellant used (t/s)", (60e3 - b.prop) / 1e3, m0 * S_G / (v.isp * S_G) / 1e3, 0.01);
    }
    for (int task = 0; task < 2; task++) {  // terminal speed
        Vehicle v = vehicle_get(task); Body b; memset(&b, 0, sizeof b); b.prop = 20e3f;
        b.q = task ? sq_axis(sv(0,0,1), S_PI/2) : sq_axis(sv(0,0,1), 0); memset(act, 0, sizeof act); act[4] = 0;
        double area = task ? 2*4.5*v.length*v.cd_side + 2*v.fin_area*1.62*1.3*(.15+.85*.5) : S_PI*20.25*v.cd_axial + v.fin_area*3*.35;
        b.vel.y = -50;
        for (int i = 0; i < SUBSTEPS * 60 * 200; i++) { b.pos = sv(500, 1000, 0); b.omega = sv(0,0,0); body_substep(&v, &b, &t, act, sv(0,0,0), SIM_DT, &ct); }
        double rho = S_RHO0 * exp(-1000/S_SCALE_H);
        check(task ? "ship belly terminal speed (m/s)" : "booster terminal speed (m/s)", -b.vel.y, sqrt(2*b.mass*S_G/(rho*area)), 1.0);
    }
    {   // random actions: finite state always
        int bad = 0;
        for (int s = 0; s < 200; s++) { Env e = mk(s, s & 1, 15); e.scripted = 0; env_new_episode(&e);
            for (int i = 0; i < 3000; i++) { if (i % 10 == 0) for (int k = 0; k < 8; k++) e.cmd[k] = env_uni(&e, -1, 1);
                if (env_tick(&e)) break; if (!(sv_len(e.b.pos) < 1e5f) || !(sv_len(e.b.vel) < 2e3f)) { bad++; break; } } }
        check("random actions: non-finite runs", bad, 0, 0);
    }
    {   // a rail holds a pin that came from above, not one it swings in under
        Tower t; tower_reset(&t); t.angle[0] = ARM_CLOSED; tower_aim(&t); SVec v0 = sv(0, 0, 0), p = sv(CATCH_X, t.y - 0.5f, 5.15f);
        check("pin under the rail: force", tower_pin_force(&t, 0, p, v0, 1e6f, 0).y, 0, 0);
        p.y = t.y + 0.1f; tower_pin_force(&t, 0, p, v0, 1e6f, 0); p.y = t.y - 0.5f;
        check("pin from above: force (MN)", tower_pin_force(&t, 0, p, v0, 1e6f, 0).y / 1e6, 0.5, 0.001);
    }
    {   // determinism
        Env a = mk(7, -1, 8), b = mk(7, -1, 8); env_new_episode(&a); env_new_episode(&b);
        for (int i = 0; i < 1000; i++) { env_tick(&a); env_tick(&b); }
        check("same seed, same result", memcmp(&a.b, &b.b, sizeof(Body)) == 0, 1, 0);
    }
    for (int task = 0; task < 2; task++) {
        int out[NUM_OUT] = {0}; double burn = 0, load = 0, prop = 0, T = 0; int N = 1000, firstbad = -1; double w0 = omp_get_wtime(); long steps = 0;
        #pragma omp parallel for schedule(dynamic) reduction(+:burn,load,prop,T,steps) num_threads(8)
        for (int s = 0; s < N; s++) { Env e = mk(s + 1, task, 8); env_new_episode(&e); while (!env_tick(&e)) {}
            steps += e.tick;
            #pragma omp critical
            { out[e.outcome]++; if (e.outcome != 1 && firstbad < 0) firstbad = s + 1; }
            if (e.outcome == 1) { burn += e.burn_time; load += e.t.peak_load / (e.b.mass * S_G); prop += e.b.prop; T += e.time; } }
        double c = out[1] > 0 ? out[1] : 1;
        printf("%s x%d:", task ? "SHIP" : "BOOSTER", N); for (int k = 1; k < NUM_OUT; k++) printf(" %s %d", on[k], out[k]);
        printf(" | burn %.1fs flight %.1fs peak load %.2fx weight, prop left %.1ft | first fail seed %d | %.2fM ticks/s on 8 threads\n", burn/c, T/c, load/c, prop/c/1e3, firstbad, steps/(omp_get_wtime()-w0)/1e6);
        fails += out[1] < 950;
    }
    printf(fails ? "FAILED %d\n" : "ALL OK\n", fails); return fails != 0;
}
