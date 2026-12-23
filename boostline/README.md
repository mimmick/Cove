# Boostline

Rocket-car football for Google TV and Android TV. It is one small native program: no game engine, no Java and no asset files.

![Gameplay](docs/gameplay.png)

![The three cars: Scout, Brawler and Wedge](docs/cars.png)

- Matches against bots, 1v1 to 3v3, at four levels. Bots rotate as a team: one challenges, one supports for the pass and one covers the goal
- Boosting while supersonic leaves a wall of light standing for three seconds. Opponents who hit it are demolished and team-mates bounce off it, so the bots jump over walls, lay them across your path and guard their boost
- Free play with four ball drills: a lob, a ball on the roof, a pass and a shot to save
- [RocketSim](https://github.com/ZealanL/RocketSim) physics at a fixed 120 ticks a second
- 1.2 MB download for 32-bit ARM. Android 8 or newer
- Works with a gamepad, a keyboard or a TV remote. A gamepad is best
- Wave dashes, flip resets, speed flips, half flips, stalls, ceiling shots and squishy saves all work. A flip reset sends a shock wave out from the point where the wheels met the ball
- Synthwave sound: a low synth drone, lightly crushed effects in a big hall, and a crowd that reacts to goals, saves, near misses and demolitions. Each has its own volume
- Every button can be changed, with camera, sensitivity and deadzone sliders

Boostline is a free, unofficial project. It is not connected to Psyonix or Epic Games and contains none of their files. RocketSim's author asks people not to sell games made with it, so please don't.

## How a frame works

`src/main_android.cpp` does the same four things in order, every frame:

1. Wait, if an FPS limit is set
2. Read input, with the time each press happened
3. Run every 120 Hz physics and controls tick that is due
4. Draw, blending between the last two ticks

With v-sync on, a frame starts on the display's own beat, so finished frames don't queue up and delay what you press.

## How close it is to Rocket League

- The car physics are RocketSim's. Scout uses the Octane hitbox, which the Fennec shares. Driving, turning, boost, flip and air rotation numbers are within 1.5% of published measurements ([driving and dodges](https://github.com/samuelpmish/RLUtilities), [throttle](https://callumdevlin.github.io/ProjectPages/rlbot/ground-kinematics/)). `tests/test_mechanics.cpp` checks each one, then performs every mechanic with controller input. Air rotation follows RocketSim's constants, which are about 6% stronger than RLUtilities' older fit. Steering is nudged by up to 1% so that it agrees with both RocketSim and the published table
- The arena is generated in code. Its wall, ramp, corner and ceiling curves follow measurements of the standard arena, but it is 20% longer and 33% taller, with goals 33% taller. Every edge inside a goal is ramped, so you can drive up its walls and along its roof
- A car holds up to 200 boost instead of 100, used at the usual rate. Big pads still give 100. A pad on the ceiling above each one fills the whole tank
- After a goal, gravity is off for the 5.6 seconds until the next kickoff
- The camera has the same sliders. Its distance, tilt and view width change with speed as [measured by Rocket Science](https://rocketscience.fyi/know/videos/camera-settings). Only the floor stops it: it passes through walls and goals, which are drawn as tinted glass from behind. Framing when the ball is high up is tuned by eye

A tick only sees input that happened before it, so the car handles the same at any frame rate. `tests/headless.cpp` checks this at 24, 60 and 500 fps.

Video settings: FPS limit from 30 to 240 or unlimited, v-sync on or off, 540p to 1080p, and anti-aliasing. With v-sync off the game never waits for the display. Android's compositor still shows whole frames at each refresh, so unlike a PC there is no tearing.

## Memory

The physics world uses under 1 MB. The arena, cars, ball and sounds are all generated in code, and nothing is allocated per frame by the renderer. At launch the arena and the models are each built on their own thread. Most of the memory in use is Android itself and the screen buffers, so lower resolutions help.

## Build

```
NDK=... BUILD_TOOLS=... PLATFORM=... ./build.sh    # APKs for armeabi-v7a and arm64-v8a
./tests/run.sh                                     # physics, mechanics, bot match and frame rate checks on Linux
```

Set `KEYSTORE` and `KEY_PASS` to sign a release. Without them, the build makes a debug key.

## Third-party code

RocketSim (MIT) with its copy of Bullet (zlib) is in `third_party`, with a few changes marked `Boostline`: the arena's length and height, the 200 boost limit, boost pads that give a set amount, and a quicker way to place the arena in the collision grid. Bullet's Apple-only NEON code is also switched off on Android. The font is Barlow Condensed (OFL), stored as a small atlas in `src/font_data.h`.
