# Renderer

raylib opens the window, loads the GLBs and draws the HUD. Everything else is a small OpenGL 3.3
layer in `env/gl.h`, `env/render.h` and `env/fog.h`; none of it is compiled with `STARSHIP_HEADLESS`.

## Frame
1. Shadow map, 2048 px, fitted around the vehicle and arms.
2. Scene, multisampled RGBA16F: hull, tower, site, ground and water, sky.
3. Resolve colour and depth.
4. Pad steam: simulate, then ray-march at half resolution into two layers, behind and in front of
   the flame.
5. Back steam layer, ray-marched flame, sorted particles and glow, front steam layer, all faded
   against scene depth.
6. Bloom over 6 levels, ACES tonemap, grain, HUD.

## Pad steam
`fog.h` runs a fluid simulation on the GPU, all passes in `sim.fs`, over 416x104x416 m around the pad.

| Preset | Air flow grid | Steam grid | Pressure iterations |
|---|---|---|---|
| high | 128x32x128 (3.25 m) | 256x64x256 | 24 |
| med | 96x24x96 | 192x48x192 | 18 |
| low | 80x20x80 | 160x40x160 | 14 |

- The exhaust enters as a free jet: speed = sqrt(thrust / (air density x jet area)), capped at 150 m/s,
  with an added fade over about 150 m of height. Ground, launch mount and deflector are solid cells.
- Steam comes from the deluge at the trench mouths, mist on the wet apron, and fast air along the
  ground. Farther out the same blast lifts dust. The hot jet dries the steam, which leaves the hole.
- Vorticity confinement, gust noise and a swaying jet keep the flow turbulent. These are tuned by eye.
- Steam moves every frame. Air flow and lighting take turns, each at half rate.
- `fog.fs` adds folds smaller than the grid, carried by the local wind, and approximates multiple
  scattering. Its 2x2 jitter must match the 4x4 filter in `fogup.fs`, or a crosshatch appears.
- Simulation stops 70 s after the last burn. It is visual only and never affects the physics.

- Matched by eye to the drone clip of a booster catch: low water fans before the jet lands, then a dense
  heap with crisp lobes that piles up on one side. The deluge starts below 420 m.

Hull vents and the thin smoke behind the flame are still sprites.

## Flame
`plume.fs` has two looks, both taken from the reference clips. The ship burns clean: one thin violet jet
per lit engine, with shock cones, turning pink where it breaks up, and it throws little light. The
booster's jets merge into one narrow yellow-white column with a torn orange end.

## Weather, failures and the AI view
All of these only read the simulation. The same seed gives the same flight with them on or off.

- **Storm** (`storm.h`, `rain.vs`, `stormSky` in `clouds.glsl`, bolts in `sky.fs`): a fourth sky preset. `uStorm` in the
  frame block carries the flash, which `sky()` adds everywhere, so hull, ground, water and steam all light up. Rain
  leans with the simulated wind. Bolts are placed inside the picture on purpose, and return strokes are kept slow and few.
- **Engine out and crashes** (`fx.h`): particles have an `emit` value for sparks and fire. An engine that was not
  burning fails without effects. A crashed vehicle is hidden behind its fireball; the simulation is untouched.
- **AI view** (`brain.h`): reads the policy's inputs, its 256 memory values, its commands and its value output.
  A memory cell is coloured by how far it is from its own recent average, compared with its largest recent swing.
- **Vertical windows** get their own HUD, kept clear of the areas that Shorts covers with buttons and text.

## Scene notes
The sky is baked once per time of day into a 1024x512 map whose mips light the scene. Land and water
share one mesh and the shoreline is resolved per pixel. Water reflections of tower, hull and flame
are computed analytically, without a second scene pass.

`ground_at()` and `coast()` in `render.h` mirror `terrain.glsl` and `common.glsl`: change both.
Keep RGBA16F for the scene: R11G11B10F loses blue under many faint particles and turns smoke olive.

## Cost at 1920x1080 (RTX 4090 Laptop, WSL2)
Whole booster flight, `./run.sh --bench 38 --seed 5 --task 0`, with about 18% of the GPU in other use.
GPU times are smoothed; the peak is while steam covers the pad.

| Preset | GPU mean | GPU peak | CPU | Frame, uncapped (p99) | Triangles, last frame |
|---|---|---|---|---|---|
| high | 1.9 ms | 3.0 ms | 0.5 ms | 8.0 ms (10.7) | 153k |
| med | 1.6 ms | 2.5 ms | 0.6 ms | 7.2 ms (9.5) | 115k |
| low | 1.4 ms | 2.0 ms | 0.6 ms | 7.4 ms (9.8) | 108k |

GPU time is inside the 4 ms target. High is about 2% over the 150k triangle target.
GPU memory was last measured before the flame and tower changes: about 290 MB.
