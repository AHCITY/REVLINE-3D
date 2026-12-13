# Revline 1.6 · Multiplayer verification

## Architecture

The host's existing 120 Hz Team simulation owns traffic, physics, contacts, repairs, clocks and all scores. Guests send sequenced controls. The host repeats the roster and sends each driver a compact view of the closest relevant traffic, keyed by vehicle ID. Snapshot payloads are capped at 1,240 bytes. The transport accepts up to 1,400 bytes. Guests replay pending input, smooth small corrections and cap extrapolation at 250 ms. No client awards points.

A lost input stream releases throttle and applies braking after 350 ms. The host holds the seat for 12 seconds. A changed ruleset resets readiness. Results use final-state acknowledgments and bounded retries. LAN uses IPv4 UDP. Online launches a separate WebView2 process with bundled PeerJS and WebRTC only when needed. See [connection requirements](../Multiplayer.md) and [transport notes](../online/README.md).

## Results on one Windows PC

- Four instrumented game processes completed competitive 90-Second Rush over local UDP with automatic discovery and player contact disabled. All reported the same four scores (223, 335, 0, 0), vehicle selections, final positions and 90-second clock.
- Three instrumented game processes completed co-op Rush with player contact enabled using live PeerJS Cloud signaling and WebRTC. All reported the same scores (231, 395, 0), positions and clock. Both sessions included a simulated 1.7-second client stall. Each process saw a peer's headlights, hazard lights and horn state. Hidden instances did not verify physical sound output.
- The initial simultaneous cloud startup timed out. Later cloud tests joined after the host started. Countdown horns initially failed because the stationary grid reused one physics tick. The corrected runs passed that check.
- Room tests cover wrong/private codes, simultaneous joins, readiness changes, disconnects, timeouts for stale controls, final score acknowledgment, rematch, host closure and mismatched mods. The WebRTC transport also passed an offline channel reconnection test. No testing across independent routers, carrier NAT or forced TURN was available.
- In the four-player local run, game working sets sampled around 69–70 MiB each. Online game instances sampled around 73 MiB, plus 33–38 MiB per helper and separate WebView2 browser processes. These are samples, not peak or whole-system memory figures.

## Simulated network tests

At 20 snapshots per second over four 90-second simulations, snapshot payloads averaged 13.6–18.0 KiB/s per guest before framing and WebRTC overhead. Actual game send rates vary with frame pacing. All final positions and scores matched. With 250 ms simulated round-trip delay and 25% loss, mean longitudinal error against the host at the same time reached 4.06 m. Close collisions can still produce noticeable corrections.

| Simulated RTT | Loss | 99th percentile longitudinal step deviation |
|---|---|---|
| 0 ms | 0% | 0.007 m |
| 75 ms | 5% | 0.027 m |
| 150 ms | 15% | 0.050 m |
| 250 ms | 25% | 0.123 m |

Run tests/Run.ps1 for LAN, room and snapshot checks with the game host closed. The game verification suite also exercises the vehicle settings menu, profile persistence, manual signals and hazards.

## Limits

One network driver per PC. No mid-race joins, host migration or dedicated server. Rooms rely on a trusted host. LAN uses unencrypted packets. The existing forward-only drivetrain has no reverse gear or reverse lights, and there is no separate exhaust-particle system to replicate. Wheel movement, engine sound and body motion are rendered locally from the shared vehicle state.

Design references include [snapshot interpolation](https://gafferongames.com/post/snapshot_interpolation/), [client prediction and reconciliation](https://www.gabrielgambetta.com/client-side-prediction-server-reconciliation.html) and [PeerJS connectivity](https://peerjs.com/client/faq).
