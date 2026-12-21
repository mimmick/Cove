# Cove Android test builds

These are reconstructed sources. Run Gradle 9.4.1 with Java 21 from this directory. The launcher restores gallery JPEGs from the verified 0.9.36 release during the build. The first native configuration fetches whisper.cpp v1.7.6. Run bash test-controls.sh and gradle assembleRelease. CI produces unsigned artifacts only.

## Checking the TV

- In Settings open Repository · Versions. Check both catalogs, the installed label, older-version warning and address editor. Leave automatic checks off for manual browsing only.
- Open a series from My List. With the toolbar open press Down, or move to the upper edge in fullscreen and press OK. In fullscreen Menu also focuses CC during playback.
- Select the counter, adjust episodes with Up/Down and seasons with Left/Right. Back cancels and OK saves. Confirm the change in My List after returning. This adjusts tracking only, not the site's video.
- Select CC, accept the one-time 32 MB download and Android permission requests. Try clear English and non-English dialogue. Check the four CC settings and toggle CC off again. Leaving the activity stops capture. Audio stays on the TV. No microphone fallback. Some Android TV versions or playback sources prevent capture.
- The model processes four-second windows. Expect delay and possible dropped speech if the CPU falls behind. Check memory, audio sync, network loss during download, permission denial, repeated toggling, sleep/wake and remote/controller/mouse switching before release.
