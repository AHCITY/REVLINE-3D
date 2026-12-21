# Local driving update

Branch codex/manager-v2. Rollback point checkpoint/manager-v2-audit. Tested build under .qa/Revline-Drive. No public release at this gate.

The stock layout and landmarks remain. Six district captures check scenery at the same route offsets. The stock map adds shoreline rocks, sails, port silos and freight, street-level retail, lit apartments, skyline silhouettes, ridge vegetation and lodges. Custom routes and prop packs skip the added infill. The scenery shares sector display lists. Fog reaches the horizon sooner, the far range is reduced about 7.5% and fine detail drops out earlier.

The solo garage now exposes Coupe, Sable GT, Rally RS, Kestrel R and Arden Touring. The last two are new styles shared with the crew roster. Traffic chooses their variants using replicated vehicle IDs within the existing coupe and sedan classes. Use matching builds for network play. Existing managed models keep priority. The earlier cockpit request remains postponed.

The road-space overlap test now requires a second check against tapered footprints rotated into the rendered heading. This is an approximation based on scaled body bounds, including for custom vehicles. Same-tick pileup corrections retain the original separation margin once genuine contact has occurred.

Windows Release passed 14/14 CTest in 36.81 s. Checks included front-quarter clearance on both sides, actual bumper hits, steering away, sustained contact, two-player overlap, pileups, managed garage return, solo stock selection, local WebRTC and UDP, and Manager regressions. Reviewed images from all districts and five stock solo choices. The local install matches the tested executables by SHA-256.

Hidden 43-car wet-night renderer benchmark, milliseconds per frame, before and after. Single samples with presentation excluded. The final run was isolated from the test suite.

| Resolution | Quality | Before | After |
|---|---|---:|---:|
| 720p | Low | 0.72 | 0.87 |
| 720p | Standard | 0.83 | 1.01 |
| 720p | High | 0.90 | 1.08 |
| 1080p | Standard | 1.15 | 1.29 |
| 1080p | High | 1.20 | 1.36 |

1080p High process working set rose from 99.34 to 108.09 MiB. Extra geometry has a measurable cost. These figures are not live gameplay FPS. Recheck dense city scenes and lower-end hardware before public release.

Next steps after user resumes are native Linux and release checks, cross-platform testing where available, final packaging and release preparation. No live WAN or Windows-Linux testing in this pass.
