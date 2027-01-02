# Driftline

A kart racer on light cycles and neon cars, for Google TV and Android TV. It shares its physics, cars and look with [Boostline](../boostline). It is one small native program: no game engine, no Java and no asset files.

![Sixteen racers leave the grid on Bitstream Speedway](docs/race.png)

![A half-pipe with boards that point round the bend](docs/straight.png)

![Modules before another route](docs/modules.png)

![Boosting down a shortcut past the main road](docs/backdoor.png)

![Data sludge on the road](docs/sludge.png)

![A strider coming the other way: drive through between its legs](docs/traffic.png)

![Sparks where a car glances off a light wall](docs/sparks.png)

![Twelve of the 52 tricks](docs/tricks.png)

![The sixteen vehicles](docs/vehicles.png)

![A drift as it builds up, on a car and on a light cycle](docs/drift.png)

![The Arcade Cup](docs/arcade.png)

![The Final Level Cup](docs/final.png)

![Four players on one screen](docs/split.png)

- Four cups of four tracks: Bitstream Speedway, Prism Harbor, Relay Canyon and Skyline Exchange, then Voltage Foundry, Ghost Sector, Helix Tower and Eclipse Core. The Arcade Cup has Toybox Boulevard, Lava Cache, Tilt Table and Titan Yard, the Final Level Cup has Cloud Save, Gear Grinder, Wireframe Woods and Unbeatable. Each can also be driven mirrored
- Sixteen racers, one to four of them people on a split screen. Three speed classes: in the slower two everything runs slower, traffic and hazards too, and every jump still lands where it should. Also single races and time trials with saved records
- **Same Wi-Fi**: races and cups between TVs and Windows PCs in one home network, for up to ten players on up to eight devices, with up to four at each screen, and bots in the rest of the sixteen cars. One device hosts and the others see it in the list. No server, no account and no internet: nothing leaves the network. Whoever comes in the middle of a race takes over from a bot, and a bot takes over from whoever goes. Everyone needs the same version. On a Windows PC that hosts, allow the game if the firewall asks; joining works without. Races with others count for no records. How it works is at the top of `src/online.h` and `../lan/lan.h`, and `tests/test_net.cpp` plays whole races between several copies, with a bad connection too. `tests/cross.cpp` does it between programs built for different systems
- **Join codes**: races and cups with friends in other homes. The host gets a code of five letters and the others type it in. The two connect directly, or through a relay where their routers don't allow that. It needs the small service in `../codes`, and a build made with its address in `CODES_URL`; without one the pages for it are left out.
- At the start, hold the accelerator from the second light on for a start turbo. The engine glows green when it is good and pink and gold when it is perfect, and the sound, the picture and the words say so too. Too early spins the wheels. With automatic throttle, hold boost or OK instead
- Steering answers at once with half of what it has, and the rest follows within about half a second. On the ground it turns about 30% less at speed than in a drift. Once a drift has begun, the stick shapes it: into the bend to draw it tight, the other way to let it run wide. It starts loose and tightens over about two seconds. Hold it for one and a half seconds or more and you leave it with a burst of speed, bigger the longer it lasted. The car shows how far it has got: its paint, the glow at its rear wheels and three lamps on its tail go from white to blue, orange and pink
- Drifting fills the boost meter, and it fills quicker the longer you hold the drift. Pads on the road fill it a good deal faster. Spend it when you like: in a drift it gives about 60% of what it gives on a straight, more in a wide one and less in a sharp one. Speed that nothing keeps up fades slowly, so momentum is worth keeping. In the air it lifts you into a hover, with a little steering
- Go supersonic and your car leaves a low wall of light behind it, though not in the first five seconds of a race: one from a light cycle, two from a car, one behind each row of wheels. Touch one and sparks fly. At an angle you bounce off, a little boost richer and hardly slower. Hit it head on and you spin out and lose modules
- Boost trickles back by itself, but slowly, and an empty meter gives none: drift, use pads and do tricks to fill it. A trick off a ramp gives back a third of what is missing. It shows on the car: a coat of light, wings and rings. There are 52 tricks, from a whip or a tabletop to a twisted double backflip: the faster you hit the ramp and the more modules you carry, the wilder they get. The stick asks for the kind, in six directions, and also swings the car a little in the middle of one. Press again in the air, or point another way with the button held, and one trick runs on into the next, up to three in a jump. There are three quarters of a second between them, and each plays the next note of a chord in tune with the music. Each one more is worth a longer burst of speed on landing
- Data Acceleration Modules, little circuit boards, stand along every track. Each one on board adds pull and a little speed, up to 16: 40% more pull and 5.6% more top speed. A hit knocks half of them out in a ring around the car, for anyone to pick up
- Green pads fill the boost meter while you drive over them. Magnetic chambers pull you through their coils to top speed and spend no boost
- Every track is two to two and a half kilometres long and has one idea that everything on it follows: a drift school, water, leaps, traffic, an assembly line, half-pipes, a climb, and a finale with a bit of all. Long bends are made to be one drift, and some follow straight on from each other the other way. The straights swing and roll, with pads, ramps and kickers along them, so that there is always something to go for
- Every track has other routes, nearly roads of their own: beside the main road, on their side, or above it, with their own bends, pads, boxes and hazards. Most also have a backdoor, a green gate with a narrow way behind it. All of them cut straight across the bends: whoever takes one is through a third to two thirds sooner than on the road. Some open or close with every lap, and the map shows which
- Half-pipes have pads near their rims that throw a car up for a trick, many with a box in the air above
- The outside of many bends rises into a wide bank, most with a kicker at the end that throws a car up for a trick. Boost pads are few: at most one in a bend, and well apart elsewhere. Some slide from side to side, and some lie elsewhere in the second lap. Moving floors carry a car along or slow it down
- Boards as big as cars point round the outside of every sharp bend, signs hang over the road before it, and arrows are painted on it
- A car that is hit whirls about and lands on its wheels, rolling, the way the race goes
- Data sludge slows a car down, but boost carries it across. Some long bends are filled with it on the inside, for those with enough boost to cut the corner
- Hazards: firewalls, worms, corrupted sectors, pop-ups, trojans that pass for Mystery Boxes, process killers, logic bombs, infected freight, and rotors whose arms sweep a whole stretch of road. A virus slows the car and drains its boost. A warning triangle stands over every corrupted sector, dim while it sleeps, blinking yellow just before it breaks up and red while it is broken, and one floats over every trojan
- Platforms that move: decks that rock, ramps on pistons, sliders, and plates that swing up like a drawbridge. And things to stay clear of: hammers that run along their beam and stay low, wipers, tumbling dice and bouncing balls. Stripes on the road show where they go
- City traffic keeps to its side of the dotted line: haulers, tank trains, server stacks and couriers go your way on the right and come towards you on the left. They go all the way round, lap after lap, and never vanish. Some have a ramp at the back, with a Mystery Box or modules on the roof for whoever drives up. Couriers tow a box behind them. Rollers are one enormous wheel, striders walk on stilts with room to drive through underneath, and swarms weave about
- Only the road, its side walls and what stands on it are solid. The underside and edges of a road, the city and the decoration are not
- Mystery Boxes, balls of voxels that will not quite hold together, contain ten items: Data Disc, Tracer, Malware, Light Wall, Cipher Shield, Packet Surge, DDoS, Zero Day, Overclock and Uplink. Discs, Tracers, Malware and Surges also come three at a time. Speed comes most often: about four items in ten are Surges. A DDoS is rare, but floods everyone else for up to 9 seconds. Malware drops behind you, or goes over the cars ahead with the stick forward. You can hold two, and the one you have had for longer goes first. It floats behind the car, for everyone to see. Whoever is invincible throws the city's traffic into the air: it rolls over once, lands on its wheels, shakes itself and drives on
- Button tips show what to press, drawn as it looks on whatever each player holds: an Xbox or PlayStation controller, a keyboard or a TV remote. They follow the buttons you set
- The bots split into two or three packs in every race, usually with the smallest in front and about 3 to 8 seconds from one to the next. No two cars of a race are the same vehicle or the same colour.
- Each bot has its own strip of the road, so a pack and its light trails spread out. Two of the bots are beginners and two are aces. The rest are half and half: rivals who race you for every place, and drivers who are not quite as quick. Who is who changes with every race or cup, and each also has a temperament of its own: the line it takes, how it spends boost and items, and what it risks. They race around the players: a bot that falls behind is slightly quicker, now and then gets a short push and draws slightly better items, and one that gets ahead eases off and draws slightly worse ones
- Two of the bots are your rivals, with an amber mark over them and round their dot on the map. They are about as good as you, stay the same through a cup and keep near you, now ahead and now behind, until the last fifth of the race. Then everybody is on their own. They sit in your slipstream and pull out on the inside, cut back underneath when you come past, and leave you room side by side. They sound their horns and flash their lights when they get past, when you hit them and when they pay you back (Settings, Audio). One more bot keeps you company, whoever is closest. With several players the rivals go round
- Every bot has good and bad spells: in a good one it attacks and shuts the door more often, in a bad one a player in its mirror unsettles it sooner
- Bots drive by the same rules as a player, with the same steering. Before a drift they simulate it a few seconds ahead, and only start one that they can hold until it pays. How they drive was learned from tens of thousands of races rather than set by hand (`LEARNED` in `src/bot.cpp`)
- They aim: a disc is thrown when its way along the road, off the walls and all, would meet somebody. A shield waits until something is coming, and good drivers shut the door on whoever wants to come past, with one move and only on a straight
- Bots plan a way past the cars ahead instead of only swerving, get out of the way of discs, drop something behind them when a tracer is on their tail, and remember for a while who hit them. A player who was just hit is not aimed at again for a few seconds
- On Easy all of them are almost a fifth slower than they could be, on Normal 6%, and on Hard they have a player's speed and no more. On Normal none is a beginner. On Hard about half of the rivals are aces, all are quicker, and they hardly wait for anyone
- They adapt a little to the player, separately on Easy, Normal and Hard: how a race goes, and how the last ones ended, makes them up to 3% quicker or 5% slower and one or two of them better or worse drivers
- On walls and ceilings the road pulls cars towards itself, from far out and harder than the ground does, so a jump there comes back down to it and the camera stays level with it. A cage goes round those parts, by turns wire mesh and glass
- Street lamps, banners, arches, pipes and footbridges stand over the rest of the road. They are only there to be looked at
- Follow another car for a little over half a second and its slipstream throws you forward for a good second, out of a sonic boom of rings and a few cubes
- Keys count when Android first hands them over, which is a frame earlier than usual. A frame starts as late as it can and still be on time, so the picture shows newer input. Show FPS also shows how long a press takes to reach the picture
- Sixteen vehicles that drive themselves, most of them shared with Boostline: Extra Life, Final Boss, Egg Hunter, Level Six, Gatecrasher and Disc Jockey on four wheels, and the light cycles Glowdillo, Third Key, Insert Coin and Glitchzilla on two. Six are one of a kind: Solo Queue is a single giant wheel, Side Quest has a sidecar, Lag Spike is a needle on huge rear tyres, Steam Punk'd is a road roller, Beta Build has no two sides alike, and Rage Quit is mostly tyres
- Seventeen neon colours, set evenly round the colour wheel with two pale ones beside it. In a race all sixteen cars differ, unless players pick the same one
- A little glow round what is to be picked up, driven over or kept away from, most of all what lies flat on the road, and faint lines like an old arcade screen. Those can be turned off under Settings, Video
- HDR on a TV and box that can show it (Android 14 or later), tuned for OLED or for mini-LED under Settings, Video. Black stays black, plain things keep their usual brightness, and what glows gets far brighter than white. It starts switched off, and switches itself off again if races run slowly with it, as not every device can show it at full speed
- *Keep it smooth* makes the picture a little coarser when a race runs slowly because of the graphics chip, and sharp again when there is time to spare. The speed of the game stays the same
- Drones, haulers, rays, cranes, gears, robots, turning blocks, spinning tops and pixel creatures move in the background
- 2.1 MB download for 32-bit ARM. Android 8 or newer

