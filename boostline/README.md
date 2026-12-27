# Boostline

Rocket-car football for Google TV and Android TV. It is one small native program: no game engine, no Java and no asset files.

![Gameplay](docs/gameplay.png)

![The sixteen vehicles: Extra Life, Final Boss, Egg Hunter, Level Six, Gatecrasher and Disc Jockey, the light cycles Glowdillo, Third Key, Insert Coin and Glitchzilla, then Solo Queue, Side Quest, Lag Spike, Steam Punk'd, Beta Build and Rage Quit](docs/cars.png)

![Four players on one screen](docs/split.png)

![The second arena, Last Level](docs/last-level.png)

- Two arenas with the same field. Eclipse stands in a dead city under a black sun. Last Level has the look of Driftline's Arcade Cup and Final Level Cup: gates to the next levels behind the blue goal, the core of the game behind the orange one, clouds with too few pixels and old arcade creatures floating about. Only the one you play in is in memory
- After a goal you see it again from the camera of whoever set it up, scored it and nearly stopped it. Jump skips it, and Settings > Video turns it off
- Points as in Rocket League, with a scoreboard after the match: goal 100, assist 50, save 50, epic save 75, shot 10, centre 10, clearance 20, touch 2, and extras for overtime goals, hat-tricks and fancy shots. A target on the back wall gives 20, all three 25 more, and a parry 20. The goalkeeper gets 20 for a save and 30 for an epic one
- Matches against bots, 1v1 to 3v3, at four levels. Bots rotate as a team: one challenges, one supports for the pass and one covers the goal. The one on the ball passes when a team-mate is better placed, ahead of them, and they run onto it. In the air they push early, then feather the boost, and go for a second touch. While they boost in the air, and only then, they may push themselves sideways a little, by 4% of what the boost gives on Rookie, 8% on Pro, 11% on All-out and 15% on Legend, and less the nearer that is to the way the car faces. On the ground they feather the drift button for tight turns, sooner and harder with each level. They also hold it after an awkward landing, so that the car keeps its speed while the nose comes round, and land in a wave dash when they are going the right way. They go for a pinch first, then a purple shot, a flip reset, a gold shot and a red one, more often and more cleanly the higher the level. When you have the ball they shadow you, staying between it and their goal until a touch gets away from you. When one hits the ball, its new direction is bent towards the intended one, by at most 10 degrees on Legend and 2.5 less with each level below, and by twice as much for a pass to a person. They look for that pass more often than for one to another bot. After a flip reset they flip into the ball at once. Thirty times a second they work out where the ball will be over the next 3.6 seconds, bounces included, which is within a tenth of its radius 0.2 seconds ahead. For a ball on or near a side wall they drive up to it instead of spending boost on an aerial, and jump off the wall if it is just out of reach. The speed stays what the hit made it. They adapt a little to how well you play, and use the wall bumpers for a breakaway when you overcommit. `tests/train_bots.cpp` taught them their ground shots on the real physics
- Boosting while supersonic leaves a wall of light standing for four seconds. Opponents who hit it are demolished and team-mates bounce off it, so the bots jump over walls, lay them across your path and guard their boost. A light cycle leaves one wall, and a car two lower ones, behind its rows of wheels
- Split screen for two to four players, against each other or together, with bots in the empty places. On the join screen everyone presses a button on their own controller, then picks a car and a team. The views always fill the whole screen
- Free play with four ball drills: a lob, a ball on the roof, a pass and a shot to save
- [RocketSim](https://github.com/ZealanL/RocketSim) physics at a fixed 120 ticks a second
- 1.3 MB download for 32-bit ARM. Android 8 or newer
- Works with a gamepad, a keyboard or a TV remote. A gamepad is best. Every menu works with each of them, and you can switch from one to another at any moment
- With several gamepads connected, a match for one listens to one of them at a time. In split screen each has a car of its own. If one switches off, the game pauses until it is back or another device takes its place
- Settings > Controls > Connected controllers lists what the TV reports, and lights up whichever one you press
- Wave dashes, flip resets, pinches, speed flips, half flips, stalls, ceiling shots and squishy saves all work. Flip resets are a little easier than in Rocket League: the wheels are drawn to the ball very slightly, two of them on it are enough, and the car and the ball then part by a touch. Pinches are much easier: a car that flies at a ball near a wall is drawn onto the line from up to eight metres away, and any squeeze against a wall, the floor or the ceiling fires it out, even off-centre or a moment late, green and crackling, with a red marker where it will hit next. A clean wave dash sounds like a blade being drawn. Powersliding slowly refills boost, and so do driving on the ceiling, by 14 a second, and simply being in your own half, by 8 a second, as long as you aren't boosting. A fast ball draws a burning tail behind it. A flip reset sends a shock wave out from the point where the wheels met the ball
- The ball is a shell of drifting light, in the colour of the team that touched it last. Well-timed shots colour it, and the car, as in Rocket League Sideswipe, and hit a little harder: red for a flip into it (10%), purple for a jump off it with the wheels or a hit with the underside (20%), gold for a flip that meets it with the tail (35%)
- A flip reset puts an aura round the car and adds 30% to its hits, until the flip it brings is over or the car lands
- Sixteen pinball bumpers that only the ball runs into. Cars drive straight through them. Each side wall has five: one near the ceiling in the middle, and on either side of it a high one and a low one by the corner. They are flat holograms that you can see through, and purple rings pulse out of them. They work without a touch: the ball only has to come over one, or up to an eighth past its rim, with less than its own height between them. They send the ball off 80% faster, in an arc that meets the backboard halfway between the crossbar and the top of the wall, at the end it was heading for. A slow ball gets as much more as it needs to arrive, and off one of the outer bumpers it goes for the near end. Six blue ones on the floor, two on the halfway line and one in front of each corner boost, send it up to one ball short of the ceiling, with half of the speed it had along the floor, so that it comes down somewhere new
- A BOOMER hangs from the ceiling above each goal. It doubles the next hit, or demolishes the next opponent you bump at any speed. Its ten seconds start to run 3 seconds after you take it, and it blinks for the last three. While you hold one, your car is 35% bigger, hitbox included. Picking it up fills your boost, and drops you off the ceiling at once if you are on it
- A red shot with a BOOMER makes the ball dangerous for up to six seconds. It demolishes any opponent it touches and rolls on, unless they flip into it at the last moment, which parries it. It is over at the first thing the ball meets after that hit: a car, a wall, the floor or a bumper. A red marker shows where it will land
- Each goal has a goalkeeper's box, as in Rematch: the painted box, which reaches a third of the way to the halfway line, and the back wall above it. Its floor and wall are lit in the team's colour, and any part of a car over the line is in. The car of the defending team that is farthest back in there keeps goal until it leaves the box, even if a team-mate drops back further, in an enchanted glow that is only a ring on the ground in your own view. Its boost never runs down, it has two jumps or flips in the air, and a ball that it touches in any way, flips included, sticks to it for up to six seconds, even over the line without a goal. With the ball it can fly out of the box and stays the goalkeeper, endless boost included, until it throws the ball, the time is up or a wheel touches anything out there. The next flip flings the ball the way you face and flip
- Boost refills slowly anywhere in your own half: your car glows green with rings of light climbing over it, and the ten boost arrows in the corner turn green. It also refills while your wheels are on the ceiling. Driving fast along it keeps you up there for about two seconds, and a slow car drops off almost at once
- Three targets sit on each back wall, a big one above the crossbar and one on either side of the goal by the corner, flat like the bumpers. A team that sends the ball into all three on the wall it attacks overloads the other one: each of its cars gets 50 boost, burns all it has flat out and can't brake, then needs six seconds to reboot, with half the throttle and no boost
- Synthwave sound: a drone with arpeggios and airy leads that change section by section, lightly crushed effects in a big hall, and a crowd that reacts to goals and saves by how fast the ball was, and to flip resets, ceiling shots, pinches, wave dashes, hard shots, near misses and demolitions. Each has its own volume. Music plays in the menus and in free play, and in matches too if you switch it on
- Every button can be changed, with camera, sensitivity and deadzone sliders

Boostline is a free, unofficial project. It is not connected to Psyonix or Epic Games and contains none of their files. RocketSim's author asks people not to sell games made with it, so please don't.

## How a frame works

`src/main_android.cpp` does the same four things in order, every frame:

1. Wait, if an FPS limit is set
2. Read input, with the time each press happened
3. Run every 120 Hz physics and controls tick whose time has begun
4. Draw the present moment inside the newest tick, once for each view

Most of this is about delay. The newest tick already contains what you just pressed. With v-sync on, a frame starts on the display's own beat, as late as it can while still being finished in time, and earlier again if that ever costs a frame. With v-sync off, a frame that would only wait for the graphics chip starts later instead. On Android 11 and later stick movements come in as they happen, not once per refresh. Buttons skip the detour through the on-screen keyboard. At most one frame ever waits for the graphics chip. The sound buffer starts small and grows only if the device can't keep up. The app also asks the TV for its low-latency game mode, on TVs that let apps do that.

## How close it is to Rocket League

- The car physics are RocketSim's. Extra Life uses the Octane hitbox, which the Fennec shares. Final Boss has the Dominus one, Egg Hunter the Plank, Level Six the Hybrid, Gatecrasher the Merc and Disc Jockey the Breakout. The two-wheeled light cycles use them too: Glowdillo the Breakout, Third Key the Octane, Insert Coin the Hybrid and Glitchzilla the Dominus. They lean into bends, but only for the eye. The last six are oddities: Solo Queue has a single wheel and the Breakout hitbox, Side Quest a sidecar and the Hybrid one, Lag Spike the Dominus, Steam Punk'd the Merc, Beta Build the Plank and Rage Quit the Octane. Driving, turning, boost, flip and air rotation numbers are within 1.5% of published measurements ([driving and dodges](https://github.com/samuelpmish/RLUtilities), [throttle](https://callumdevlin.github.io/ProjectPages/rlbot/ground-kinematics/)). `tests/test_mechanics.cpp` checks each one, then performs every mechanic with controller input. Air rotation follows RocketSim's constants, which are about 6% stronger than RLUtilities' older fit. Steering is nudged by up to 1% so that it agrees with both RocketSim and the published table
- The arena is generated in code. Its wall, ramp, corner and ceiling curves follow measurements of the standard arena, but it is 38% longer, about 20% narrower and 33% taller, and slightly angled: the middle third of each side wall is flat, the rest of it leans in by 6 degrees and the walls beside the goals by 8, so both lead the ball to the middle, and every seam is rounded, with goals 33% taller. Every edge inside a goal is ramped, so you can drive up its walls and along its roof
- A flip can be used for 2.75 seconds after a jump, instead of 1.25
- A car holds up to 200 boost instead of 100, used at the usual rate. Big pads still give 100. There are eight on the floor and one halfway up each side wall. Six on the ceiling fill the whole tank
- Bots of one team tell each other where they are going. They cannot know that of a person, so they work it out from how the car moves, turns and boosts and how likely it is that you go for the ball, and all share that one guess. If you go, they leave it to you and get ready for the pass
- Whoever has had its go comes back to the post away from the ball, by way of a boost if one is near, and the bot that was there moves up. They also turn back when they are low on boost, badly placed, or a team-mate is in a prime position. Now and then they first steal a big boost from the other half, or demolish someone
- Every bot defends half a level better than it attacks. In goal they use the endless boost to drive, flip or fly into a shot. The help that bots get with their hits and in the air shrinks the faster and the higher they are, except in defence
- Bots know that left goes at kickoff. All-out and Legend sometimes play a Spanish one: the first car just misses the ball so that you hit it to its team-mate, and goes for your last man
- After a goal, gravity is off for 4 seconds before the replay, or for 5.7 if replays are off
- Small pads give 36 boost instead of 12. The 32 of them lie along two broken curves from goal to goal, with a run by each side wall at the halfway line, instead of Rocket League's pattern. Every pad is a green battery
- The camera has the same sliders. Its distance, tilt and view width change with speed as [measured by Rocket Science](https://rocketscience.fyi/know/videos/camera-settings). It holds its heading when it looks steeply up and through back flips. Only the floor stops it: it passes through walls and goals, which are drawn as tinted glass from behind. Framing when the ball is high up is tuned by eye

The physics never depend on the frame rate: the same timed input gives exactly the same drive at 24, 60 and 500 fps, which `tests/headless.cpp` checks. An input that arrives while you play can take effect one tick (8 ms) earlier or later.

Video settings: FPS limit from 30 to 240 or unlimited, v-sync on or off, 540p to 1080p, and anti-aliasing. With v-sync off the game never waits for the display. Android's compositor still shows whole frames at each refresh, so unlike a PC there is no tearing. "Keep it smooth" lowers the resolution a step by itself when the graphics chip can't keep up in a match.

HDR is off until you pick OLED or Mini-LED, and needs Android 14 and a screen that takes HLG directly. The colours are turned into HLG at the corners of the triangles, so it costs no extra pass. The resolution stays as it is while HDR is on, because changing it makes a TV start HDR anew, with a flash. If a match gets too slow with it, HDR turns itself off and says so.

What keeps the sound light: it is made in short blocks, one part after another, and a part that cannot be heard costs nothing. During a match it takes about 180 instructions for each sample on 32-bit ARM. `tools/profile.sh` plays matches on a PC and shows how long each part of the game takes.

What keeps drawing light: the arena and the city are cut into pieces, and those out of the picture are skipped. The arena is drawn with about half the pieces that the cars drive on. Each vehicle has three versions, and the one far away has its wheels in the same mesh. Outlines have corners of their own. All in all a frame has about 60% fewer points to work out than in 1.12.0. Light on what never moves is worked out while loading, so neighbouring triangles share corners. Positions come in a stream of their own, which suits the tile-based chips in TVs. In the physics, each car keeps the few triangles around it for its wheels.

## Memory

The physics world uses under 1 MB. The arena, cars, ball and sounds are all generated in code, and nothing is allocated per frame by the renderer. At launch the arena and the models are each built on their own thread. Most of the memory in use is Android itself and the screen buffers, so lower resolutions help. A goal replay takes 55 KB: 7.5 seconds, 40 pictures a second, 184 bytes each. The interface and the moving parts of the world share one piece of memory, since they are never needed at once, and only one arena is kept.

## Build

```
NDK=... BUILD_TOOLS=... PLATFORM=... ./build.sh    # APKs for armeabi-v7a and arm64-v8a
./tests/run.sh                                     # physics, mechanics, bot match and frame rate checks on Linux
```

Set `KEYSTORE` and `KEY_PASS` to sign a release. Without them, the build makes a debug key.

## Third-party code

RocketSim (MIT) with its copy of Bullet (zlib) is in `third_party`, with a few changes marked `Boostline`: the arena's length, width and height, the 200 boost limit, a longer flip timer, boost pads that give a set amount, a pad that lies on a wall, cars that can't take boost or that demolish on any bump, and a quicker way to place the arena in the collision grid. Bullet's Apple-only NEON code is also switched off on Android. The font is Barlow Condensed (OFL), stored as a small atlas in `src/font_data.h`.
