# Bot AI training candidate — December 28, 2026

Base: Boostline 1.24.0 (e55ec1c4ed66713f45904014a62216cfde5cf204).
This records the initial development candidate, before the full-length large-team competitive follow-up. See [large-team validation](bot-competitive-results.md) for the updated policy and results.

## Training
- Compared 32 tactical profiles and two additional learned value evaluators in real Boostline physics, with mirrored starts and seeds.
- Two explicit recursive large-team tournaments ran 1,080 4v4 and 1,200 5v5 matches. The 4v4 incumbent changed from profile 31 to 19 to 51, while the 5v5 tournament retained 31; those evaluations preceded the final keeper redesign, so profiles were screened again afterward.
- General next-goal evaluator: 320 simulated matches, 63,058 training / 9,111 holdout records, 86.9% accuracy after int8 quantization on the next scorer within eight seconds. Mixed-team evaluator: another 320 matches focused on 4v4/5v5, 78,434 training / 11,288 holdout records, 88.4% on its own test data. These percentages are prediction accuracy, not win rates or RL ranks. The original model was not uniformly beaten; the production selection uses the general model in 1v1 only. Both new models are available for future league iterations.
- Rejected a permanent keeper and an overly restrictive sweeper: they lost too much offensive pressure. Soft defensive box reservation, emergency help and dynamic support separation retain normal field rotation.
- Final production profiles (1v1 through 5v5): 25+general net, 22, 19, 31, 19. The ground pace cap applies only to sub-Legend bots, changing controls rather than physics.

## Initial candidate: Legend vs frozen 1.24.0
Mirrored independent seeds. The 1v1/2v2 full-length series used the frozen earlier binary (no later top-tier behavior changes for these sizes); 3v3–5v5 used the final top-tier logic before lower-tier pace calibration, which does not affect Legend. W/D/L is new bot vs original. The 1v1/2v2 series has 300 five-minute games per size; the 3v3–5v5 series has 150 two-minute games per size. Do not compare raw goal totals between sizes at different durations.

| Mode | W/D/L | Goals new : old | Completed passes | Team pinches | Planned bumper contacts |
|---|---:|---:|---:|---:|---:|
| 1v1 | 144/33/123 | 1754 : 1605 | — | — | 215 : 77 |
| 2v2 | 139/42/119 | 1451 : 1359 | 63 : 39 | 88 : 85 | 316 : 131 |
| 3v3 | 62/32/56 | 225 : 218 | 22 : 6 | 20 : 22 | 54 : 36 |
| 4v4 | 53/43/54 | 200 : 206 | 15 : 8 | 19 : 20 | 37 : 18 |
| 5v5 | 55/37/58 | 182 : 186 | 21 : 3 | 20 : 29 | 31 : 6 |

The largest-team candidate produces more completed passes and intentional bumper contacts, but has not yet established a decisive competitive advantage. Executed team-pinches need further improvement in larger teams. The decline in unnecessary crowding is strong, but mean nearest field-player distance has not improved consistently against the original. The keeper elects a stable identity and protects its box during pressure, not at all times.

| Mode | Unnecessary box crowding new : old | Actual keeper occupancy new : old | Field-player mean nearest neighbor new : old (uu) |
|---|---:|---:|---:|
| 3v3 | 3.6% : 10.1% | 49.4% : 52.3% | 2872 : 2940 |
| 4v4 | 7.5% : 20.9% | 57.1% : 59.7% | 2240 : 2336 |
| 5v5 | 11.9% : 25.0% | 58.0% : 64.4% | 1931 : 1926 |

Crowding = samples with a keeper, at least one other car in its box and the ball outside that box. These are percentages of all sampled ticks. Keeper occupancy is actual physics assignment, not an internal intention.

## Mixed teammates and human-like controller proxies
Final binary, 240 mirrored 90-second matches across 3v3–5v5 (40 per size and mix). Each side uses the same mixture rules. Mixed bots have different tactical profiles and difficulty levels; mix 2 includes independent player-like controllers that do not announce their plans. These are **not** playtests with human subjects.

| Mode | Mixed-model W/D/L | Mixed with player proxy W/D/L |
|---|---:|---:|
| 3v3 | 22/3/15 | 13/11/16 |
| 4v4 | 13/14/13 | 16/13/11 |
| 5v5 | 14/10/16 | 12/12/16 |

## Difficulty
Final binary, 600 mirrored 75-second matches, 30 per adjacent pair per team size. Higher level is candidate; draws count as half a point. The designed driving/decision progression is convex, not a proven exponential rating curve. Higher tiers earned a majority of points in 18 of 20 size/pair comparisons, tied one (5v5 tier 4 vs tier 3) and lost one (1v1 tier 2 vs tier 1); sample sizes are small. See CSV for full results.

## QA and reproducibility
- Native mechanics suite: 0 failures. The controlled 3v3 defensive scenario retained the elected keeper in all six trials and replaced it after demolition in all six. Controlled 5v5: keeper was alone in the box and field players met the spread threshold on all 139 measured ticks.
- Physics suite: all checks passed, including 400 random shots staying within the arena. Physics changes are test-only seeding behind BOOSTLINE_TEST.
- Simulated opponent/player adaptation checks: bots yielded to actively challenging human-designated teammates and covered inactive ones in the existing controlled test (100% in both checks).
- Unavailable in this environment: Android/TV device, Android NDK and signing tools, renderer/network test dependencies. No signed APK or paired Windows release. Real players and calibrated competitive opponents must be tested before claiming Rocket League Champ 2 or Nexto equivalence.
- [CSV summary](bot-league-summary.csv) includes all 1,890 reported held-out matches. Training, candidate screening and rejected iterations are separate from these results.
- Seeds: 41000–41149 (1v1/2v2), 70000–70074 (3v3–5v5), 97000–97019 (mixed), and 93000–93014 (adjacent difficulty). Each seed is played on both sides.
- Binary SHA256: final version used for mixed and tiers: f909169f9ca56afa900ba0251c9e690e3d132e2611bef1b895fd1e3c05b24a2a. Top-tier 3v3–5v5 binary: 7831bcfd963d3e9859137046a9f11d2a8279f34c54d07d2aa49761dfb4c583d5; 1v1/2v2 binary: 54cf5b4c5bf58c1228109b7c016b40b544623f020293bcda2dab016a6bf8e099.
- Release gate: new isolated 300 five-minute games per team size, platform/device QA, full mixed-policy and human playtests, and a stronger large-team win rate before marking the candidate ready.
