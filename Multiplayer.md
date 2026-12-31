# Revline 2.3 · Multiplayer

Choose **Multiplayer** to set a driver name, car and paint. Each PC controls one driver using the solo bindings. Two to four PCs can share a room. For a single PC, use **Split screen**.

## Handling and appearance

The host chooses Handling in the room before the drive starts. Easy, Medium and Hard affect player grip and assistance. Traffic density and AI behavior are independent. Custom and Classic are also available. Clients use the room setting for the session and retain their local preferences afterward.

PNG liveries are local cosmetics. Peers can share .rvlivery files separately and import them for the same model. The game does not transfer artwork during a connection.

## Join a drive

- **Local network** lists public hosts nearby. A private host shares an eight-character code. Join by IP is available for public hosts if discovery fails. LAN needs a trusted IPv4 network that allows peer traffic on UDP 42352. Guest Wi-Fi can isolate devices.
- **Online** defaults to a public room. Select Private for an invitation-only drive. Wait for the host's code, then enter it under **Join room**. For an open session, both sides choose Public and the same channel from 1 to 99. Only one host can occupy a channel.
- Use the same game build and gameplay packages. Library order, HUD colors and local performance presets can differ. Launch Revline directly for a stock room. Players never receive files from the host.
- Guests select **Ready**. The host sets the mode, traffic density and player collisions. Changing the rules resets readiness. The host starts the countdown once everyone is ready.

## When a modded room refuses a join

Match the package ID and version shown in the message. Enable a missing package or disable an extra one. For modified content, restore the same release from a trusted source. If the gameplay settings differ, compare the selected variants, required components and override declarations. Changing the display order cannot resolve a conflicting setup.

Both LAN and Online compare the resolved gameplay configuration before assigning a car. Vehicles, traffic, physics, road geometry, stages, props, weather and referenced models are shared. HUD, scenery tints and rendering performance settings stay local. A mixed package still needs the same ID and version. The check establishes compatibility between cooperating players. It does not authenticate a publisher or detect a modified game executable.

## Scoring and controls

In **Co-op**, add your scores in Endless or 90-Second Rush, or drive together in Practice. In **Competitive**, the highest individual score wins. Equal high scores draw. In Endless and Rush, damage lasts for the run. Wrecked drivers spectate until the round ends. Practice has no permanent damage. The host can end a drive early. Network scores stay separate from local records.

**Esc** opens the session menu, including Controls. Settings → Vehicle includes a First-Person Camera FX toggle. The highway continues and your car brakes until you return. Lost inputs also trigger braking. Short interruptions can recover while the room remains open. The host retires a missing driver after 12 seconds. On guests, F2 shows the rate of accepted game snapshots and the time since the last one arrived. Drivers can join between rounds. Closing the host ends the room.

**Settings → Vehicle → Automatic Blinkers** is saved per profile. Use **Z** for left, **X** for right and **C** for hazards. Press the same key again to cancel. Manual signals take priority. Existing control bindings take precedence if they use these keys. In split screen these shortcuts control driver one. **L** controls headlights, **F** flashes and **E** sounds the horn with default controls.

## Internet connections

Online rooms use [PeerJS Cloud](https://peerjs.com/server/cloud) for signaling and Google and Cloudflare STUN for address discovery. Native WebRTC data channels carry the game traffic. There is no bundled TURN relay. Direct connections can fail on restrictive networks, especially with carrier NAT or blocked UDP. LAN discovery works without either service.

Use the same 2.1 build on every PC. Private room codes are invitations. Only share them with people you trust. The signaling provider sees connection metadata and peers may learn one another’s network addresses. LAN traffic is unencrypted. The host controls simulation and results.

There is no host migration or mid-drive join. If signaling is unavailable, retry later or use Local network when nearby.

## Manual gears

Vehicle settings apply to your own online driver. Hold the clutch and press one shift key. The host validates gear changes and sends authoritative gear snapshots. Automatic is still the default. Legacy hosts ignore the optional gear messages, so use matching builds for manual driving.

For diagnosis set REVLINE_TRACE_RTC=1 on the test process only. The test binary accepts public-loop followed by a unique eight-letter room code. This reaches PeerJS and tests two local peers. It does not replace a Windows/Linux run on separate networks.