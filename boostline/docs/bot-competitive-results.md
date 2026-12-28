# Large-team competitive validation — Boostline 1.25.0

## Method
The target was improved 4v4 and 5v5 performance against Boostline 1.24.0, not a claimed Rocket League ladder rank. Experiments used real Boostline physics, mirrored vehicle lineups and kickoff sides, and independent seeds; no renderer, injected goals or physics advantages. Each final candidate match lasted 300 simulated seconds. The previous candidate’s two-minute benchmark is reported separately, since match length changes the comparison.

The follow-up compared 32 initial squad masks, expanded emergency/rotation/shot-selection masks, multiple value evaluators, heterogeneous profiles, and bounded contact-direction policies. Several promising short-game candidates failed over five minutes: profile 442’s 300-game 4v4 run earned 46.5% of match points. They were rejected. The final selection is policy 815 (profile 31 in 4v4, 19 in 5v5; squad mask 240, touch mask 7). It allows secondary players to evaluate useful directions on their physical contacts rather than applying the intentional-touch assistance exclusively to the first challenger. Every touch retains the original per-contact speed and angular bound. Field roles, passing and keepers remain in place.

## Independent validation: 200 five-minute matches per mode
Draws are half a match point. The table shows the selected policy against the frozen 1.24.0 baseline. This validation is independent of screening, although the results informed the final choice; a separate exact-production policy 255 check uses new seeds.

| Mode | Wins / draws / losses | Match points | Goals new : baseline | Completed passes |
|---|---:|---:|---:|---:|
| 4v4 | 113 / 27 / 60 | 63.2% | 875 : 710 | 58 : 26 |
| 5v5 | 97 / 28 / 75 | 55.5% | 779 : 649 | 64 : 25 |

| Mode | Unnecessary keeper-box crowding | Mean nearest field teammate (uu) | Team pinches | Planned bumper contacts |
|---|---:|---:|---:|---:|
| 4v4 | 7.9% : 21.1% | 2253 : 2340 | 55 : 103 | 83 : 94 |
| 5v5 | 12.4% : 23.9% | 1922 : 1953 | 68 : 99 | 74 : 53 |

The strongest improvement is scoring and avoiding box crowding. Team-pinches and average overall spacing are not consistently improved, and the value of diverse human teammates needs real-world playtesting. No Champ 2 or Nexto equivalence has been established.

## Reproduce
The exact validation rows are in [bot-competitive-holdout.csv](bot-competitive-holdout.csv). Each seed is played twice with swapped sides.

```sh
tests/bot_league.sh
build/botlab/league 4 300 198000 100 815 -1 4 4 0
build/botlab/league 5 300 199000 100 815 -1 4 4 0
# Production policy is ID 255. Independent validation:
build/botlab/league 4 300 203000 100 255 -1 4 4 0
build/botlab/league 5 300 203000 100 255 -1 4 4 0
```

## Optimization and QA
Bounded prediction work and early impossible-route rejection reduce CPU cost without changing game rules. The contact search runs only on qualifying actual contacts, not every simulation tick. The mechanics suite verifies the assist envelope and speed preservation; Linux physics, game and networking checks, real Windows installer/package smoke testing, and Android APK package/ABI/alignment/signature checks are in the paired release pipeline. A physical Android TV device and human playtesting remain outside this validation.
