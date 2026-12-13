# Build and verify

Use a 64-bit MinGW-w64 GCC toolchain with C++17 support and `windres.exe` for the application icon and version information. Run from the source folder in PowerShell.

```powershell
.\Build.ps1 -Package
```

Pass `-Compiler C:\path\to\g++.exe` if the compiler is outside PATH. The executable and ZIP are written to `dist`.

```powershell
$game = Start-Process .\dist\Windows-x64-1.5.0\Revline.exe -ArgumentList '--verify .qa\release' -WindowStyle Hidden -Wait -PassThru
$game.ExitCode
.\Test-Mods.ps1
```

The verification mode uses an isolated test profile, exercises both handling models, both HUDs, menu input bursts and audio, drives the game through its input handlers, captures all four cameras, tests display confirmation, profile migration, cockpit FOV extremes, suspension response, and lighting, and logs GPU-completed frame times at 720p and 1080p under wet-night traffic. The reported FPS and 1% lows are uncapped render equivalents. F2 in the game samples application frame intervals including the buffer swap.

`Test-Mods.ps1` uses an isolated copy to validate the supplied packages and check that failed loads leave the rendered previews unchanged.

The **Graphics** setting changes roadside detail, texture filtering, traffic LOD, and lighting effects. **Weather effects** controls rain and mist. The panoramic skyline stays in place across presets.
