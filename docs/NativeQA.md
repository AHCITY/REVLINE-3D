# REVLINE 2.0 candidate validation

The migration is on codex/native-2. The stable game remains at v1.8.0, also tagged backup/pre-native-1.8.0. The native build no longer ships the Wine prefix launcher, browser bridge or Forms application. See [build and data migration](Build.md).

## Windows measurements

The GTX 760 used driver 475.14. Each --profile pass draws 960 frames for each of five wet-night scenes with 43 vehicles and glFinish. Results below are hidden GPU-completion measurements. FPS equivalents exclude monitor refresh, vsync and presentation. These are short runs with measurable run-to-run noise.

| 1080p Standard | 1.8 | Native |
|---|---:|---:|
| Initial mean and p95, ms | 1.32 / 1.76 | 1.34 / 1.88 |
| Initial FPS equivalent and 1% low | 757 / 404 | 747 / 328 |
| Repeat pair 1, mean ms and 1% low | 1.22 / 494 | 1.15 / 611 |
| Repeat pair 2, mean ms and 1% low | 1.24 / 376 | 1.14 / 601 |
| Repeat CPU submission, ms | 0.26 | 0.26 |
| Repeat peak working set, MiB | 95–96 | 106–110 |
| Repeat five-scene wall time, s | 6.00–6.20 | 5.99–6.18 |
| Repeat process CPU time, s | 6.84–6.98 | 6.86–7.20 |

The first tail-latency drop did not recur in two alternating runs of the extracted package and stable executable. Repeat 1080p High means were 1.26 and 1.35 ms on stable, 1.23 and 1.18 ms on native. First report creation took 61–260 ms on stable and 64–327 ms on native. Report creation is an early startup proxy. No direct GPU utilization or input-to-display latency measurement.

SDL opened the muted Windows default WASAPI device twice. Both runs mixed 56 blocks in 651 ms with zero failed writes. Device period was 480 frames at 48 kHz (10 ms). End-to-end acoustic latency, audible dropouts and physical device switching were not measured. Tests include virtual gamepad connect/disconnect, focus loss, simultaneous inputs, camera layouts and single/split-screen integration.

Instrumented hidden Manager launches, same three mods and 1.8 preview renderer, took 1906 vs 540 ms on fresh data and 792 vs 281 ms warm to the first UI marker. The markers differ slightly between WinForms and SDL. Warm idle working set increased from 44 to 69 MiB with the new GL application. CPU time was below timer resolution over 3.6 s on both. The preview cache is capped. Full native game and Manager pairing passed a separate gallery test for all three bundled mods.

## Transport checks

Local LAN and room lifecycle tests passed. A local signaling fixture with real ICE, DTLS and SCTP delivered 31 snapshots/s, 381 client movement frames and a 46 ms game-reported ping. Two Windows processes using the public PeerServer also passed at 31 snapshots/s with 53 ms game ping. These probes verify control delivery, paint, lights, motion, scores and result acknowledgement. They use scripted inputs on the game simulation. Separate hosted-runner results are recorded by the Native workflow. No guaranteed TURN service, residential CGNAT coverage or physical crossplay playtest is implied.

## Dependencies

[SDL3](https://wiki.libsdl.org/SDL3/FrontPage) covers graphics context, controllers and device streams. Retaining the compatibility pipeline avoids a shader rewrite. [Dear ImGui](https://github.com/ocornut/imgui) shares SDL and GL. [libdatachannel](https://github.com/paullouisageneau/libdatachannel) supports native WebRTC and WSS with NO_MEDIA. [GameNetworkingSockets](https://github.com/ValveSoftware/GameNetworkingSockets) would need separate rendezvous integration. Neither offers a free universal relay. Pinning and SHA-256 checks are in CMakeLists.txt and cmake/. See packaged notices and source links under licenses/.
