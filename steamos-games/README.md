# Boostline and Driftline for SteamOS x86-64

Extract the whole archive in Desktop Mode. Open Install Cove Games.desktop and approve the launch prompt. Select Install. No administrator password is required. If your desktop opens a text editor, enable Allow executing file as program in Properties or run `bash data/install.sh` from the extracted folder. You can delete the extracted folder after installation.

In Steam choose Add a Non-Steam Game and select both games. If needed browse to ~/.local/opt/Cove-Games and select each executable. Leave forced compatibility off. Use the Gamepad layout on each controller. In Split Screen press A or squeeze and release RT/R2 on each controller. Check the separate player cards before readying up. If Steam maps both controllers to keyboard keys, change both layouts to Gamepad.

The games use system OpenGL ES 3, with curl for online room codes. Settings and logs use SDL per-user data directories. Rerun the installer to update. This package does not replace the Cove launcher or Player.
