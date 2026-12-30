# Cove TV

Cove is an ad-free Android TV launcher for apps, games, and local media. It was designed for the first-generation onn. 4K Pro with Google TV.

[Download the latest release](https://github.com/mimmick/Cove/releases?q=home-v&expanded=true)

## Getting started

Download the APK from the release assets and install it on your TV. Open Cove from your apps list. Use the remote arrows to browse and hold OK on a tile to move it, add it to Favorites, or change its category.

To make Cove your home screen, use a launcher tool such as TROYPOINT TV Optimizer and choose Cove TV there. **Settings → Change home screen** shows the same steps. Cove does not change the launcher itself.

**Settings → Start screensaver** opens Cove's own gallery. It also starts when Cove is left idle. The TV's own ambient mode is not changed. Left, right, the wheel or a swipe changes the photo. Play/Pause, X or □, a right-click or a long press pauses it.

## Updates

Cove checks this repository for published releases. In Settings you can check manually, disable automatic checks, or hide startup prompts. Nothing downloads until you choose it, and Android asks you to approve every install.

Settings also has three choices:

- **Cove TV releases** and **Browser releases**: Stable, or Beta to get pre-releases as well.
- **Browser version**: GitHub or Google Play. Choosing the other version offers to switch to it. Each version keeps its own website sign-ins and ad blocker settings.

Android does not allow an older version over a newer one, so after leaving Beta a TV keeps its beta until a newer stable release is out.

## Cove Player

Cove Player is a browser made for a remote, a controller, a keyboard and a mouse. It comes in two versions with the same controls and menus:

- **CovePlayer** uses Mozilla's GeckoView and uBlock Origin, and updates itself from this repository.
- **CovePlayer-Play** is the version made for Google Play. It uses Android System WebView and a built-in ad blocker with the EasyList, EasyPrivacy and URLhaus lists.

Both have the same app ID, so installing one replaces the other. Choose armeabi-v7a for most TVs and arm64-v8a for 64-bit ones.

### Android Player release checklist

Every `player-vX.Y.Z` GitHub release must include both browser editions, signed with the existing Cove release key and verified for both ARM architectures:

- `CovePlayer-X.Y.Z-armeabi-v7a.apk`
- `CovePlayer-X.Y.Z-arm64-v8a.apk`
- `CovePlayer-Play-X.Y.Z-armeabi-v7a.apk`
- `CovePlayer-Play-X.Y.Z-arm64-v8a.apk`

Keep the Play edition APKs on the same GitHub release so Cove can offer an edition switch. Use the matching version number for all four assets. A Google Play submission is a separate publishing step; these APKs are not a claim of store approval.

## Windows (experimental)

`windows/` has early versions of Cove and Cove Player for 64-bit Windows 10 and 11. They use the same pages, artwork, title data and ad blocker as the TV versions, drawn by Microsoft Edge WebView2.

Each app comes in two forms:

- **`Cove-Windows-…-setup.exe`** and **`CovePlayer-Windows-…-setup.exe`** install directly and update from this repository. They are not signed yet, so Windows SmartScreen warns about them.
- **`….msix`** is the package for the Microsoft Store. Updates, Cove's other apps and missing streaming apps open in the Store. Windows installs these files only after the Store, or a trusted certificate, has signed them.

Windows releases use tags that start with `windows-home-v` and `windows-player-v`. The TV apps look for tags that start with `home-v` and `player-v`, so a TV is never offered a Windows file, or the other way around.

`windows/build.sh` builds everything on Linux. It needs the Rust target `x86_64-pc-windows-gnu`, `gcc-mingw-w64-x86-64` and `nsis`. Once the Store has given the apps their names, set `STORE_PREFIX`, `PUBLISHER` and `PUBLISHER_NAME` before running it.

The full episode prompt, the TV guide keys and detection of shows inside other apps are not in the Windows versions yet.

## Cove profiles (development)

Local household profiles and optional Google Drive My List synchronization are documented in [Cove sync setup](cloud/README.md). The owner must configure Google OAuth and deploy the separate Cloudflare Worker before cloud pairing can be tested.
