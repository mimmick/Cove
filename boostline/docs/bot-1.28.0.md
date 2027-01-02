# The bots of Boostline 1.28.0

Mirrored matches of 90 seconds on the real physics, Mythic against Mythic, without a renderer. "Points" counts a win as one and a
draw as a half. Bots against bots only: nobody has measured them against people yet.

| Team size | Matches against 1.27.0 | Points | Goals |
|---|---:|---:|---:|
| 1v1 | 800 | 63.0% | 1379 : 875 |
| 2v2 | 600 | 68.4% | 1034 : 566 |
| 3v3 | 304 | 65.0% | 337 : 179 |
| 4v4 | 304 | 68.6% | 413 : 210 |
| 5v5 | 304 | 67.1% | 444 : 241 |

They also beat 1.26.4, 1.25.0 and 1.24.0 in 1v1, 3v3 and 5v5 (55% to 77%), in smaller samples. Each level takes 60% to 83% of the points
from the level below it, in every team size. In 1v1, 1.27.0's Mythic lost to its own Legend (46%); now it takes 66%.

## What changed

- **The forecast of the ball.** After two seconds of free flight it was typically 198 uu off. The old one had no round edges, no spin and
  far too much rolling friction. Now it is 4 uu off.
- **Hits are pictured before they are made** (`src/strike.h`). The ball's new direction is foreseen to within about 2 degrees.
- **Flights are flown in the head first**, and looked at again on the way. Direct aerials in 1v1 reach the ball 74% of the time, from 48%.
- **Two new value networks**, one for 1v1 and one for teams, learned from matches of the new bots.
- **Kickoffs alone vary.** Every 1v1 kickoff from the same place used to play out the same way. Now the bots draw from the mix of openings
  that no single answer beats.

Per match between equals, 1.27.0 to 1.28.0: pinches .32 to .64 in 1v1 and .80 to 1.17 in 3v3, flip resets 1.01 to 1.02 and .84 to 1.43,
touches in the air 1.95 to 2.83 and 6.06 to 7.83, passes that arrive .20 to .30 in 3v3. Planned bumper shots in 1v1 went from .44 to .35.

Tried without success: tuning 27 of their numbers by self-play (SPSA), and more rounds of learning for the 1v1 network.

The physics, and the help that the bots get with shots and in the air, are as in 1.27.0. Thinking takes two to three times as long as before, 9
to 17 microseconds a tick on the build machine, against 18 for the physics in 5v5.
