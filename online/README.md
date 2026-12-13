# Revline online transport

Online play starts a hidden RevlineLink process on demand. The Windows game handles input, physics and scoring. Link uses [WebView2](https://developer.microsoft.com/microsoft-edge/webview2/) and PeerJS for WebRTC data channels. Solo and LAN play run independently. Windows requires the x64 WebView2 Evergreen Runtime and .NET Framework 4.7.2 or newer for online play. Keep the packaged online folder beside Revline.exe.

## Connections

The [shared PeerServer Cloud](https://peerjs.com/server/cloud) service at 0.peerjs.com handles introductions over secure WebSockets. Room codes identify hosts. A code grants access to a session, so share private codes only with invited players. This is not an account or proof of identity. The service sees connection metadata including room identifiers and network addresses. Online participants can learn each other's network addresses.

PeerJS 1.5.5 [configures](https://github.com/peers/peerjs/blob/v1.5.5/lib/util.ts) Google STUN and PeerJS TURN endpoints in Europe and the US. WebRTC chooses an available path and encrypts gameplay traffic. Relay service and connectivity are best effort. Carrier NAT, filtering, service outages and shared capacity can prevent a connection. Try another host or network, or use LAN when nearby. There is no subscription or user-managed server. PeerJS recommends independent hosting for high traffic.

## Integration

Revline sends binary game packets of up to 1,400 bytes on unordered channels without retransmission. The game repeats critical state. The bridge limits packet size, inbound rate and queues. It retries broken channels while the room is active. The parent and helper use anonymous pipes. The helper exits on pipe closure. Its embedded page has no remote scripts or camera and microphone access.

Build.ps1 stages the executable, DLLs and license notices in the output's online directory. The vendored packages are [PeerJS 1.5.5](https://www.npmjs.com/package/peerjs/v/1.5.5) and the x64 loader plus .NET assemblies from [Microsoft.Web.WebView2 1.0.2903.40](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.2903.40). Runtime components are supplied by Windows or Microsoft. The game's source checkout can build the bridge offline.

## Transport test

From the source root, using 64-bit MinGW and PowerShell, run

~~~powershell
New-Item -ItemType Directory -Force .qa/rtc | Out-Null
./online/Build.ps1 -OutputDir (Resolve-Path .qa/rtc).Path
g++ -static -DNOMINMAX -std=c++17 -O2 -o .qa/rtc/TestLink.exe online/TestLink.cpp src/Internet.cpp
./.qa/rtc/TestLink.exe
~~~

This uses shared cloud signaling and real WebRTC channels on one computer. It checks three simultaneous clients, a client replacement, full-size binary packet routing, oversized packet rejection and room closure. Different internet providers and relay paths require separate testing.

For repeatable offline testing, run `node online/SignalTest.cjs` in another shell with the Node package `ws` 8.x available. Set `$env:REVLINE_RTC_TEST_PORT='19502'` in the test shell only. This selects loopback signaling and disables external ICE servers. Close that shell after testing. The Node fixture is never required to play.
