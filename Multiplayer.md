# Revline 1.8 · Multiplayer

Choose **Multiplayer** to set a driver name, car and paint. Each PC controls one driver using the solo bindings. Two to four PCs can share a room. For a single PC, use **Split screen**.

## Join a drive

- **Local network** lists public hosts nearby. A private host shares an eight-character code. Join by IP is available for public hosts if discovery fails. LAN needs a trusted IPv4 network that allows peer traffic on UDP 42352. Guest Wi-Fi can isolate devices.
- **Online** defaults to a public room. Select Private for an invitation-only drive. Wait for the host's code, then enter it under **Join room**. For an open session, both sides choose Public and the same channel from 1 to 99. Only one host can occupy a channel.
- Everyone needs the same build and active mod files in the same order. For stock rooms, launch Revline.exe directly. The game exchanges car choices, never mod files.
- Guests select **Ready**. The host sets the mode and player collisions. Changing the rules resets readiness. The host starts the countdown once everyone is ready.

## Scoring and controls

In **Co-op**, add your scores in Endless or 90-Second Rush, or drive together in Practice. In **Competitive**, the highest individual score wins. Equal high scores draw. In Endless and Rush, damage lasts for the run. Wrecked drivers spectate until the round ends. Practice has no permanent damage. The host can end a drive early. Network scores stay separate from local records.

**Esc** opens the session menu, including Controls. Settings → Vehicle includes a First-Person Camera FX toggle. The highway continues and your car brakes until you return. Lost inputs also trigger braking. Short interruptions can recover while the room remains open. The host retires a missing driver after 12 seconds. On guests, F2 shows the rate of accepted game snapshots and the time since the last one arrived. Drivers can join between rounds. Closing the host ends the room.

**Settings → Vehicle → Automatic Blinkers** is saved per profile. Use **Z** for left, **X** for right and **C** for hazards. Press the same key again to cancel. Manual signals take priority. Existing control bindings take precedence if they use these keys. In split screen these shortcuts control driver one. **L** controls headlights, **F** flashes and **E** sounds the horn with default controls.

## Internet connections

Online requires the included online folder, the Microsoft Edge WebView2 Runtime and .NET Framework 4.7.2 or later. WebRTC connects players using free PeerJS Cloud signaling. The bundled PeerJS configuration attempts Google STUN and PeerJS relay endpoints. No subscription, server account or port forwarding is required.

Room codes are invitations. Only share them with people you trust. The signaling service receives connection metadata and peers may learn each other's network addresses. LAN traffic is unencrypted. The host controls simulation and results.

Signaling and relay availability are external. Strict firewalls, carrier NAT or outages can prevent connections. Try hosting from another network or use LAN when nearby. There is no guaranteed relay, host migration or mid-drive join.

[PeerJS Cloud](https://peerjs.com/server/cloud) · [WebView2 Runtime](https://developer.microsoft.com/en-us/microsoft-edge/webview2/)
