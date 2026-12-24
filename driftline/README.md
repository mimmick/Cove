# Driftline

A kart racer on light cycles and neon cars, for Google TV and Android TV. It shares its physics, cars and look with [Boostline](../boostline). It is one small native program: no game engine, no Java and no asset files.

![Racing on Bitstream Speedway](docs/race.png)

![A very long straight in Relay Canyon](docs/straight.png)

![Data Acceleration Modules](docs/modules.png)

![Inside a backdoor](docs/backdoor.png)

![Data sludge on the inside of a bend](docs/sludge.png)

![Four players on one screen](docs/split.png)

- Two cups of four tracks: Bitstream Speedway, Prism Harbor, Relay Canyon and Skyline Exchange, then Voltage Foundry, Ghost Sector, Helix Tower and Eclipse Core. Each can also be driven mirrored
- Eight racers, one to four of them people on a split screen. Three speed classes, single races and time trials with saved records
- Drifting fills the boost meter, and it fills quicker the longer you hold the drift. Spend it when you like. In the air it lifts you into a hover, with a little steering
- Go supersonic and your car leaves a wall of light behind it. Glance along one for boost. Hit it head on and you spin
- Boost trickles back by itself, but very slowly: drift, use pads and do tricks to fill it. A trick off a ramp gives back half of what is missing. The faster you hit the ramp and the more modules you carry, the wilder the trick
- Data Acceleration Modules, little circuit boards, stand along every track. Each one on board adds pull and a little speed, up to 16: 40% more pull and 5.6% more top speed. A hit knocks half of them out in a ring around the car, for anyone to pick up
- Green pads fill the boost meter while you drive over them. Magnetic chambers pull you through their coils to top speed and spend no boost
- Every track is paced like a kart circuit: a few sharp bends, one danger zone, then a very long straight of 220 to 410 metres with a few boosters and room to race
- Every track crosses over itself, splits in two somewhere, and has a backdoor: a way through a wall that is only light. Few of the bots dare to take it
- Data sludge slows a car down, but boost carries it across. Some long bends are filled with it on the inside, for those with enough boost to cut the corner
- Hazards: firewalls, worms, corrupted sectors, pop-ups, trojans that pass for Mystery Boxes, process killers, logic bombs and infected freight. A virus slows the car and drains its boost
- Mystery Boxes, balls of voxels that will not quite hold together, contain eleven items: Data Disc, Tracer, Malware, Light Wall, Cipher Shield, Packet Surge, Triple Surge, DDoS, Zero Day, Overclock and Uplink
- Bots are dealt a temperament at random each race. They differ in the line they take, how they spend boost and items, and what they risk
- Ten vehicles: Boostline's six, and the light cycles Lance, Ronin, Arcade and Wraith
- 1.6 MB download for 32-bit ARM. Android 8 or newer

Driftline is a free, unofficial fan project. It contains no files from any other game or film. RocketSim's author asks people not to sell games made with it, so please don't.

## Controls

| | TV remote | Gamepad | Keyboard |
|---|---|---|---|
| Drive | by itself | A | W |
| Brake, reverse | Down | B | S |
| Steer | Left / Right | Left stick | A / D |
| Drift | hold Left / Right in a bend | R1 or R2 | Space |
| Boost, hover | Up | X | Shift |
| Trick, near a ramp's edge | by itself | R1 or R2 | Space |
| Use an item | OK | L1 or L2 | E |
| Look behind | Menu | Y | Q |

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
