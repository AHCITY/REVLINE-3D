# Credits

Revline's fictional districts, road signs, original vehicle pack, interface, audio synthesis, and icon were created for this game. The build uses native Win32, OpenGL, GDI text rasterization, WinMM, and XInput. [Microsoft OpenGL documentation](https://learn.microsoft.com/en-us/windows/win32/opengl/opengl)

## Design research

- No Hesi's Series 6.7 prioritized quick starts and short-lived score feedback. Its Traffic 2.0 notes detail variable traffic speed and predictable lane changes. Revline applies those ideas to rolling starts, signaled merges, and short scoring chains with visible expiry. [Series 6.7 developer notes](https://nohesi.gg/garage/series-6-7-full-breakdown-xmkqfxg) · [Traffic 2.0 developer notes](https://nohesi.gg/garage/huge-traffic-2-0-update-1-v3vx3gh)
- Assetto Corsa's tire, drivetrain, and track simulation focus informed the speed-sensitive steering, grip ramps, and automatic shift behavior. Revline's 120 Hz controller models lateral grip, load, and longitudinal acceleration for the highway setting. AssettoServer's traffic-spacing documentation informed forward and rear merge checks. [Assetto Corsa](https://store.steampowered.com/app/244210/Assetto_Corsa/) · [AssettoServer traffic FAQ](https://assettoserver.org/docs/faq/)
- Godot's native C++ bindings, Jolt, Bullet, and raylib were considered. Native C++ with WGL fits the existing Windows toolchain and the small geometry and dependency budget. Kenney, Poly Haven, and Sketchfab were also reviewed for candidate vehicle and environment assets. [Godot C++](https://docs.godotengine.org/en/stable/tutorials/scripting/cpp/about_godot_cpp.html) · [Jolt](https://github.com/jrouwe/JoltPhysics) · [Bullet](https://github.com/bulletphysics/bullet3) · [raylib](https://github.com/raysan5/raylib) · [Kenney Car Kit](https://kenney.nl/assets/car-kit) · [Poly Haven license](https://polyhaven.com/license) · [Sketchfab download guidelines](https://sketchfab.com/developers/download-api/guidelines)

The chase camera uses original C++ code. Reference material included community documentation on separate smoothing, look-ahead and camera inertia. [CSP camera settings](https://github.com/LKOLA/assetto-corsa-csp-package/blob/main/extension/lua/chaser-camera/settings.ini) · [DynaCam](https://www.overtake.gg/downloads/dynacam-csp-chaser-cam.58913/)

## Handling and example mods

The Sport model uses original coefficients and assistance. [No Hesi's Spec and Realistic Physics notes](https://nohesi.gg/garage/october-cars-uchn4tt) informed its emphasis on quick, stable responses. [AC Advanced Gamepad Assist's settings guide](https://github.com/adam10603/AC-Advanced-Gamepad-Assist/blob/release/ConfigGuide.md) informed the separation of steering response and correction. The [PhysX vehicle guide](https://nvidiagameworks.github.io/PhysX/4.0/documentation/PhysXGuide/Manual/Vehicles.html) and [Car Physics for Games](https://rsms.me/etc/car-physics/) describe tire force limits and weight transfer.

The four sample packages, including the Sprint GT exterior and Northline beacon geometry, were created for Revline and released under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). Prism Bay is excluded and remains proprietary.

## Build toolchain

The Windows executable was compiled with GCC and MinGW-w64 using w64devkit. GCC runtime components linked into the application are covered by the GCC Runtime Library Exception where applicable. [w64devkit](https://github.com/skeeto/w64devkit) · [MinGW-w64](https://www.mingw-w64.org/) · [GCC Runtime Library Exception](https://www.gnu.org/licenses/gcc-exception-3.1.html)



## Revline Content Manager

The separate library draws on [OpenIV’s mods folder concept](https://openiv.com/?category_name=docs&paged=2). The searchable catalogue and game-rendered previews take inspiration from [Assetto Corsa Content Manager](https://acstuff.club/app/index.php). The manager uses Windows Forms, GDI+ and .NET Framework ZIP support. The two Revline icon masters live in assets/Badges.cs.

## Manager interface icons

[Tabler Icons v3.34.1](https://github.com/tabler/tabler-icons/tree/v3.34.1), outline subset rendered at 48 px.

MIT License

Copyright (c) 2020-2024 Paweł Kuna

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