Driftline is a free, unofficial fan project. It contains no files from any other game or film. RocketSim's author asks people not to sell games made with it, so please don't.

## Controls

| | TV remote | Gamepad | Keyboard |
|---|---|---|---|
| Drive | by itself | RB or RT | W |
| Brake, reverse | Down | LB or LT, without the accelerator | S |
| Steer | Left / Right | Left stick | A / D |
| Drift | hold Left / Right in a bend | LB or LT, with the accelerator | Space |
| Boost, hover | Up | A, X or B | Shift |
| Trick, near a ramp's edge, and again in the air for another | by itself, Left / Right for another | LB or LT | Space |
| Use an item | OK | Y | E |
| Throw it behind | Down, then OK | Left stick down and Y | S and E |
| Throw Malware ahead | | Left stick up and Y | |
| Look behind | Menu | Right stick click or View | Q |

Every button can be changed in Settings. The remote also gets steering help, which holds the lane. One player can race with a remote while others use gamepads.

**Several controllers.** Alone, use whatever is at hand: remotes and keyboards always work, and one gamepad drives at a time. Another takes over with a button press once the first is put down. In split screen each player has a device. If one is switched off, the race pauses, and the next free one to press a button takes its place. *Controllers*, in the pause menu and under Settings, Controls, lists everything that is connected, lights up what is pressed, and lets players swap.

