# Native build

Use an x64 C++17 GCC toolchain, Ninja, CMake 3.22 or newer and a desktop OpenGL driver. The first configure downloads SHA-256 pinned upstream sources and the Windows SDL SDK. Run from the repository root.

On Windows use MinGW-w64 with windres. From PowerShell, run `.\Build.ps1 -Package`. Output goes in .qa/native. On Linux install the build-only packages listed in [.github/workflows/native.yml](../.github/workflows/native.yml). The Linux build targets Ubuntu 22.04 and dynamically loads desktop drivers. Both window systems are required at build time.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
cmake --build build --target portable
```

Use a real desktop or xvfb-run -a for the visual tests. The portable target creates a clean ZIP or tar.gz with a SHA-256 sidecar in the build directory. It installs only the Player component. Linux keeps the host graphics, standard C and C++ libraries, CA trust store and desktop services. Windows includes SDL3.dll. Do not distribute the build tree.

## Diagnostics

- Run Revline with `--verify <directory>` for the full regression suite and timed GL scenes, or `--profile <directory>` to reproduce the single-view baseline. CTest runs the shorter `--smoke` suite.
- Manager accepts `--verify <directory>` and `--snapshot <directory>`. They use an isolated test library.
- The CTest WebRTC test uses a loopback signaling fixture. For live testing start `rev_crossplay host ABCDEFGH` and then `rev_crossplay guest ABCDEFGH` on another PC with the same unique eight-letter code. For UDP use host-lan and guest-lan with the host IPv4 after the guest code.
- To test both display paths select SDL_VIDEO_DRIVER=x11 or wayland. Wayland offers compositor fullscreen. Exclusive mode is available on capable X11 and Windows displays.

## Release stills

Run the extracted programs with a fresh destination for each, for example `Revline --showcase game-stills` and `RevlineManager --showcase manager-stills`. Use a desktop with OpenGL available. The game refuses an existing output path to protect player profiles. Both use isolated data. Keep the output outside the distribution.

The game renders a scripted drive from selected district offsets, showroom angles, UI screens and two local shared-world runs at 2560 × 1440. Files with a clean suffix omit overlays. The distance reflects the starting position on the route. Multiplayer setup screens show the menus without connecting to a server. The Manager renders the bundled library in a temporary workspace. Only publish reviewed image files.

## Saves

Windows uses the current user’s Documents folder ([SDL_GetUserFolder](https://wiki.libsdl.org/SDL3/SDL_GetUserFolder)) under `Revline`. Close older builds before switching. On first use the game or Manager copies missing profiles, crew files and the Manager library from `%LOCALAPPDATA%\Revline`. It leaves the source and existing destination files intact, skips generated previews and does not merge an existing Manager directory. After import, use the new executables to keep changes in Documents. Linux uses $XDG_DATA_HOME/revline or ~/.local/share/revline. Profiles, controls and Manager/Packages stay outside the installation. On Linux a dedicated v1 Wine prefix under the data folder is checked under the current username. For a custom prefix set REVLINE_PREFIX to its absolute path. Existing native profiles and libraries take priority. Wine files stay intact. If the Wine username differs, copy the profile, crew and Manager/Packages from that user's AppData/Local/Revline to an empty native folder before launching. Back up user data before switching versions.
