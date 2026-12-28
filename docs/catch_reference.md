# Tower catch: reference numbers

Confidence: **A** published by SpaceX or widely reported, **B** one secondary source or measured
from photos, **C** estimate (`EST` in `env/vehicle.h`).

| Quantity | Value | Conf. | Source / note |
|---|---|---|---|
| Booster length x diameter | 72.3 m x 9 m | A | [1] |
| Ship length | 52.1 m | A | [2] |
| Tower height | ~146 m | A | [3] |
| Raptor 3 thrust, sea level / mass | 2.45 MN / 1,525 kg | A | [4] |
| Booster landing burn, planned | ~25 s (T+6:04 to 6:29) | A | Flight 16 timeline [6] |
| Booster engines | 13, then 5, then 3 | B | the 5-engine step has one source |
| Ship landing burn, planned | ~18 s (T+22:32:16 to :34) | A | Flight 15 timeline [5] |
| Ship engines | 3, 2 at +10 s, 1 at +17 s, off at contact | A | [5]; clip B shows two lit until the ship is on the arms, then one for about a second |
| Booster hardpoints | on 2 of 3 grid fins (90/90/180 deg) | B | V3 layout |
| Ship hardpoints | 2 fittings below the forward flaps | B | [5] |
| Vehicle axis to tower, arm height | ~19 m, ~130 m | B | measured from Flight 5 photos; the env waits at 118 m |
| Tilt during the slide-in | 8-10 deg | B | clip A, and a Flight 5 photo |
| Booster height above final, 2 s steps | 67, 46, 29, 17, 8, 4, 1 m | B | clip A, scaled to the 146 m tower; about 0.9 m/s2 braking |
| Arm closing time | ~8 s, from a wide V | B | clips B and C |
| Speed at booster burn start | ~1,250 km/h | C | forum reading of Flight 5 telemetry [8] |
| Dry mass, booster / ship | 275 t / 145 t | C | booster figure is V2's; V3 unpublished |
| Landing propellant, booster / ship | 75 t / 28 t | C | sized to finish with margin |
| Throttle floor, gimbal range and rate | 30 %, 15 deg, 25 deg/s | C | floor lowered so the ship can settle on two engines, as in clip B |
| Arm length, closing rate | 24 m, 0.11 rad/s | C | Pad 2 arms are shorter than Pad 1's |

## Sequence modelled
**Booster:** falls engines-first on grid fins, lights 13, steps down to 5 and 3, stops beside the
tower, slides in sideways, arms close, hardpoints settle on the rails, engines off.
**Ship:** belly-flop on four flaps, lights 3, flips upright, drops to 2 and then 1, slides between
the arms, same ending.
A flight can also end as crash, tower strike, overload (pins loaded too hard) or lost. The real
divert offshore (Flight 15's booster) is not modelled as a choice yet.

## Scripted autopilot against the plan (1,000 seeds per task, wind up to 8 m/s)
| | Caught | Mean burn | Planned |
|---|---|---|---|
| Booster | 99.6 % | 28.9 s | ~25 s |
| Ship | 94.2 % | 20.8 s | ~18 s |

The arms start closing while the vehicle is still coming down, as in the clips, so it no longer waits above them.

## Reference clips (public SpaceX footage, not included here)
- **A** drone view of a booster catch (32 s, vertical, pad with a legged launch mount): approach, steam, booster flame.
- **B** Flight 16 ship catch from the side (24 s, vertical, 4K): ship flame, engine count, tower, hull.
- **C** Flight 16 ship catch views, Space.com (94 s, 4K): arms closing, seen from below.

Distances read from the clips ignore perspective, so treat them as +-15 %.

## Sources
1. en.wikipedia.org/wiki/SpaceX_Super_Heavy
2. en.wikipedia.org/wiki/SpaceX_Starship_(spacecraft)
3. en.wikipedia.org/wiki/SpaceX_Starbase
4. en.wikipedia.org/wiki/SpaceX_Raptor
5. starbaseevents.com/flights/15, teslarati.com/spacex-starship-tower-catch-flight-15
6. starbaseevents.com/flights/16
7. thespaceroad.com/articles/how-does-starship-catch-work, en.wikipedia.org/wiki/Starship_flight_test_5
8. news.ycombinator.com/item?id=41829231
