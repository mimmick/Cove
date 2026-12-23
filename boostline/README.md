# Boostline

Rocket-car football for Google TV and Android TV. It is one small native program: no game engine, no Java and no asset files.

![Gameplay](docs/gameplay.png)

![The three cars: Scout, Brawler and Wedge](docs/cars.png)

- Matches against bots, 1v1 to 3v3, and free play
- [RocketSim](https://github.com/ZealanL/RocketSim) physics at a fixed 120 ticks a second
- 1.2 MB download for 32-bit ARM. Android 8 or newer
- Works with a gamepad, a keyboard or a TV remote. A gamepad is best
- Wave dashes, flip resets, speed flips, half flips, stalls and ceiling shots all work, with a light that shows when a flip is ready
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
- The arena is generated in code, with wall, ramp, corner and ceiling curves that follow measurements of the standard arena
- The camera has the same sliders. Its distance, tilt and view width change with speed as [measured by Rocket Science](https://rocketscience.fyi/know/videos/camera-settings). Only the floor stops it: it passes through walls and goals, which are drawn as tinted glass from behind. Framing when the ball is high up is tuned by eye

A tick only sees input that happened before it, so the car handles the same at any frame rate. `tests/headless.cpp` checks this at 24, 60 and 500 fps.

Video settings: FPS limit from 30 to 240 or unlimited, v-sync on or off, 540p to 1080p, and anti-aliasing. With v-sync off the game never waits for the display. Android's compositor still shows whole frames at each refresh, so unlike a PC there is no tearing.

## Memory

The physics world uses under 1 MB. The arena, cars, ball and sounds are all generated in code, and nothing is allocated per frame by the renderer. Most of the memory in use is Android itself and the screen buffers, so lower resolutions help.

## Build

```
NDK=... BUILD_TOOLS=... PLATFORM=... ./build.sh    # APKs for armeabi-v7a and arm64-v8a
./tests/run.sh                                     # physics, mechanics, bot match and frame rate checks on Linux
```

Set `KEYSTORE` and `KEY_PASS` to sign a release. Without them, the build makes a debug key.

## Third-party code

RocketSim (MIT) with its copy of Bullet (zlib) is in `third_party`, with one change: Bullet's Apple-only NEON code is switched off on Android. The font is Barlow Condensed (OFL), stored as a small atlas in `src/font_data.h`.
