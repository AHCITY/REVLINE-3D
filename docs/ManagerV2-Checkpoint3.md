# Manager V2 • Technical audit handoff

Local branch codex/manager-v2, checkpoint/manager-v2-audit. Earlier gates remain at checkpoint/manager-v2-core and checkpoint/manager-v2-main. The local Windows preview is in .qa/ManagerV2-Audit. Keep this directory separate from the older .qa/ManagerV2-Preview executables, which use the old data location. No publication at this gate.

## Decisions and fixes

- eb8436d moves Windows data to the user's Documents/Revline directory. Stage a one-time import of missing player files and Manager data, skip regenerable previews, reject linked library entries and preserve originals. Linux stays on XDG. Close older versions before switching. The importer does not merge two libraries or keep writes by older releases in sync.
- 6ddf234 addresses the independent review. The preview selects its requested car by package ID. Named profiles are verified again at launch. Health validates disabled packages together with their dependencies. Archive selection preserves the previous order and protects external changes. Recovery reads up to 1 MiB, with the actual enabled list still limited to 16 KiB. Larger or unsafe files require manual inspection. The Manager now stays awake through its tooltip delay.
- 2174e0d adds a charcoal and orange default, seven dark/light pairs, a custom accent picker, reversible color conversion, and persistence of workspace controls and window placement. Existing preferences have priority. Reset restores the standard layout and colors.
- 7ea7932 separates the 192 px list thumbnail from 384 and 640 px grid variants and full previews. Alpha-weighted area sampling runs on the gallery worker. One hidden game run can fill two distinct cached views. Declared images keep their cover and list order. Single-image packages can show a second game view.
- e9411c8 introduces ranked multi-word search and Ctrl+K actions, enlarged galleries and arrow controls, custom dialogs with safe cancel, workshop validation reports and five project templates. The favorite icon sits in the text row. Short transitions request frames only while active. System file pickers and fatal startup alerts remain available outside the Manager UI.

## Checks

Windows Release passed 14/14 CTest in 33.26 seconds including paths and saves, API 1 and 2, malformed packages, rollback, profile locks, garage return, simulated gameplay, UDP, local WebRTC, mod compatibility, Manager and gallery. The staged Player component matched both executables and SDL3 by hash. Its isolated --verify run seeded all seven examples and passed. The temporary game preview of Sprint GT matched its standalone image with another car present, and differed from Strata RS.

The gallery test drove the hidden SDL window using mouse and keyboard events. It exercised next, enlargement, wraparound, Escape, validation failure, Okay, Cancel and confirmation. An additional --snapshot run with an isolated copy of an installed three-image package also passed. No user packages or test screenshots are part of the build. Restart tests reopen the window, library and app and check appearance, profile, favorites, view, ordering and selection. Sizes inspected include 832×540, 1180×810 and 1420×900.

Windows migration was checked separately using a real on-disk test profile, a saved score, changed settings, a pre-existing destination, and a second startup. On this workstation the 92 eligible files matched by SHA-256, including 18 package folders. Three newer changes made by an open older build were recopied with backups. Generated previews and old logs are excluded.

## Manager performance

Hidden Windows --bench. One run each using 100 UI frames, switching the search every ten frames. Times exclude presentation. These are local samples subject to file caching and other activity. The idle interval now stops injecting queries even if a transition requests another frame.

| Library | Checkpoint 2 UI ms | Audit UI ms | Checkpoint 2 index ms | Audit index ms | Working set MiB, previous → audit |
| --- | ---: | ---: | ---: | ---: | ---: |
| 4 | 2.658 | 1.770 | 13.6 | 2.2 | 72.2 → 72.2 |
| 1,000 | 6.026 | 2.837 | 595 | 371 | 75.1 → 86.3 |

Both two-second idle samples recorded zero CPU milliseconds at OS resolution. The larger library used 11.2 MiB more memory. Recheck under real, image-heavy workloads during packaging. These figures do not measure game FPS.

## Resume

Use the build instructions from ManagerV2-Checkpoint1.md. Test logs and captures are under .qa/cm3-tests.log and .qa/rtc/b/qa-gallery. The optional extra gallery test accepts RevlineManager --snapshot OUTPUT MULTI_IMAGE_PACKAGE_FOLDER. The source folder is copied into an isolated temporary library.

Native Linux, Windows–Linux crossplay and live Internet play were unavailable here. Run the Linux CI jobs and verify both release archives before publishing. The Windows headless CI runner omits OpenGL-only tests which passed on this Windows desktop. Keep the postponed cockpit patch outside the build and retain the engine deferrals from the first gate. Await the user's next effort change before final packaging, release notes or GitHub publication.
