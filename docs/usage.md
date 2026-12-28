# Using the viewer, the trainer and the checks

Linux on x86-64, or WSL2, with OpenGL 3.3. Needs `git`, `curl`, `clang` and the X11 and OpenGL development
packages (Ubuntu: `sudo apt install clang libomp-dev libx11-dev libgl1-mesa-dev`). `ffmpeg` is needed for `--record`.

    ./setup.sh                   download PufferLib and raylib
    ./build.sh                   build the viewer
    ./build.sh stats             build the catch-rate tool, no graphics
    ./build.sh check             physics, autopilot, observation and reward checks
    ./build.sh models            rebuild the 3D models with Blender 4.2
    ./build.sh puffer [--cuda]   PufferLib player, or the trainer (needs CUDA)

`./build.sh check` currently ends with one failure: it wants the scripted autopilot to catch 950 of 1,000 ships and
it catches 942. This concerns the autopilot, not the trained AI.

## Viewer
| Option | Meaning |
|---|---|
| `--policy FILE.bin` | the trained AI flies; without it, the scripted autopilot |
| `--task 0` / `1` | booster only / ship only; default alternates |
| `--dr 0-1` | realistic conditions: sensor errors, delays, wind, mass and thrust errors |
| `--wind M/S` | exact mean wind at 100 m height. The AI was trained up to 15 |
| `--weather storm` | storm clouds, rain and lightning. Looks only; combine with `--wind` |
| `--brain 1` | show the neural network at work |
| `--fail 1` | every flight has an engine set to fail at a random moment |
| `--fail-engine N --fail-at S` | engine N (booster 1-13, ship 1-3) quits S seconds after ignition |
| `--time 0-2` | dawn, day, dusk |
| `--cam 0-7`, `--hud 0-2`, `--tag 1`, `--seed N`, `--hold S` | camera, display, "SIMULATION" tag, repeatable flight, pause after a flight |
| `--record FILE.mp4 --length S [--start S]` | write a video |
| `--shot FILE.png@S`, `--log FILE.csv`, `--bench S` | still picture, flight data, speed test |

Keys: `0` automatic camera, `1`-`7` or `C` cameras, `B` AI view, `W` storm, `T` time of day, `H` display, `F` full screen,
wheel zoom, `Esc` quit. `STARSHIP_SIZE=1080x1920` gives a vertical picture; `STARSHIP_QUALITY=low|med|high`.

## Catch rates
    build/stats --policy policies/starship_sync_1b.bin --task 1 --wind 15 --fail 1

`tools/measure.sh` repeats the measurements behind the README graphs, and `tools/graphs.py` draws them.

## Files
`env/` simulation and renderer, `resources/starship/` models and shaders, `tools/` viewer, checks, statistics and the
Blender script, `policies/` trained networks (853 KB each), `config/` training settings. Design notes: `rl_design.md`,
`catch_reference.md`, `rendering.md`.
