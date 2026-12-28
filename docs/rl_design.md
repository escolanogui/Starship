# RL design: what the policy sees, does and is paid for

Current policy: `policies/starship_sync_1b.bin` (1B steps). See Training results.
All values marked EST in the code are estimates, not published numbers.

## Loop
The policy decides at 20 Hz; the env ticks at 60 Hz and physics runs at 120 Hz. A flight from the
top is about 700 decisions. In training one `puf_step` is one decision; in PufferLib's CPU player
it is one tick and the action is held for three.

## Actions (8, continuous, cut to -1..1)
| # | Action |
|---|---|
| 0 | Throttle, 30-100 % of the lit engines |
| 1-3 | Gimbal X, gimbal Z, roll |
| 4 | Engine sequencer: high ignites, low drops to the next smaller group, middle holds |
| 5-7 | Grid fins (booster) or flaps (ship) |

Sequencer: booster 13, 5, 3, 2, off; ship 3, 2, 1, off. The command is smoothed over 0.4 s so
exploration noise does not switch engines, steps are at least 0.75 s apart, and there is one
ignition per flight. Shutting down too early cannot be undone.

## Observations (56)
Pin position relative to the arms at three scales (9), velocity at two scales (6), attitude (6),
turn rate (3), measured acceleration (3), engines (5: lit, thrust, smoothed command, time until the
next step, failure), gimbal (3), propellant (1), fins or flaps (4), arms (5), last command (8),
braking needed / available (1), task (2). Values are cut at +-4, which only runaway flights reach.

Wind, true mass, true thrust and drag are hidden; the policy has memory and must infer them.

## Conditions
`dr` scales everything: 0 is clean, 1 is full. Sensor offsets and noise, command delay up to 50 ms,
mass, thrust, drag, centre of mass, spool-up time, wind to 15 m/s with gusts and height, and a 5 %
chance of losing one engine. An idle centre engine takes over if there is one.

## Practice and exams
- **Practice (80 %)** starts from a point on one of 64 autopilot flights per vehicle, nudged at
  random. Only states are stored; the policy never sees the autopilot's actions. Each env keeps a
  level per vehicle: +0.05 after a catch, -0.025 after a failure. Level 0 starts in the last second
  above the rails, level 1 anywhere along the flight. Difficulty is drawn between 0 and `dr` x level.
- **Exams (20 %)** start from the top at full `dr`. Only these count for `perf` (catch rate) and
  `score` (catch rate x quality). To judge a finished policy use `exam_frac = 1`.

## Reward
| Part | Size |
|---|---|
| Progress | up to +1 per flight: change in closeness (log scale) x can it still stop x, below 100 m, upright and lined up |
| Catch | 0.5 + 0.5 x quality |
| Quality | softness 35 %, propellant left 35 %, centring 20 %, upright 10 % |
| Tower strike, crash, lost | -1 |
| Pins overloaded (5 g) | -0.5 |
| Jerky controls | -0.1 per flight at most |
| Unsafe aim | -0.2 per flight at most, while an unpowered fall from above 100 m would end on the pad |
| Hovering | -0.4 per flight at most: within 100 m of the arms, sinking slower than 0.8 m/s or climbing |
| Too fast | -0.3 per flight at most: within 100 m, could not stop if one engine of the small landing group (booster 3, ship 2) quit, allowing 1 s to react |

More than 5 s in total below 0.5 m/s near the arms ends the flight as lost. A capped cost alone was not
enough: once it was paid, hovering was free and some flights hung there until time ran out.

Progress is a difference, so hovering or circling earns nothing. A catch needs both pins loaded,
engines off and one second at rest. A rail holds a pin only if the pin came from above; an arm that
closes underneath one misses it.

## Arms
Scripted. They need about 7 s to close, so they start about 9 s before the vehicle would arrive (steady
braking to 1 m/s), or once the pins are within 30 m, and stay wide at the mouth until the hull is inside.
Each arm follows the hull axis at rail height. Earlier they waited for the vehicle to be between them, and
policies hovered 4-6 s. In the reference clips the vehicle sinks all the way while the arms close.

## SpaceX likeness (logged, never rewarded)
All at `dr` 0. Policy: `policies/starship_sync_1b.bin`, mean of 500 flights.

| | Reference | Autopilot booster | Autopilot ship | Policy booster | Policy ship |
|---|---|---|---|---|---|
| Burn | ~25 s booster, ~18 s ship | 28.6 s | 20.1 s | 18.4 s | 21.1 s |
| Speed 67 m above the arms | ~10 m/s (booster) | 10.6 m/s | 21.5 m/s | 19.3 m/s | 18.5 m/s |
| Lean while sliding in | 8-10 deg (booster) | 8.7 deg | 10.8 deg | 15.1 deg | 12.3 deg |
| Sideways offset at 100 m | not measured | 51 m | 63 m | 83 m | 56 m |

Good catches that look wrong point to a wrong physical assumption: fix that before adding a style reward.

## Score to beat: scripted autopilot from the top, 1,000 flights each
| `dr` | Booster | Ship |
|---|---|---|
| 0 | 100 % | 100 % |
| 0.5 | 99.8 % | 94.2 % |
| 1 | 83.2 % | 66.6 % |

## Training results
1B steps take about 5 minutes. 1,000 exam flights at `dr` 1 without exploration noise, one run each:

| | Booster | Ship | Score |
|---|---|---|---|
| **Timed arms, hover and speed costs (`policies/starship_sync_1b.bin`)** | 95.4 % | 94.4 % | 0.80 |
| Old arms, fading entropy bonus (`policies/starship_1b.bin`) | 97.8 % | 96.3 % | 0.80 |
| Old arms, constant entropy bonus | 91.6 % | 88.6 % | 0.72 |

The timed-arms policy stalls (below 0.5 m/s near the arms) for 0.03 s per caught booster flight and 0.14 s
per ship flight at `dr` 1. The old-arms policy belongs to the older arm timing.

- **Entropy bonus 0.0001, faded out.** The default 0.001 lets the noise grow to 5-13 on actions cut
  to -1..1. The policy then flies by random full-range switching and fails once the noise is off:
  90 % in the trainer's log, 28 % in the player. A bonus of 0 never learned in one seed of three.
  Judge policies with the noise off, not by the trainer's log.
- **`async = 0`.** `async = 1` made no catch in five 100M-step runs.
- **A cost on command changes was tried and removed.** Squared change of all 8 commands per decision,
  weights 0.3, 1 and 3, three 100M-step seeds each. Catch rate with the noise off, mean of both
  vehicles: 89 % without it; 72, 73 and 85 % with it. Commands were no smoother with the noise off
  (about 0.025 per decision in every case). `booster/cmd_change` and `ship/cmd_change` still log this.

## Speed
Train loop on an i7-13850HX and RTX 4090 Laptop, 4,096 agents, 30M-step runs: 3.9M steps/s with
16 env threads (3.4-3.7M over 100M-step runs). The env takes about half of the time, learning a
quarter, the rest is inference, copies and waiting. The GPU is about half busy.

- Contact code runs only near the tower, and small inline functions replace the maths library in the
  hot path. Check there before adding `fminf`, `expf`, `sinf` or `tanhf` back.
- 120 Hz is enough because position, attitude and engine spool-up use the mean rate over a step.
  Replaying the same controls, it is about as accurate as the earlier 240 Hz version.

`tools/env_check.c` tests the reward ranking, loopholes, cost limits, observation ranges,
repeatability and speed. `tools/check.sh` runs it together with the physics checks.
