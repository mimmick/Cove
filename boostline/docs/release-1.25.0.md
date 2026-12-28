## Boostline 1.25.0

- Reworked bot tactics, interception, passing decisions, team pinches and bumper attacks.
- More noticeable difficulty progression; bots adapt to teammates with different policies.
- Adaptive goalkeepers and protected boxes in 3v3–5v5, with better high-player-count support spacing.
- Stronger 4v4 and 5v5 results in independent five-minute validation: 63.2% and 55.5% of match points against the original 1.24.0 bots (200 matches per mode, draws count half).
- Reduced unnecessary AI prediction work; bounded contact-direction search and emergency keeper support.
- Improved Windows and Android builds from the same source.

### Downloads
- Android TV / Google TV (32-bit): armeabi-v7a APK.
- Android TV (64-bit): arm64-v8a APK.
- Windows 10/11 x64: Windows 0.3.1 installer (experimental).

Android APKs use the existing Boostline signing identity. Driftline is unchanged. This release does not claim a Rocket League competitive rank. See [the large-team competitive validation](boostline/docs/bot-competitive-results.md) in the source tree for tested results. Team pinches and average field spacing are not consistently improved; real-player and physical Android TV testing are still needed.
