# Starship tower catch

A reinforcement learning environment, written in C, in which a neural network lands the Super Heavy booster and the
Starship upper stage in the arms of the launch tower. It includes the flight simulation, a real-time renderer,
trained policies and the tools used to measure them.

![Simulated booster catch flown by the trained policy](docs/img/hero.webp)

*Simulation. Unofficial project, not affiliated with or endorsed by SpaceX.*

## Results

Catch rate with wind, sensor noise, control delay and errors in mass and thrust, compared with a scripted autopilot:

| Condition | Trained policy | Scripted autopilot |
|---|---|---|
| Booster | **96.6 %** | 82.5 % |
| Ship | **93.6 %** | 68.1 % |
| Booster, engine failure during the burn | 6.2 % | **71.3 %** |
| Ship, engine failure during the burn | 8.4 % | **49.7 %** |

The first two rows are 2,000 flights each and include a 5 % chance of an engine failure. The last two are 584 to 1,066 flights.
The training curve below comes from a second run with the same settings, so its final values differ slightly.

<picture><source media="(prefers-color-scheme: dark)" srcset="docs/img/learning-dark.svg"><img alt="Catch rate during training" src="docs/img/learning-light.svg"></picture>

<picture><source media="(prefers-color-scheme: dark)" srcset="docs/img/wind-dark.svg"><img alt="Catch rate against mean wind speed" src="docs/img/wind-light.svg"></picture>

## Method

- **Simulation:** rigid-body flight at 120 Hz with thrust, propellant use, drag, wind, engine dynamics and contact with the arms.
- **Policy:** a recurrent network with 56 inputs, 256 memory units and 8 outputs, evaluated 20 times per second.
- **Training:** one billion decisions, about 1.6 years of simulated flight, in about 5 minutes on a laptop with an RTX 4090.
- **Starting points:** most practice flights start from positions along the scripted autopilot's flights. The policy never sees the autopilot's commands.

The viewer can show the network's inputs, memory, outputs and value estimate during a flight:

![Ship catch with the network's internal state on screen](docs/img/brain.webp)

## Limitations

- The policy does not handle engine failures. They were present in only 5 % of training flights.
- Performance falls quickly in winds above the training range of 54 km/h.
- The tower arms follow a fixed script. Only the vehicle is controlled by the policy.
- Some vehicle parameters are estimates from public footage. See [sources and assumptions](docs/catch_reference.md).

## Usage

Requires Linux on x86-64, or WSL2, with OpenGL 3.3.

    ./setup.sh      # download PufferLib and raylib
    ./build.sh
    ./run.sh --policy policies/starship_sync_1b.bin --dr 1

Documentation: [usage and options](docs/usage.md) · [training design](docs/rl_design.md) ·
[physical reference](docs/catch_reference.md) · [rendering](docs/rendering.md)

## Credits

Built on [PufferLib](https://github.com/PufferAI/PufferLib) and [raylib](https://www.raylib.com).
Released under the [MIT licence](LICENSE); see also [third-party notices](THIRD_PARTY.md).
