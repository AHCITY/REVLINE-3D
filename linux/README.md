# Revline 1.8.0 for Linux

Extract the entire archive into your home folder. Install 64-bit Wine and your graphics driver from your distribution's software manager. Use X11 or a Wayland desktop with XWayland.

Open a terminal in the extracted folder and run **./revline**. On a desktop that allows running executable scripts, you can also open **revline** from the file manager. If the executable permission was lost, run **sh revline** instead.

This package runs the original Windows x64 game through Wine. It targets x86-64 PCs, including Ubuntu, Mint and Arch with GNOME or KDE Plasma. The first launch creates a dedicated Wine environment under ~/.local/share/revline/wine or the equivalent XDG data directory. Upgrades reuse your saves and settings. Keep the game folder together.

- **./revline --manager** starts the optional Windows Manager, which requires a working .NET Framework or Wine Mono environment.
- Online rooms require Microsoft's WebView2 runtime. Treat online play as unsupported on Wine. LAN, controllers and audio depend on your Wine setup.
- **./revline --verify** runs the built-in checks in a writable game folder. Results go to verification/Verification.txt.

See README.md for game modes and Release-1.5.md for controls.
