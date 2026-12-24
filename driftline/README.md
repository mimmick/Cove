# Driftline

A kart racer on light cycles and neon cars, for Google TV and Android TV. It shares its physics, cars and look with [Boostline](../boostline). It is one small native program: no game engine, no Java and no asset files.

![Racing on Bitstream Speedway](docs/race.png)

![Four players on one screen](docs/split.png)

- Two cups of four tracks: Bitstream Speedway, Prism Harbor, Relay Canyon and Skyline Exchange, then Voltage Foundry, Ghost Sector, Helix Tower and Eclipse Core. Each can also be driven mirrored
- Eight racers, one to four of them people on a split screen. Three speed classes, single races and time trials with saved records
- Drifting fills the boost meter, and it fills quicker the longer you hold the drift. Spend it when you like. In the air it lifts you into a hover, with a little steering
- Go supersonic and your car leaves a wall of light behind it. Glance along one for boost. Hit it head on and you spin
- Data Acceleration Modules lie along every track. Each one on board adds pull and a little speed, up to ten: 30% more pull and 5% more top speed. A hit or a fall costs three
- Green pads fill the boost meter while you drive over them. Magnetic chambers pull you through their coils to top speed and spend no boost
- Mystery Boxes, balls of voxels that will not quite hold together, contain eleven items: Disc, Seeker, Glitch, Light Wall, Shield, Surge, Triple Surge, EMP, Purge, Overclock and Uplink
- Ten vehicles: Boostline's six, and the light cycles Lance, Ronin, Arcade and Wraith
- 1.6 MB download for 32-bit ARM. Android 8 or newer

Driftline is a free, unofficial fan project. It contains no files from any other game or film. RocketSim's author asks people not to sell games made with it, so please don't.

## Controls

| | TV remote | Gamepad | Keyboard |
|---|---|---|---|
| Drive | by itself | R2 or A | W |
| Brake, reverse | Down | L2 | S |
| Steer | Left / Right | Left stick | A / D |
| Drift | hold Left / Right in a bend | R1 or X | Space |
| Boost, hover | Up | B | Shift |
| Trick, just off a ramp | by itself | R1 or X | Space |
| Use an item | OK | L1 or Y | E |
| Look behind | Menu | R3 | Q |

Every button can be changed in Settings. The remote also gets steering help, which holds the lane. One player can race with a remote while others use gamepads.

## How it works

- The game advances at a fixed 120 ticks a second, apart from drawing. The picture is a moment between the two newest ticks. The same timed input gives exactly the same drive at 24, 60 and 500 frames a second
- Cars are RocketSim cars on their suspension. `src/physics.cpp` turns gravity towards the road, so loops, wall rides and corkscrews drive like flat ground, and adds the drift, hover and off-road rules
- Three or four players are drawn at 30 frames a second, so that slow TV boxes keep up. The ticks stay at 120
- Tracks, models, music and effects are generated in code at launch and on the loading screen

## Build

```
NDK=... BUILD_TOOLS=... PLATFORM=... ./build.sh    # APKs for armeabi-v7a and arm64-v8a
./tests/run.sh                                     # driving, bot race and whole-game checks on Linux
./tools/art.sh                                     # draws the launcher art, then see tools/make_art.py
```
