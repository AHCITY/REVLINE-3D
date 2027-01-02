# Revline

### Troubleshooting mods

In Content Manager, open **Health → Check library**. Check the current enabled group first. A previous failed launch may still be visible after the problem is fixed. A damaged launch cache can be moved out of Packages while the game is closed. Keep your actual mod folders and enabled.txt. Use **Refresh** and run the check again. Use **Copy** to send a package author the diagnostic.

### Personalization

Choose **Settings → Default camera → Free Mouse Orbit** or cycle the camera while driving. Move the mouse to orbit the primary car. The view returns after five idle seconds. In **Settings → Vehicle**, adjust chase and orbit offsets in 5 cm steps, reset the framing, or disable auto-centering.

Master and Engine are in Settings. Music, Traffic, Weather and Effects are in Vehicle. Click a bar or use left and right. In **Content Manager / Settings / Appearance**, choose a local background, adjust opacity or reset it. Workshop / Music (close any open project) replaces music across modes and accepts MP3, WAV, OGG Vorbis and FLAC (mono or stereo, 8–96 kHz, up to six minutes and 80 MiB). Restart the game to hear the change. Reset restores the built-in soundtrack. Personal media stays in the Manager data folder.

Kaido Raijin RS is installed disabled on first import. Existing copies and activation choices are preserved.

Race through six coastal districts from sunset into rain. Chain close overtakes for a higher score, drive solo, or share the highway with up to three friends in local split-screen.

**[Download Revline 2.4.0](https://github.com/AHCITY/REVLINE-3D/releases/latest)** · Windows x64 and native Linux x86-64 · [Multiplayer guide](Multiplayer.md)

[![Kestrel R in the rain at Inner Harbor](docs/screenshots/harbor.webp)](docs/screenshots/harbor.png)

Extract the full archive and run **Revline.exe** on Windows or **./Revline** on Linux. Choose Endless, 90-Second Rush or Practice. Use a keyboard, controllers or both.

**Multiplayer** supports two to four PCs over LAN or online. Compete individually or drive for a shared score. For local play, choose **Split screen**.

## Customize your drive

Content Manager preinstalls the ten bundled example mods without enabling them. Choose Courier Six in the Library to try the truck, then press V while driving to cycle to the cockpit.

Select **Settings → Handling difficulty** before driving. Medium keeps the previous Sport handling. Easy adds assistance and Hard reduces it. In multiplayer the host sets handling for everyone.

Open **Content Manager → Workshop → Livery Editor** to add PNG artwork to your car. Orbit and zoom to inspect the game model. Switch to a panel to position artwork, adjust opacity, copy it to the opposite side or reorder layers. Ctrl+Z and Ctrl+Y undo and redo edits. Choose Apply to save. Restart the game to load it. Export and share editable designs with players who have the same car. See [PNG liveries](Modding.md#png-liveries-in-api-3) for limits and projection details.

## Graphics and desktop integration

Choose **High** for batched scenery, bloom and color grading. **Ultra** also enables PBR materials, wet-road reflections and volumetric light on supported hardware. Use **Settings > Display** for individual controls. Low and Standard skip these effects. For driver troubleshooting, set the environment variable `REVLINE_LEGACY_GL=1` before starting the game.

The Linux build supplies separate window icons. Run `./install-icons.sh` once from the extracted folder for application menu and Wayland icons, without sudo. Repeat after moving the folder. The launchers use the current user’s XDG data directory.

See [Modding.md](Modding.md) for API 3 HUD and patch support and the API 2 cockpit and popup controls. Try Ember GT, Pit Panel, Drive Monitor, Trail Balance, Needle Run and Paddock Panel from the examples folder. For a patch, choose Workshop > Patch Update and open examples/patches/speed-watch.rvpatch.

## Content Manager preferences

In Settings, select a typeface available on your computer or use the folder button to choose a standalone TrueType file (up to 8 MiB) in a system or user font directory. Custom fonts stay on this computer. Preferences include larger text, higher contrast, reduced motion, lighter thumbnails and double-click behavior. The Manager loads previews as needed.

## On the highway

[![Cockpit on Breakwater Coast](docs/screenshots/cockpit.webp)](docs/screenshots/cockpit.png)

[![Four-player split screen](docs/screenshots/split-screen.webp)](docs/screenshots/split-screen.png)
## Sound

Dynamic audio blends real engine recordings with throttle, gear, weather and camera effects. Choose **Settings → Vehicle → Sound engine → Classic 1.7** for the original mix.

## Mods

Open **RevlineManager** to preview and enable mods, then select **Play**. Seven examples include two cars, a highway, a weather variant, two instrument layouts and a performance preset. Opening **Revline** directly always starts the original game. Modded scores are saved separately.

[![Revline Manager library](docs/screenshots/manager.webp)](docs/screenshots/manager.png)

[![Strata RS car details and gallery](docs/screenshots/strata.webp)](docs/screenshots/strata.png)

Windows saves scores, controls, settings and installed mods in `Documents\Revline`. Linux uses `$XDG_DATA_HOME/revline` (normally `~/.local/share/revline`). Keep this folder when replacing the game.

[Controls](Multiplayer.md) · [Modding guide](Modding.md) · [Build guide](docs/Build.md) · [Credits](Credits.md)

© 2026 AHCITY. [All rights reserved.](LICENSE.txt)

See [current test notes](docs/Polish.md) and the [previous handover](docs/Release-Part2.md).

### Workshop preview controls

Open a draft and use the **Auto** button above its preview to cycle through the drive, cabin and garage cameras. A project with a custom studio, Home screen or scenery object also offers those views. **Reverse** shows the opposite side of a prop. Return to **Auto** for interactive vehicle orbit. Changing the camera leaves the manifest and undo history alone. A dropped PNG in a Garage draft adds an image declaration. See [Modding.md](Modding.md) for image placement and bitmap font layouts.

The Manager gallery opens at the selected image's aspect ratio. Use Left and Right for adjacent images, Home and End for the first and last image, and Escape to close. Reduced motion skips transitions.
