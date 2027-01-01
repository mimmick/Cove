# Boostline and Driftline on Windows (experimental)

The same two games as on Android TV, built from the same source. This folder has what only Windows needs:

- `main_windows.cpp`: the window, keyboard, controllers, sound and frame pacing, once for both games. SDL 3 does the window, the input and the sound. ANGLE turns the OpenGL ES that the games draw with into Direct3D 11, so no graphics card needs an OpenGL driver.
- `build.sh`: builds both on Linux with MinGW. For each game it leaves a folder, an installer and a package for the Microsoft Store in `build/out`.
- `try.ps1`: installs, plays and removes a game on a real Windows. `.github/workflows/windows-games.yml` runs it after every change here.
- `installer.nsi`, `AppxManifest.xml`, `msix.py`, `game.manifest`: the installer and the package.

What differs in the games themselves is marked with `PC`, `TV_PC` or `_WIN32`, see `platform.h` in each `src` folder.

## Playing

Windows 10 (1903) or later, 64 bit. Xbox, PlayStation and most other controllers work, up to four of them, or the keyboard. The mouse does nothing.
F11 or Alt+Enter switches between the full screen and a window. Settings, records and `log.txt` are in `%APPDATA%\Boostline` and `%APPDATA%\Driftline`. HDR is not there yet.

Both games have SAME WI-FI in their menu, for matches and races with other PCs and with TVs that run the Android version. Both need the same version of the game itself, which is the number on its main menu there. If Windows asks about the firewall, allow private networks: a PC that hosts needs it.

## Microsoft Store

The `.msix` files are not signed, because the Store signs what it publishes. Windows does not install them by a double click before that: use the installer to try a game.

1. Open a developer account at <https://partner.microsoft.com/dashboard> and reserve the name of each game.
2. Under Product identity, Partner Center shows three values. Build with them:

       BOOSTLINE_IDENTITY=<Package/Identity/Name> DRIFTLINE_IDENTITY=<the same of the other> \
       PUBLISHER='<Package/Identity/Publisher>' PUBLISHER_NAME='<PublisherDisplayName>' ./build.sh

3. Upload the `.msix`. It asks for `runFullTrust`, as every classic Windows program does: say that it is a game made with Direct3D.

In the version from the Store, Settings has one more row, MICROSOFT STORE. It opens the page of the game, for updates and ratings. It finds that page by the name of the package, so there is no number to fill in.
