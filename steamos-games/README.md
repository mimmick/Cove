# Boostline and Driftline for SteamOS x86-64

Extract the whole archive in Desktop Mode. In the extracted folder open a terminal and run `bash install.sh`. This installs per-user application shortcuts. No root access or changes to SteamOS are needed. The games can also run directly from the extracted folder. Keep the bundled SDL library beside them.

In Steam choose Add a Non-Steam Game and select both games. If needed browse to ~/.local/opt/Cove-Games and select each executable. Leave forced compatibility off. Use the Gamepad layout on each controller. In Split Screen press A or squeeze and release RT/R2 on each controller. Check the separate player cards before readying up. If Steam maps both controllers to keyboard keys, change both layouts to Gamepad.

The games use system OpenGL ES 3, with curl for online room codes. Settings and logs use SDL per-user data directories. Rerun the installer to update. This package does not replace the Cove launcher or Player.