## How it works

- The game advances at a fixed rate, apart from drawing: 60 ticks a second, as often as Mario Kart 8 draws with one or two players. Springs and collisions take two steps in each. The physics has a second of its own, which on Hyper passes 1.6 times as fast as ours, on Rush 1.45 and on Cruise 1.25 times: cars go that much faster and still take every bend, ramp and gap on the path it was made for. The picture is a moment between the two newest ticks. The same timed input gives exactly the same drive at 24, 60 and 500 frames a second
- Cars are RocketSim cars on their suspension. `src/physics.cpp` turns gravity towards the road, so loops, wall rides and corkscrews drive like flat ground, and adds the drift, hover and off-road rules
- Three or four players are drawn at 30 frames a second, so that slow TV boxes keep up. The ticks stay as they are
- What a TV's graphics chip has to read is kept small: positions apart from colours, so that it can place a triangle before it reads the rest, points shared between triangles, light worked out ahead for all that stands still, and only the part of the sky that is in view. Depth is thrown away after each frame instead of being written to memory
- What is far away is drawn with less. How far that is goes by how large the picture is drawn: at 540 lines things give way at half of the distance they do at 1080, and either way what goes is about half a pixel wide. Where one version gives way to the next, both are drawn for a few metres, each with some of the pixels in a fine pattern, so nothing is seen to change. A quarter fewer triangles at 720 lines, a third fewer at 360
- There is no bloom pass. Glow is a few triangles of added light, and what stands still has its glow built into the track, so nothing is worked out or sent for it
- HDR is HLG with 10 bits a colour, written straight from the vertex shader, with no pass over the picture afterwards. It is offered only from Android 14 on, as older ones refuse it, and where the screen takes HLG: for one with nothing but HDR10, Android would convert every frame itself. See `src/render.cpp`
- Where the screen shows one picture for every tick, or for every second one, ticks fall into step with the pictures, so that each shows nearly all of what the buttons did in it
- The graphics driver is told only what changes from one model to the next, and models share their pointers: about 350 calls a picture instead of 970
- City traffic with nobody near moves every third tick. Android 13 and newer is told how long a frame may take, so that it picks the right clock speed
- 18 original songs, one for every track and two for the menus, each made for its place: presses that stamp in the foundry, an organ in Ghost Sector, a surf guitar in the canyon, bells in the harbor, a gallop for Unbeatable. Each has an intro, verses, build-ups, a chorus, a break, a solo and a last chorus, played live by synthesised instruments. The band waits on the intro for GO and jumps to the last chorus for the last lap. They are a few kilobytes of text in `src/songs.h`
- Tracks, models, music and effects are generated in code at launch and on the loading screen

## Build

```
NDK=... BUILD_TOOLS=... PLATFORM=... ./build.sh    # APKs for armeabi-v7a and arm64-v8a
./tests/run.sh                                     # driving, wall, backdoor, bot race and whole-game checks on Linux
./tools/art.sh                                     # draws the launcher art, then see tools/make_art.py
```
