# Cove Android test builds

These are reconstructed sources. The launcher and the Google Play player also need Rust with the armv7-linux-androideabi and aarch64-linux-android targets. Run Gradle 9.4.1 with Java 21 from this directory. The launcher restores gallery JPEGs from the verified 0.9.36 release during the build. Run bash test-controls.sh and gradle assembleRelease. CI produces unsigned artifacts only.

## Two versions of Cove Player

`web/` builds the player twice from the same controls, menus, controller and episode code:

- `github` uses GeckoView and uBlock Origin. Its homepage is FMHY and it updates itself from this repository. Release files are named CovePlayer-X.Y.Z-ABI.apk, because both updaters look for exactly that.
- `play` uses Android System WebView and the ad blocker in `web/src/play` (Rust, tested by `cargo test` there). It starts on a local page, has no updater or installer and opens Google Play for updates. Release files are named CovePlayer-Play-X.Y.Z-ABI.apk. `gradle :web:bundlePlayRelease` makes the bundle that Google Play wants.

Only `Engine`, `Edition` and `PlayerUpdater` differ between them. Put anything a person can see or press in `web/src/main`, so both get it. They share one app ID and key, which Cove TV checks, so installing one replaces the other. Raise versionCode for both at once.

Repeat every player check below on both. `node test-shield.js` checks the page scripts of the `play` version, and `-Pemulator` adds x86 builds for an emulator.

## Checking the TV

- The pre-release box on a GitHub release decides its channel: ticked is Beta, unticked is Stable. Tags and versions never have a suffix. In Settings switch Cove TV releases and Browser releases to Beta and back, and check that pre-releases appear only on Beta. Switch Browser version both ways with the same version installed, and check that it cannot go to an older one. The browser's own Updates menu has its own Stable or Beta choice.
- In Settings open Repository · Versions. Check both catalogs, the installed label, older-version warning and address editor. Leave automatic checks off for manual browsing only.
- Open a series from My List. Resume one near its end, both playing and paused, then open the next episode and check the prompt. Tick Autoplay and check the ring. Move the cursor to the upper edge, select the episode and check Up and Down for episodes, Left and Right for seasons, OK to save and Back to cancel. Check the large next-episode prompt. Confirm that toolbar Down returns to the page.
- Open Games before Boostline and Driftline are installed. Each tile shows Download and appears nowhere else. Install each from its tile, then check that Download is gone, the tile opens the game and it also appears on Home. With an older game installed, Check for updates must list it. Boostline uses game-vX.Y.Z tags, Driftline uses driftline-vX.Y.Z, and files are named NAME-X.Y.Z-ABI.apk. To offer another game, add it to GamePackage.ALL, add its banner and list its package in the manifest queries. Never mark a game release as the latest one, because the README links to the latest release.
- While a heavy page loads and while a video plays, hold each arrow and tap it. The cursor should glide at an even speed, never leap after a hitch, and stop when the key is released. Repeat with a gamepad stick. On Android 10 and later the cursor has its own screen layer: check that it stays above the page and the playback strip, below dialogs, disappears at the top edge, when idle and with a mouse, and returns after leaving and reopening the app.
- Open Settings, Sports banner and Movies & TV, then Timeframes in each. Change every row and check that the banner follows. Restore standards must reset only that banner.
- Follow a team that plays within two days. After a few seconds on the sports banner its next game should say Confirmed. During a game the score should refresh every 30 seconds while the banner is selected and every minute otherwise.

- Connect two controllers and a remote. Hold a direction on one while the others rest, tap and unplug. Only the device in use should lead, and each OK should count once. The hints below the grid should name the buttons of the device used last.
- Open every popup in both apps and answer it with a remote, an Xbox and a PlayStation controller, a keyboard, a mouse and a finger. ✕ or A accepts, ○, B, Esc or a right-click goes back, and L1 and R1 page through lists. The first OK must work without moving first.
- In Cove Player, press play/pause, rewind and fast forward on a remote and a keyboard. In a full-screen video, X or □ pauses, L1 and R1 skip 10 seconds, and Y or △ does nothing.
- On a touch screen, pull down from the top edge in Cove Player to open the controls. Enter an episode with the number keys and with the wheel.

## Banner data

ScoreFeed.java holds every address. Dates come from separate publishers and verify.js compares them: Rotten Tomatoes and Metacritic for movies, Metacritic and TVmaze for TV, ESPN and TheSportsDB for games. Refresh times in feedHours and scheduleTtl are set to keep daily data low, so check download sizes before adding a source or shortening one.

## Keyboard
- Click the address field with a mouse or press Xbox A in it to reopen the Android keyboard. Check D-pad and A on keys, B to dismiss, mouse typing, then use physical arrows, Backspace, Ctrl+A and Enter. Repeat on a website text field. Check pointer movement resumes after dismissal.
- Episode detection: `test-controls.sh` runs the title and answer cases. `node test-pages.js` prints what the player reads from streaming-style pages (needs Playwright); pipe it into `EpisodePageTest`, compiled together with `WatchLabel`, `EpisodeGuide`, `ShelfList` and `EpisodeGuideTest`. On a TV, open a series from My List on a page that names another episode, one that names another saved title, and one that names nothing, and answer each question. My List should change only as answered.
- In a page wider than the screen, hold Right at the right edge. The page should move on to the right.
