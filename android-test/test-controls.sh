#!/usr/bin/env bash
set -euo pipefail
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
javac -d "$out" web/src/main/java/{RemoteMotion,FramePace,CursorPath,EpisodeGuide,EpisodeReason,ShelfList,TopBar,EpisodeChange,WatchLabel,PlaybackClock}.java web/{Motion,Cursor,EpisodeGuide,EpisodeReason,TopBar,EpisodeChange,WatchLabel,Progress}Test.java
for suite in Motion Cursor EpisodeGuide EpisodeReason TopBar EpisodeChange WatchLabel Progress; do java -ea -cp "$out" "tv.cove.browser.${suite}Test"; done
mkdir "$out/input"; javac -d "$out/input" input/{Presses,Sticks,InputTest}.java; java -ea -cp "$out/input" tv.cove.input.InputTest
for file in app/src/main/assets/*.js web/src/main/assets/player/*.js web/src/play/assets/page/*.js; do node --check "$file"; done
node test-progress.js
node test-episodes.js
node test-banners.js
if node -e "require('playwright')" 2>/dev/null; then node test-shield.js; else echo 'SKIP page scripts (needs Playwright)'; fi
