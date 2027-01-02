# Revline modding guide for API 1, 2 and 3

## API 3 additions for this build

Use `api=3` and declare the capabilities for the sections you use. The new hooks accept data only. Existing `finish.cabin` presets still select the base cabin. Use Content Manager validation before enabling a package. Invalid names, paths or out-of-range values cause a validation error.

### Map scenery and surface

Use the map capability to keep just the scenery groups listed. This example keeps terrain and light poles while removing stock city buildings, trees, mountains and overhead structures. It adds an OBJ beside the road and uses a lower-grip snow surface.

```ini
api=3
id=winter.roadside
version=1.0.0
capabilities=map,environment
map.scenery=terrain,lights
road.surface=snow,0.65
prop=marker.obj,115,28,0,0,1
```

For an empty backdrop use `map.scenery=none`. Available groups are trees, city, mountains, terrain, structures and lights. Omitting the setting keeps all groups. Some landmarks combine groups and need both enabled. Barriers and the drivable highway remain. Add art with repeated prop entries. Use OBJ, static FBX or self-contained GLB. Convert external-file glTF scenes to GLB first. For example, save this triangle as marker.obj beside mod.ini.

```obj
v -2 0 0
v 2 0 0
v 0 6 0
usemtl ff8800
f 1 2 3
```

Use `road.surface=asphalt,1` for normal handling. Asphalt, concrete, snow and ice select a procedural pavement texture. Grip ranges from 0.35 to 1.2. Grip applies to player handling on the road. Both map settings participate in the multiplayer content check. Neither setting changes lane geometry, the route or traffic behavior. Older route definitions remain supported.

### Environment and HUD

```ini
capabilities=graphics,hud
render.sky=0.8,1.2
render.weather=leaves,-2,0.4
render.light=1.1,1,1,1.2,0.9
hud.mirror=auto,42,1.1,222C35
```

- `render.sky` multiplies cloud opacity and mountain elevation independently from 0 to 2. Zero hides that layer.
- `render.weather` selects rain, leaves or off, sets wind between −6 and 6 and adds storm darkening from 0 to 1. Default values are rain, 1 and 0. Leaves and off suppress visual rainfall and dynamic rain audio. This is a presentation change. Road physics still use the driving session weather. The player's weather toggle takes priority.
- `render.light` retains the existing bloom, fog, reflection, sun and lamp controls.
- `hud.mirror` selects auto, always or off, a 5–80 metre rear range, a 0.5–1.4 size multiplier and a hex frame color. Auto follows approaching traffic outside the cabin and stays on inside. The player's HUD visibility setting still applies. A physical mirror takes precedence in the cabin.

### Vehicle interiors

Add these to a vehicle manifest with one car or player definition and the vehicle capability.

```ini
finish.interior=no_wheel,no_console,mirror
finish.object=wheel.obj,-0.34,0.86,-0.45,1,0,0,0,222222
finish.panel=SPEED,0,0.91,-0.78,1,-15,99FFEE
finish.panel=TOURING,0,0.82,-0.78,0.75,-15,FFFFFF
```

- `finish.interior` takes a comma-separated selection of no_shell (main dashboard and footwell), no_cluster, no_wheel, no_console, no_pillars, no_hood and no_wings (side mirrors). Add mirror to render a live rear view on the windshield. Omit the entry to retain all stock geometry. Shifter and pedals remain opt-in.
- Repeat `finish.object` for up to 16 local OBJ meshes with up to 8,192 triangles each, within the package budget. Supply filename, x (−3 to 3), y (−1 to 5), z (−6 to 6), uniform scale (0.01 to 5), pitch, yaw and roll (−180 to 180 degrees), then hex tint. Units are metres, right is positive X, up is positive Y and forward is negative Z. These mounts are static. Use finish.steering_obj for a rotating wheel. Keep the driver's sight line clear.
- Repeat `finish.panel` up to four times. Supply SPEED (km/h), GEAR, RPM, LOAD or a static label of up to 16 uppercase letters, digits and spaces. Then set x (−1.5 to 1.5), y (0 to 2), z (−2 to −0.2), scale (0.25 to 2), yaw (−75 to 75 degrees) and hex text color. Panels read local telemetry only. Network requests, credentials and executable scripts are unsupported.

### Settings entries

Package-local popup sliders and toggles also appear in **Settings → Vehicle → Mod settings**. A local field keeps its value for the current session. New game volume targets are music, traffic_volume, weather_volume and effects. They save to the player's profile. Examples for the hud capability follow.

```ini
element=popup,toggle,local.show_load,470,320,340,28,FFBB77,255,1
element=popup,slider,music,470,356,340,38,FFFFFF,255,1
element=hud,text,load,60,350,100,32,FFFFFF,255,1,local.show_load,1,1
```

## PNG liveries in API 3

### Painting a full template

Choose the vehicle, then **Template → Export template kit**. Extract the ZIP under Manager/Exports/Templates. For one side, open LEFT.png, RIGHT.png, TOP.png, FRONT.png or REAR.png in **Side guides**. Paint on a new layer above the reference, hide the reference and save the result as a transparent 768 × 768 PNG. Keep its margins and original size. Choose **Template → Import side PNG**, select the matching side and pick the painted PNG. This adds one aligned layer and keeps existing layers. Repeat for other sides.

For the combined workflow, open **Full canvas** in the extracted kit. Open Blank.png at 2304 × 1536 and place Guide.png above it as a reference. Teal marks the paint area inset by eight pixels. Gold and coral show the edge buffer and projection seams. Keep text away from these edges. Panels.json lists the model, tile rectangles, orientation, projected centers and scale. Each square uses the same horizontal and vertical scale. Coordinates start at the top left and increase right and down. The sixth square is ignored.

Hide the guide and save your artwork as an 8-bit RGBA PNG at the original size. Select the same vehicle and use **Template → Import full canvas**. A plain PNG carries no model check. Inspect the five views before applying, especially where curved surfaces meet. The editor creates one layer per painted tile. Undo restores the previous draft. Use **Empty Template Livery** to start over or open the model-specific Template.rvlivery from the kit. Share a saved .rvlivery to enforce the model check.

### Individual stickers

The ten bundled example mods appear in the Library automatically on first launch or upgrade. They start disabled. Existing packages and selections are preserved. Removing a seeded example is respected on later launches. To restore one, import its directory from examples. Patch templates remain separate and require review.

Open **Content Manager → Workshop → Livery Editor**. Choose a stock car or an enabled vehicle. The list follows the live selection. Click empty canvas to deselect artwork. Choose Left, Right, Top, Front or Rear before **Add PNG**. Import transparent artwork for logos, text or stripes. Adjust its position in metres, width and rotation. Fit panel sets the width and centers the graphic. Use the layer list to move a graphic to another panel or remove it.

The viewport uses the game vehicle renderer. The color selector changes the preview only. Drag in Orbit to rotate, use the wheel to zoom, Shift-drag to pan and double-click to fit. Choose a straight panel view to move the selected decal by dragging. Right-drag returns to orbit. Use Center on paint to recover an off-panel layer.

Use the corner handles to resize and the upper handle to rotate. Snap rounds pointer movement to 5 cm and rotation to 15 degrees. Hold Ctrl to invert snapping. Use arrow keys to nudge, Q/E to rotate and minus/plus to scale. Alt gives finer steps and Shift gives larger ones. The transform lock is session-only. Open Controls for all shortcuts.

Layers are listed front to back. Raise and Lower change the stacking order. Mirror flips the image. Other side creates a reflected copy on the opposite side, including the rotation. Use Mirror again to restore readable lettering. Drag numeric controls, or Ctrl-click for exact values. Ctrl+Z undoes, Ctrl+Y redoes and Ctrl+S applies. Undo history is bounded and ends when switching cars.

**Apply** saves a local design under the game's user data folder in Liveries. Restart the game to load it. Remove all layers and apply to restore stock paint. **Export** writes one named ZIP under Manager/Exports/Liveries in the vehicle folder. Repeated exports are numbered. **Import** opens the ZIP directly or reads a standalone .rvlivery. The design embeds the original artwork and layer transforms. No separate assets or extraction are needed for a shared design. On another PC, select the same car, import the file and apply. Editing and exporting do not rewrite the original PNGs or vehicle package.

- A design targets the stock style or package ID and OBJ digest. Game updates preserve applied designs in the user data folder. When updating a car through Manager, choose Keep livery to rebind artwork to the new model or Remove livery to archive it. Changed geometry may need placement adjustments. Keep an export before replacing files outside Manager. Artwork is local to the matching player model and never sent to peers.
- Use OBJ material `paint` on the intended exterior panels. Fixed colors, trim and emissive parts are excluded. The preview includes wheels and installed body attachments. The studio uses standard vehicle materials without the world or Ultra postprocessing. The game skips ghost cars, traffic and distant vehicles.
- For a wrap, create one transparent image per projection. Each triangle uses its dominant axis and side of the car. Artwork stops at panel boundaries. Match adjoining edges manually. This version has no UV unwrapping, interior stickers or automatic seam correction.
- Use up to 10 PNGs, each at most 2048 × 2048, totaling at most 8,388,608 pixels and 16 MiB including package overhead. Prefer smaller textures for split screen.
- The standalone RVL3 package starts with `RVL3 target count` and LF. Each layer starts with `side x y width degrees byteCount` and LF, immediately followed by that many original PNG bytes. Sides 0–4 follow the view order above. Coordinates use the center of the car horizontally and road height vertically. Top uses forward as up. Width preserves aspect ratio.
- Designs with opacity below 100%, hidden layers or mirrored images use the RVL3.1 header and insert three fields before byteCount in each layer (opacity from 0 to 1, horizontal mirror flag and hidden flag). Flags are 0 or 1. Both the updated Manager and game read both formats. Original v2.3.0 only reads RVL3, which the editor continues writing for designs without extended properties.
- Manual patches can set the initial width of newly added decals with `set manager.decal_size=small`, `normal` or `wide` (0.35, 1 or 1.75 metres). Reopen the editor after changing the patch. Existing layers stay unchanged. Patches cannot run code or install editor plugins.

## Highway controls in API 3

Try [Calm Highway](examples/calm.highway/mod.ini) for longer following distances, less speed variation and wider lane dividers.

- With the traffic capability, `traffic_flow=1.25,0.65,0.5` scales AI following time (1–1.6), random cruise speed variation (0–1.25) and discretionary lane-change probability (0–1.5). Stock uses 1,1,1. Blocked vehicles can still overtake. Clearances and signals remain enforced. All multiplayer peers need matching traffic settings.
- With the environment capability, `road.markings=4.5,0.18` sets divider length (2–6 m) and width (0.10–0.22 m). Stock uses 3.9,0.144. Reflectors follow the dash ends. This visual option leaves the 10 m repeat interval and lane geometry unchanged.

## First mod on the API 3 test branch

Copy [Drive Monitor](examples/drive.monitor/mod.ini) into a folder called `drive.monitor` as `mod.ini`. Drag the folder into Manager, review it, enable it and choose Play. In solo driving, look at the top right for steering and longitudinal load. F10 opens the weather toggle. Escape closes it. Weather is locked in online rooms. The HUD setting cycles through Instrumental, Classic and None. None hides the driving HUD and disables interactive popups. Menus remain accessible.

API 3 inherits API 2's manifest and capability requirements. Keep your existing API number unless you use new features. Do not change the game version range to 3 just because the API changed. The new HUD layers accept `hud@tl`, `hud@tc`, `hud@tr`, `hud@cl`, `hud@cc`, `hud@cr`, `hud@bl`, `hud@bc` and `hud@br`. Each axis follows the popup anchor rules below. Numeric fields and conditions also accept `long_g` (longitudinal G), `steer` (signed steering), `slip`, `impact`, `lane_offset` (lateral position relative to the road center) and `offroad` (0 or 1). These are read-only.

## Graphics hooks

Start with [Harbor Light](examples/harbor.light/mod.ini). Declare api=3 and capabilities=graphics. These settings are local and respect the player's effect switches. One package owns each key unless an explicit override resolves the conflict.

- **render.light** takes five multipliers in order. Bloom (0–2), fog density (0.25–2), wet reflections (0–1.5), sunlight scattering (0–2) and lamp scattering (0–2). The defaults are all 1.
- **render.material** adjusts existing PBR maps. Use normal strength (0–2), roughness bias (-0.25 to 0.25), metallic multiplier (0–1.5) and ambient occlusion strength (0–1.5). Defaults are 1,0,1,1.
- **render.grade** is an ordered color shader. Begin with extend to run after the built-in grade or replace to substitute your own. Add comma-separated operation:value pairs. Exposure, contrast and saturation use lowercase names and values from 0.5 to 1.5. warmth, night and rain take -0.25 to 0.25. Each operation can occur once. Only numeric values enter engine-generated code. Invalid operations cause a warning and restore stock grading. A GPU compilation or link failure also falls back to the stock shader.

Example: render.grade=extend,exposure:1.02,saturation:0.97,rain:0.05

These controls do not accept arbitrary GLSL or imported texture images.

## Player and host panels

[Paddock Panel](examples/paddock.panel/mod.ini) uses API 3 popup buttons. Press F10 to open or close and Escape to return to driving. Try it separately from other popup layouts to avoid overlapping controls.

- player.1 through player.4 show read-only seat information. They never send commands.
- practice.next and practice.previous select an adjacent garage entry and restart solo Practice on the same seed. They are locked during races and multiplayer.
- host.caution signals a five-second warning during an online drive. The room checks the host role and cooldown. Clients cannot trigger it. This is a visual advisory, with no effect on handling or scores.

## Timed game modes

Enable [Needle Run](examples/needle.run/mod.ini) to replace the Rush slot in solo, split-screen and online play. Only one package can own mode.timed at a time. Everyone in a room needs the same package ID, version and gameplay data. Disable it to restore the normal 90-second run.

    api=3
    id=needle.run
    version=1.0.0
    capabilities=mode
    mode.timed=Needle Run,60,5000,40,160,350,115,1.1

In order, set a printable ASCII title of 1–20 characters without commas, duration in seconds (15–600), target score (0–1,000,000), base points for clean, close and razor passes (1–1,000 each), minimum passing speed in km/h (36–270) and forward traffic spawn rate (0.5–1.5). The normal combo and speed bonuses still apply. A positive target ends the event when reached. Zero uses the full timer. Existing crash, ranking, population and lane safety rules remain in force. This format cannot define arbitrary logic or add more menu slots.

## Driving difficulty

Choose handling difficulty before a session. It is locked while paused. The host selects the room setting. Traffic uses independent controls. Easy gives more grip during braking and assists countersteer. Medium keeps the Sport baseline. Hard reduces the steering reserve under braking and increases weight transfer at speed. Classic 1.2 retains the earlier model. Custom uses the API 3 physics field `challenge`, from -1 (Easy) through 0 (Medium) to 1 (Hard). The default for Custom is 0.5. Try [Trail Balance](examples/trail.balance/mod.ini) with Custom selected. The field only affects Custom, but the package participates in multiplayer matching whenever enabled.

The host picks handling in the lobby. Use matching game builds. Lobby revision 4 carries the difficulty in the upper two bits of the options byte and rejects older revisions during the handshake.

## Patch Update

Ctrl+1 through Ctrl+6 switch sections in the displayed navigation order. Choose **Workshop → Patch Update** or drop one .rvpatch or .patch file into Manager. Try [Speed Watch](examples/patches/speed-watch.rvpatch) or copy the [template](examples/patches/template.rvpatch). Review the commands and version before applying. The example shows a Manager count and an extra speed readout above 160 km/h. Restart the game to load changed packages. Toggle a patch like a regular library entry. To undo an update, right-click its card and select **Roll back patch**. The previous source is stored for one step. Without a previous version, rollback removes the patch. Older transactions remain in Archive. Launch Stock to bypass the selection.

Start with REVLINE-PATCH 1 on its own line. Supply id (lowercase package token, up to 36 characters), version (semantic version) and game (supported engine range). The ID becomes patch.<id>. For updates keep the same ID and use a different version. Add up to 24 instructions, one per line, up to 240 bytes per line and 8 KiB total. Lines starting with # are comments.

- **readout enabled**, **readout cars** or **readout packages** changes the Manager footer. Only one owner is allowed.
- **draw** followed by ten comma-separated element arguments adds a HUD or popup element.
- **when speed,160,999** followed by ten element arguments draws within that inclusive range. Other numeric HUD fields work too.
- **set accent=FFBB22** changes a validated setting. Other allowed names are redline, dial_scale, dial_side, sky, asphalt, foliage, fps_limit and draw_scale.

Manager translates this limited language to API 3 data and checks the selected package set before committing. There are no loops, external calls, file instructions, native plugins or Lua runtime. Patch commands cannot edit executable files or issue admin actions. Use separate IDs for independent changes. Two patches that claim the same setting conflict.

Mods are local data packages for Revline 2.x. Existing API 1 packages still work. Install packages from sources you trust and keep their license files. This format is specific to Revline. Assetto Corsa files, scripts and DLLs are outside its scope.

## Try a package

Open **RevlineManager**. Drag a ZIP, a package folder, an INI or an OBJ onto the window. **Install files** and the folder button open manual pickers. The manager copies the bundled examples into its library on first run. New packages start disabled. Select a package to see its preview. **Enable** loads requirements first. If two packages claim the same setting, disable one. **Play** checks the selected set before starting. **Stock** or opening Revline.exe directly ignores the manager selection.

For updates, choose **Update** or drop a replacement with the same ID. Review the version prompt. Failed updates roll back. **Remove** moves files into the local archive. Disable dependent packages before removing their prerequisites. To recover an archived version, add its folder again. Find the library, previews and Archive under Documents\Revline\Manager on Windows or $XDG_DATA_HOME/revline/Manager on Linux (normally ~/.local/share/revline/Manager). Restart the game to apply changes. All managed runs with active packages use a separate modded profile.

A ZIP can contain up to 128 complete packages within 256 MiB expanded and 64 MiB per package, optionally inside a wrapper folder. Use flat asset filenames inside each package. A standalone INI may reference OBJ files in the same directory. A single OBJ is imported as a custom car body using inferred dimensions. It must already follow the geometry, scale, origin and material rules below. Use an explicit manifest for exact wheel and lamp placement. Installed packages are data only.

| Supplied package | What it changes |
| --- | --- |
| sprint.gt | Adds a winged Sprint GT under Garage → Car, replaces traffic coupes and tunes Sport globally |
| amber.dials | Amber instruments with a lateral acceleration readout |
| lightweight | Reduces the far draw distance and limits rendering to 60 FPS |
| strata.rs | Strata RS fastback with a car-specific Sport tune |
| sundial | Sundial Coast, a 4.8 km highway with 13 illuminated towers |
| sundial.squall | Optional weather and district override requiring Sundial Coast |
| copper.dials | Copper Rally instruments, exclusive with amber.dials |

Select the car in Garage after activation. Use Ctrl+F to filter the library by name, package ID, author, category or x.tags. Words can appear in any order. Ctrl+K also finds commands and profiles. Enter opens the selected result. Ctrl+Enter toggles a package. Type `enable` or `disable` followed by a name to narrow the list.

## Manager V2

Profiles save enabled IDs, order and versions. Apply checks local files and saves a restore point before changing the selection. Export and import .rvprofile files without copying assets. Named modded selections get their own local game settings and scores. Exports exclude those saves. Use Stock for a direct launch.

Workshop lists local projects in Manager/Projects. Create a project or open an existing folder containing mod.ini. Use **Project files** to edit the source externally. **Validate** checks the project and its dependencies, then lists the files included in the ZIP. **Export ZIP** writes to Manager/Exports. **Install for testing** uses the ordinary installer. A failed operation opens a dialog with copyable details. Health checks the library without changing it. Command-line equivalents follow.

~~~text
RevlineManager --create-project my.dials hud
RevlineManager --validate-project PATH_TO_FOLDER
RevlineManager --export-project PATH_TO_FOLDER
~~~

Other templates are route, physics, environment and performance. See Projects/last-run.log for diagnostics.

Settings opens Appearance. Choose the first accent for Revline orange without changing other preferences. Each preset has a dark and a light variant. The custom picker previews any contrast adjustment before you apply it. Reset restores orange on charcoal and the original layout. Export saves .rvtheme text. Drop a theme file to import it. Version 1 requires format=1. Boolean keys light, compact, right_rail and wide_details take 0 or 1. Supply six hex digits for background and accent with readable contrast. Optional alternate_accent and alternate_background keep custom colors for the opposite mode across restarts. They follow the same contrast checks. The font key accepts Barlow, System or Mono using locally available families with Barlow fallback. The tabs key is a comma-separated permutation of Library,Favorites,Profiles,Workshop,Health,Settings. No scripts or external resources.

## Make a package

Create `mods/my.dials/mod.ini` and import the folder through Add folder. Use ASCII text. Example file below.

```ini
api=1
id=my.dials
version=1.0
name=Ice
author=Your name
accent=85d9ff
dial_side=left
widget=rpm,1050,620,22,ffffff
```

The required fields are `api`, `id` matching the folder, and `version`. IDs, API 1 versions and asset filenames use up to 64 lowercase letters, digits, dots, underscores or hyphens. Start with a letter or digit. No subpaths, links or trailing dots. All assets live directly in the package. Optional `author`, `license`, `name` and extension metadata `x.*` support cataloguing. `requires=id1,id2` declares packages that must already be active.

## API 2 packages

This example changes the Sprint GT package's global Sport power setting. Save it in `touring/mod.ini`. The package requires Sprint GT and explicitly names the setting's previous owner.

```ini
api=2
id=touring
version=1.0.0
game=>=2.0.0 <3.0.0
name=Touring tune
capabilities=physics
requires=sprint.gt@>=1.0.0 <2.0.0
overrides=sprint.gt
power=1.1
```

- Use a semantic version up to 64 characters. Ranges are space-separated comparisons that must all match. Supported comparisons are exact, `=`, `<`, `<=`, `>` and `>=`. A numeric legacy version such as `1.0` compares as `1.0.0`. Omit the range for a nonnumeric legacy version.
- `requires`, `optional` and `conflicts` accept comma-separated IDs with optional `@range`. An optional package participates only if active. A component names its required parent with `component_of`. Only one member of a `variant_group` may be enabled. Overrides must name required packages. Dependencies resolve first, with stable ID ordering for independent branches. Additive content stays separate.
- Declare exactly the domains used by the content keys in `capabilities`. Choose from `vehicle,physics,traffic,map,environment,weather,hud,performance`. Vehicle models including `traffic.0` use `vehicle`. Traffic speed and density use `traffic`. Capabilities describe data. They never grant file, script or network access.
- To change a single car, define either `car` or `player` in the package and use `vehicle.power`, `vehicle.brakes`, `vehicle.grip`, `vehicle.drag`, `vehicle.steering` or `vehicle.wet_loss`. Declare both `vehicle` and `physics`. Unspecified fields inherit the shared Sport tuning. Classic handling stays unchanged.
- API 2 defaults to 40,000 triangles and 16 MiB of OBJ source per package. Set `budget.triangles` up to 120000 and `budget.mesh_bytes` up to 33554432. Each OBJ may use 8 MiB and 120,000 vertices. Traffic and placed scenery retain the limits below. The active set shares 8 MiB of manifests, 128 MiB of OBJ data and 64 MiB of triangle records. A manifest line may contain up to 4,096 bytes. ZIP input is limited to 64 MiB and 4,096 entries.
- Manager checks the selection before launch. The game verifies it again. Multiplayer rules are in [Multiplayer.md](Multiplayer.md).

## Catalogue and screenshots

The Manager uses the optional fields below from `mod.ini`. Click the preview to expand it. Use the arrows to move through the gallery. Escape closes the viewer. Packages with fewer than two declared images get a second in-game angle when the game can render them.

```ini
name=Ice
author=My studio
license=CC0-1.0
x.type=Instruments
x.summary=Frost blue dials with a smaller speed readout.
x.description=Designed for cockpit driving.\nThe lower dial leaves room for a wider dashboard.
x.website=https://example.org/ice
x.min_version=1.8.0
x.icon=badge.png
x.cover=night.jpg
x.previews=night.jpg,day.png,cockpit.jpg
```

- **Overview** shows the summary and description. Keep the summary within 240 characters and the description within 4,000 characters. Use `\n` for a line break. Keep each field on one physical line.
- **Details** shows the version, author, compatibility, license and dependencies. Use `requires=id1,id2` for installed package IDs, and `x.min_version` for a minimum game version in major.minor.patch format. The game checks the minimum at import and launch. Website links must use HTTPS. The Manager never downloads preview images.
- **Category** uses `x.type` (up to 42 characters). For consistent filters, choose Highway, Car, Instruments, Performance, Traffic or Environment. If omitted, the Manager infers a type from the content.
- **Gallery** uses up to 12 distinct filenames in the listed order. `x.cover` moves an image to the first position, even if omitted from the list. Without a cover the first listed image leads. Keep images next to the INI in a folder, ZIP or standalone INI import. Use short names such as `day.png` without subfolders. Include only images you may distribute.
- **Fast thumbnails**. Include a small `x.cover` for the grid and an `x.icon` for the list. Manager requests visible cards first. For libraries of up to 1,024 packages it also prepares supplied artwork for the current view in the background. Larger libraries load cards as they come into view. Missing previews may require a hidden game render when viewed. Scrolling and filtering keep recent thumbnails in memory. When textures exceed 96 MiB (32 MiB with Lightweight previews), the least recently viewed offscreen cards can be evicted. Refreshing the library clears the memory cache.
- **Image limits** are 12 MiB per JPEG, PNG or BMP, up to 8,192 pixels per side and 16,777,216 pixels total. All files together must fit within the 32 MiB package limit. Portrait and landscape images retain their aspect ratios. Missing or unreadable images fall back to a rendered game preview when the package and dependencies can load. The Manager caches thumbnails locally.

## Content keys

**Cars.** Use `car` to add one Garage entry per package, `player` to replace the base car or `traffic.0` through `traffic.5` to replace coupe, sedan, hatch, SUV, van or truck bodies. The same field order applies to all.

```ini
car=Sprint GT,sprint.obj,1.92,4.54,0.34,1.38,1.44,0.862,0.55,0.62
```

Values are name, OBJ file, full width, full length, tire radius, front and rear axle distances from center, half track, front and rear lamp heights. Units are metres. Center the exterior at X/Z zero with +Y up, -Z forward, ground at Y zero. For API 1 and 2 use width 1.5–2.3, length 3.6–5.4, radius 0.24–0.45, axle distances from 0.7 to half length minus tire radius, half track from 0.54 to half width. Lamp heights start at 0.35 front and 0.4 rear, up to 1 and 1.1. Body Y spans 0.05–2.55 with roof above 1.0. Match the declared bounds within 0.16 m sideways and 0.13 m at each end. Omit wheels and lights. The game supplies them, a common cockpit and road-aligned collision bounds.

### API 3 compact cars and rigid trucks

For a quick test, drop a standalone body OBJ into Content Manager. New imports generate an API 3 manifest with automatic cameras and estimated wheel spacing, radius and lights. Use the full package to preserve custom axles, sockets, tuning and manual cameras. Existing installed packages retain their manifests.

Enable Courier Six in the Library to try the truck. To make your own version, copy `examples/courier.truck` and change folder and id together. Courier Six demonstrates a rigid six-wheel truck. Trailers and independent axle physics are unsupported.

For API 3, width is 1.2-2.65, length 2.4-10, tire radius 0.18-0.62, half track 0.38 to half width. Each axle distance starts at 0.42 and ends at half length minus radius. Allow one tire diameter plus 0.08 between axles. Front lamps accept 0.24-1.55 and rear lamps 0.26-1.85. Body vertices must stay between 0.05 and 3.9 high with a roof above 0.72. The same mesh fit tolerances apply. These dimensions also apply to traffic. The finish keys below belong to a car or player.

```ini
finish.chase_camera=auto
finish.cabin_camera=-0.54,2.14,3.13,-4
finish.hood_camera=auto
finish.bumper_camera=auto
finish.tandem=1.10
finish.socket.visor=0,2.61,-3.65,0
finish.part.visor=visor.obj,1
finish.wheel_mesh=alloy.obj
```

Press V to cycle to the cockpit. The dashboard, steering column, instruments and fitted interior parts follow the cabin mount, including on tall cab-over vehicles. Start with `finish.cabin_camera=auto`. For a manual fit put the eye at the driver seat, above the front axle on a cab-over. Test the view from the road and check the mirrors.

Each camera defaults to automatic fitting. To override one, give right offset, height above road, **forward** distance from center (opposite OBJ Z), and pitch in degrees (-30 to +12, negative looks down). Check visibility in motion after editing.

| View | Forward distance using half length L | Height | Maximum absolute right offset |
|---|---|---|---|
| Chase | -18 to -L-2.5 | 1.3-5.1 | 1.5 |
| Cabin | -L+0.12 to L-0.08 | 0.28-4.5 | half width minus 0.06 |
| Hood | 0 to L-0.08 | 0.28-4.5 | half width minus 0.06 |
| Bumper | L+0.10 to L+1 | 0.28-4.5 | half width minus 0.06 |

Tandem adds a visual axle behind the rear axle. For traffic use `fleet.5.tandem=1.10` alongside `traffic.5` (replace 5 with the matching slot). Leave a tire diameter plus 0.04 and keep the tire inside the rear end. A custom wheel rotates around X with unit radius and centered tread within +/-0.155 on X, spanning at least +/-0.035. Cover all 12 angular sectors with radius 0.925-1.015. Limit wheels to 4096 triangles.

Pair up to 16 named sockets (OBJ X,Y,Z and yaw in degrees) with local OBJ parts and scale 0.05-5. Swap the filename to replace a spoiler, bumper or other accessory. Keep a vertex within 0.6 of the socket and all vertices within 0.10 sideways and 0.12 longitudinally of the body envelope, Y 0.04-3.9. Parts share a 16,000 triangle limit and count towards the package budget.

**Geometry.** Export Wavefront OBJ positions and planar convex faces with outward winding. Triangulate concave faces. Use `usemtl paint` for selectable paint or `usemtl 263549` for a fixed RGB color. Use `usemtl glow_ffaa44` for illuminated scenery. Standard rendering uses baked shading. Ultra derives face normals from vehicle triangles and applies a per-car paint and trim finish on supported GPUs. UVs, normals, material libraries and texture maps aren't loaded. Positive and relative face indices work. Maximum 32 vertices per face and 2,500 triangles per traffic model. API 1 allows 40,000 vertices and 16,000 triangles per file, 40,000 triangles per package. API 1 supports 2 MiB per OBJ. Both APIs support 256 KiB per manifest.

**Routes.** Supply `route` as 4–512 comma-separated lateral offsets in metres with `spacing` of 80–1000 m between control points. The game interpolates a periodic cubic spline, including the last-to-first joint. If validation rejects a bend, use smaller offsets or larger spacing. Routes remain level, endless, four-lane highways. Align spacing × point count with stage_length × stage count to repeat the same combination of bends and scenery.

```ini
route=0,32,0,-32
spacing=250
stage_length=500
stage=Red Strand,RED STRAND,0,0.14,0
stage=Midnight Port,PORT,4,0.89,0.8
prop=beacon.obj,115,28,-3,0,1
```

Each `stage` defines display name, overhead sign (uppercase A–Z, digits, spaces, max 12), biome 0–5, darkness and rain 0–1. Biomes follow the stock district order. The first stage replaces the prior stage list. Use up to 64 stages of 400–5000 m each. `prop` adds decorative OBJ scenery by file, distance from route start, signed lateral offset, height, yaw in degrees and scale. Positive offsets go right. Keep geometry at least 10 m off center. Up to 128 props and 50,000 placed triangles across all packages. See the bundled sundial package for a complete example.

| Area | Keys and limits |
| --- | --- |
| Environment | `sky`, `foliage`, `asphalt` use six-digit RGB. `trees` scales height 0.45–1.55. `night` and `rain` override the entire route 0–1. Weather effects must be enabled for rain. |
| Handling | Sport multipliers `power` 0.5–1.6, `brakes` 0.6–1.3, `grip` 0.65–1.4, `steering` 0.65–1.3, `drag` 0.6–1.6. `wet_loss` sets full-wet grip loss 0–0.4. Classic skips these tuning keys. |
| Traffic | `traffic_density` 0.3–1.5 and `traffic_speed` 0.7–1.2 |
| Rendering | `draw_scale` 0.7–1, `fps_limit` 30–240 subject to VSync |
| Instruments HUD | `accent`, `redline` RGB, `dial_scale` 0.7–1.35, `dial_side` left/right. Set `hide_dial`, `hide_score`, `hide_status` to 1 to replace groups. Classic HUD remains unchanged. |

Add up to 24 `widget=field,x,y,size,RRGGBB` entries. Position is the top left in a 1280×720 reference frame, scaled to the screen. Sizes range from 12 to 90. Fields include speed, gear, rpm, score, distance, time, district, load (lateral g in Sport), combo and integrity. Warnings and game menus stay available.

## Integration for tools

- Enumerate immediate subfolders of the manager’s Packages folder and read mod.ini. The list is the source of truth, with up to 128 active IDs, one per line, resolved by dependency and stable ID. A leading # disables a line. Write a temporary list then replace the live list when complete, or pass a separate filename with `--mod-list`. Changes apply on next start.
- Added cars, props and widgets accumulate. Multiple owners of one setting require an explicit override. Invalid selections fail as a unit before activation. Only the legacy offline preview can show a partial result. Inspect `Documents\Revline\mods.log` after a modded launch.
- `Revline.exe --check-mod mods\northline check.txt` validates a standalone folder. Packages with dependencies should be tested together. `Revline.exe --preview-mods output` loads the default order, selects the first added car and renders an isolated hidden preview with BMPs and mods.log. Use a fresh output directory. Exit codes are 0 success, 2 startup or argument error and 3 validation or preview failure. Windows GUI executables can be run with PowerShell Start-Process -Wait -PassThru to read ExitCode.
- `--verify` and `--profile` always use stock content for reproducible tests.



Manager uses the same in-process checks as --inspect FOLDER LOG and --validate-set ABSOLUTE_LIST LOG. --preview-set ABSOLUTE_LIST OUTPUT renders the garage and route. --managed ABSOLUTE_LIST launches that list and rejects invalid configurations. Packages live beside the list. Legacy --mod-list and --preview-mods are explicit developer commands. The default launch reads no list.

### Library icons

Optional **x.icon** selects a package-local PNG, JPEG or BMP file for the library row. A 192 × 192 transparent PNG works well. Images fit within an 84 × 47 logical pixel area, preserving proportions. The same 12 MiB, 8192 pixels per side and 16 megapixel limits apply as for previews. Missing icons fall back to the cover or game preview. Icons do not count against the 12 gallery slots.

## Vehicle finishes and contact margins

Create a **Vehicle** project in Workshop or run `RevlineManager --create-project my.touring vehicle` beside the supplied mods. The project contains the Sprint GT mesh, a selectable car and a coupe traffic replacement. Use a current quality build on every PC in the room. These optional API 2 fields belong to the model in the same manifest. Older builds will reject the new keys.

| Property | Accepted value |
| --- | --- |
| `finish.cabin` | `coupe`, `touring` or `rally` |
| `finish.rims` | `sport`, `touring` or `rally` |
| `finish.trim` | Six RGB hex digits for cabin accents and OBJ faces marked `usemtl trim` |
| `finish.headlamp` | RGB hex with minimum channels 176, 176, 128 |
| `finish.taillamp` | RGB hex with red at least 192 and green and blue at most 80 |
| `finish.contact` | Side, nose and tail insets in metres. Maximum 0.05, 0.10, 0.10 respectively |

For a `car` or `player`, use `finish.`. For a matching `traffic.N` use `fleet.N.` instead, excluding the cabin. Declare `vehicle` and add `physics` when using contact margins. Set mesh bounds, axles and lighting heights in the model record as usual. Insets only remove overhang from the contact shape. They never move the mesh or wheels.

```ini
finish.cabin=touring
finish.rims=sport
finish.trim=C2AA84
finish.headlamp=FFEDCB
finish.taillamp=FF271A
finish.contact=0.01,0.03,0.02
```

## API 2 · Independent HUDs and driving panels

Find the preinstalled [Relay example](examples/relay.hud/mod.ini) in Manager. Enable it and launch a drive. **F10** opens and closes the panel. **Escape** closes it before pausing. Workshop's HUD and vehicle templates also demonstrate the new fields.

Use `capabilities=hud`. Choose `hud_mode=overlay` (default) or `hud_mode=replace` for an independent layout in Sport, Classic and split screen. Replacement requires a hud element. Menus, mandatory warnings and race start remain game-owned. Legacy widget entries still work on the original Sport layout.

```ini
element=hud,dial,rpm,1050,500,190,190,FFA645,255,8000
element=hud,label,SHIFT,1120,639,70,20,FFFFFF,255,1,rpm,7000,12000
element=popup,panel,-,440,280,400,120,101820,240,1
element=popup,action,weather,470,320,340,28,FFBB77,255,1
```

Each element takes `layer,type,field,x,y,width,height,RRGGBB,opacity,maximum`. Coordinates start at the top left of a centered 1280×720 canvas scaled uniformly per viewport. Layers are hud and popup. Later lines draw above earlier ones in each layer. Allow up to 256 total. Opacity ranges from 1 to 255. Use a positive maximum for gauges and 1 for labels. Append `,field,low,high` for inclusive visibility conditions on visual elements.

- Use panel with a dash as the field, label with printable ASCII up to 64 characters without commas, or text with telemetry. Text height is 10–128.
- Use bar, lights or dial for numeric telemetry. Dials are square, at least 48 units wide. Telemetry includes speed (km/h), mph, rpm, gear, distance (km), time (seconds), integrity (percent), score, best, chain, combo, load (lateral g), fps and district (text only).
### Interactive popups

Try [Pit panel](examples/pit.panel/mod.ini) on a build with interactive popups. This is an optional API 2 extension. The previous 2.2.0 release supports the older `popup,action` format. Keep that syntax for packages targeting older players.

**F10** opens and closes the panel while driving. Click a control, drag a slider, or use **Tab** and **Shift+Tab** to focus a control. **Enter** activates a toggle or button. **Left/Right** and **−/+** step a slider. **Home/End** jump to its limits. **Escape** always closes the panel first. Driving bindings take priority for every local player. Use the keyboard if left click controls a car. The car keeps moving while the panel is open.

Use `popup` for the centered canvas. Use `popup@tl`, `popup@tc`, `popup@tr`, `popup@cl`, `popup@cc`, `popup@cr`, `popup@bl`, `popup@bc` or `popup@br` to anchor a group to a viewport corner or edge. On a right anchor x is the inset from the right edge. On a bottom anchor y is the inset from the bottom. A centered axis uses the original canvas coordinates. Each view scales the same 1280×720 design, including split screen.

```ini
element=popup@br,glass,-,28,28,312,138,142135,246,1
element=popup@br,toggle,local.speed_mph,44,108,280,36,76F3BF,255,1
element=popup@br,slider,engine,44,44,280,52,76F3BF,255,1
element=hud,text,mph,60,350,100,32,FFFFFF,255,1,local.speed_mph,1,1
```

| Type | Field | Behavior |
| --- | --- | --- |
| `glass` | `-` | Translucent tinted gradient and light-catching edges. Use `panel` for a flat fill. |
| `action`, `toggle` | `weather`, `fps`, `camera_fx`, `layout` | Quick keys F6 through F9 respectively. Online weather is locked. A replacement HUD locks the Classic layout switch. |
| `slider` | `master`, `engine`, `cockpit_fov`, `chase_fov` | Audio ranges from 0 to 100 percent, cockpit from 50 to 95 degrees, chase from 45 to 80 degrees. |
| `toggle`, `slider` | `local.name` | A package-private number starts at zero and lasts for this session. Toggle values are 0 or 1 and sliders run from 0 to 100. Use the field as numeric telemetry or in a visibility condition. |
| `button` | `close` | Dismisses the popup. |

Names after `local.` use 1–20 lowercase letters, digits or underscores. Use a single control per target. Keep new switches and buttons at least 104×22, and sliders at least 104×32. The last numeric field stays 1 for controls. The game owns their ranges, labels and bindings. Controls draw over decoration, with the last matching control receiving clicks. Leave room for race warnings and avoid overlapping controls.

Only visuals accept visibility conditions. Controls cannot issue commands, request arbitrary keys, synthesize input, write files or change network rules. Built-in settings use the normal profile save path. Slider drags update live and save once on release.

## API 2 · Vehicle finishes and sound

**Try [Ember GT](examples/ember.gt/mod.ini).** Drag the entire ember.gt folder onto RevlineManager, enable it, choose Play and select Ember GT in the Garage. Switch to cockpit view for the digital speedometer, RPM gauge and custom flat-bottom wheel. Try Graphite at night to see the amber lighting. The example reuses the CC0 Strata RS body with trim tags and keeps stock handling.

To experiment, change one finish value at a time, reinstall the folder and relaunch. For a separate car, change the folder, id, name and car display name together. The instrument cluster is separate from the on-screen HUD. Use finish.trim for tagged trim, finish.cabin for coupe, touring or rally, and finish.headlamp / finish.taillamp for light tints. Headlamp RGB minimums are 176, 176, 128. Tail lights require red at least 192 and green and blue at most 80.

Use `capabilities=vehicle` and a car or player OBJ declaration. Add these keys to mod.ini. Reinstall the same ID to update. Geometry still uses the OBJ dimensions and axle data defined above.

| Key after finish. | Accepted values |
|---|---|
| steering / cluster / accessory | sport, touring, rally, classic / twin, sport, digital / gauge, miniature, none |
| dash, upholstery, wheel, stitch, instruments, ambient | Individual six-digit RGB colors. Wheel here means steering wheel. |
| rims, rim_color, tire_width, stance | sport, touring or rally, RGB (000000 automatic), width multiplier 0.85–1.18, offset per side −0.045 to 0.045 m. Visual only. |
| lamp_shape, lamp_offset, lamp_width, lamp_height | bar or round, ±0.05 normalized body distance, width 0.65–1.15, height 0.70–1.25. Offset also moves the beam origin. |
| underglow | RGB, 000000 off |

Exterior fields also work with the matching fleet.N prefix on traffic models. The single built-in accessory uses a fixed mount. Use the cockpit fields below for custom locations.

Use `capabilities=audio` for local sound layers. Each of `audio.engine`, `audio.traffic`, `audio.environment` and `audio.ui` takes a local filename such as `motor.wav`. Bundle files beside mod.ini. Use 48 kHz mono 16-bit PCM WAV, 0.05–20 seconds and at most 2 MiB per clip. Engine loops follow RPM (reference 3600 RPM), traffic follows proximity and pan, and ambience follows cabin damping. These three mix with existing sounds. UI replaces the click. Clips decode before playback. HUD-only and audio-only packages do not require matching multiplayer installs.

## Custom cockpits in API 2

Use Revline 2.3.0 or later. Declare `api=2`, `game=>=2.3.0 <3.0.0`, `capabilities=vehicle` and either `car` or `player`. These optional parts are visual. They leave controls, physics and collisions unchanged. Use the same package on all peers. The vehicle fingerprint includes the new values and the contents of referenced OBJ files.

Start with the example folder, including [wheel.obj](examples/ember.gt/wheel.obj) and [flame.obj](examples/ember.gt/flame.obj). Distances use metres with positive X to the right, Y up and negative Z forward. Angles use degrees.

```ini
finish.steering_obj=wheel.obj
finish.dash_item=gauge,RPM,0.035,0,-0.82,0.95,-12,FFB657
finish.dash_item=prop,flame.obj,0.225,0,-0.815,0.9,4,FF832E
finish.dash_item=sticker,EMBER GT,0.43,0,-0.82,1.1,-12,FFE4B8
finish.shifter=0.015,0.032,-0.085
finish.pedals=-0.015,0.052,-0.032,1
finish.mirrors=0.015,0.01,0,1.05,3
finish.glass_tint=254256,0.075
```

**Steering wheel.** Choose `finish.steering_obj` or a built-in `finish.steering` style. Center the hub on the OBJ origin, facing +Z. The game rotates it with steering. Keep every face within a 0.207 m radius in XY and ±0.045 m in Z, with at most 4,096 triangles. The loader checks the front silhouette on an 8 mm grid. Connect both grips to a substantial hub, extend the grips beyond ±0.112 m and keep a clear opening above the hub for the gauges. Test at full steering lock. Use `usemtl paint` for the wheel color, `usemtl trim` for trim, or six hex digits for fixed color. Cockpit meshes exclude glowing faces.

**Dashboard.** Use up to six `finish.dash_item` lines in place of the single accessory. Each takes `type,source,x,lift,z,scale,yaw,RRGGBB`. A gauge reads `RPM`, `SPEED` or `LOAD`. A sticker uses 1–12 uppercase ASCII letters, digits or spaces. A prop references a local OBJ with up to 512 triangles and a base at Y=0. Keep X and Z within ±0.06 m, radial distance in XZ at most 0.066 m, and Y between 0 and 0.12 m. The mount color controls the gauge accent, sticker backing or prop paint.

| Mount parameter | Allowed range |
| --- | --- |
| X | −0.68 to −0.61 or −0.05 to 0.55, leaving the cluster clear |
| Shelf lift | 0 to 0.025 |
| Z | −0.95 to −0.72 |
| Scale and yaw | 0.6 to 1.2 and −45° to 45° |

Leave at least 0.066 m times the sum of two scales between mount centers in XZ. The game accounts for the shelf slope.

| Key | Arguments and ranges in order |
| --- | --- |
| `finish.shifter` | Right-side lever offsets X −0.08 to 0.10, height −0.03 to 0.05, Z −0.10 to 0.11 |
| `finish.pedals` | Offsets X −0.05 to 0.045, Y −0.04 to 0.08, Z −0.06 to 0.10, scale 0.7 to 1.2 |
| `finish.mirrors` | Both mounts, outward −0.05 to 0.08, Y −0.035 to 0.075, Z −0.09 to 0.08, scale 0.85 to 1.2, yaw −12° to 12° |
| `finish.glass_tint` | RGB hex and opacity 0 to 0.22 |

Try a wide cockpit FOV to see lower controls. Some parts will fall outside the screen at narrower angles. Run the package validator and preview from the driver's seat before distributing your mod.

## API 3 cabin and world additions

Use these entries with the corresponding interior, graphics or map capabilities.

```ini
finish.clutch=stock,0,0,0,1.1
finish.brake=brake.obj
finish.accelerator=off
finish.passenger=guest.obj
render.skybox=coast.png
map.lamps=auto,lamp.obj
```

Each pedal accepts off, stock or an OBJ with optional x,y,z offsets in metres and scale (0.6 to 1.35). Limit each to 1024 triangles. Passenger OBJ replaces an enabled passenger, up to 8192 triangles. Use a 2:1 PNG panorama, a 6:1 PNG strip (front, right, back, left, top, bottom) or a sky OBJ up to 16384 triangles. Lamps accept auto, on or off and an optional OBJ up to 1024 triangles. Use map.scenery for groups and roadside props for replacements. Road geometry stays fixed.

## API 3 additions in the polish branch

### Car-specific sound, wheels and lamps

An audio.engine WAV in a car or player package follows that model. Include audio in capabilities. An audio-only pack still supplies the default layer. Camber is in degrees (-12 to 6). Negative values tilt the tops inward. Lamp Y and Z offsets use local metres, positive toward the roof and rear respectively. The Y limit is ±0.5 and Z is ±0.75. Lamp width, shape, height and horizontal offset affect both ends.

```ini
audio.engine=v12.wav
finish.camber=-3
finish.front_lamp_y=0.04
finish.front_lamp_z=0.10
finish.rear_lamp_y=-0.03
finish.rear_lamp_z=-0.08
finish.lamp_shape=round
finish.lamp_width=1.05
finish.lamp_height=0.95
```

### HUD

For API 3 use text_center or label_center to center within the element rectangle. Append one or two numeric triples. Both ranges must match, inclusive. A local toggle belongs to the same package. Controls themselves remain unconditional.

```ini
element=popup,toggle,local.speed,30,50,200,36,ffffff,255,1
element=hud,text_center,speed,540,590,200,64,ffffff,255,1,local.speed,1,1,speed,1,500
```

### Interior

Use off or the same nine fields as finish.object (file, x, y, z, scale, pitch, yaw, roll, RGB). Lever and handbrake motion pivots around the mesh origin. Console replacement hides the stock console group including vents. Use frame, beam or a mesh for wipers. Model one blade along local X from 0 to 0.60 m, within ±0.04 m on Y and Z, up to 512 triangles.

```ini
finish.console=off
finish.lever=knob.glb,0.015,0.45,-0.30,1,0,0,0,444444
finish.handbrake=lever.obj,0.08,0.42,-0.1,1,0,0,0,222222
finish.wipers=beam
```

### API 3 rendering extensions

API 3 defaults to 12 MiB of triangle records and 16 MiB of mesh input per package. OBJ packages may request up to 40 MiB of triangle records (953,250 triangles with 44-byte records). The binary importer keeps its own 500,000 triangle ceiling. For an extreme vehicle or studio, set both budget fields below. OBJ, GLB and FBX share this count, including triangulated polygons. The active set shares 64 MiB of triangle records. Extreme geometry can reduce frame rate and exhaust graphics memory. Test on low settings before distribution. Traffic, scenery and cabin attachments retain their smaller limits.

```ini
budget.triangles=500000
budget.mesh_bytes=33554432
```

A graphics package can use these optional garage fields. Camera coordinates are side, forward and height in metres, then yaw, pitch, roll and vertical field of view in degrees. Put camera after studio when using both. Camera effects take orbit amplitude in degrees, vertical travel in metres and period in seconds. For a static camera omit the effect. UI fields are horizontal fraction of available space, first row Y at 720p, row spacing, four RGB colors (idle, focused, label, accent) and flat or chip. The stock actions and heading remain.

```ini
render.garage=studio.obj
render.camera=0,-5,1.6,0,-8,0,55
render.camera_fx=12,0.12,20
render.garage_ui=0.9,195,56,202534,33589A,FFFFFF,9DC0FF,flat
```

For a living sky, use a 2:1 day PNG and a night panorama. The renderer blends between them as darkness increases from 0.30 to 0.72. Stars take count (0–4096), drift multiplier (−12 to 12), twinkle intensity (0–1) and meteor switch (0 or 1). The extra bright stars remain when small star count is zero.

```ini
render.skybox=night.png
render.skyday=day.png
render.skylife=on
render.stars=900,1,0.35,1
```

### Static assets, garage and map

Select a centered car in Manager using Install files, or reference .obj, .glb or .fbx in a package. Use metres, Y up and nose along negative Z. Binary scene imports flatten static triangle geometry with node transforms. No external resources, animation or embedded textures. Use material names paint, trim, RRGGBB or glow_RRGGBB. Unknown names fall back to paint. Use uncompressed GLB with embedded buffers and float positions. API 3 uses the package budget below. Specific mounts retain lower limits.

With the graphics capability, build around the car at the origin. Supply a floor and walls. Studio fields are camera side, forward distance, height, target height, darkness from 0 to 1 and menu edge. Keep the camera at least three metres from center horizontally. Garage geometry counts toward the API 3 package budget.

```ini
render.garage=studio.glb
render.studio=-3.5,-5.4,2,0.8,0.2,right
```

With the map capability, repeat map.hide up to 128 times to omit generated objects by anchor. Fields are kind, route metre, signed lateral offset and search radius in metres. Positive lateral means right. Kinds are tree, hill, rock, boat, city, crane, freight, sign, bridge, tunnel, lamp, terrain and all. Terrain operates on strips anchored 12 m from center. Use prop with the environment capability for replacements. A radius can match several anchors. Decorative subparts and background skyline layers do not each have IDs. Roads remain intact.

```ini
map.hide=lamp,80,9.62,1
map.hide=tree,300,-20,4
```

### Optional service panel

```ini
finish.panel=@SERVICE,0,0.91,-0.78,1,-15,99FFEE
```

The game reads up to 16 uppercase letters, digits and spaces from Panels/MOD_ID.txt under the local Revline data folder. Data older than 40 seconds displays OFFLINE. No network or code runs from the mod.

To authorize a service for one package, run the included SmartPanel.mjs with Node 20+ yourself. Replace the example origin with your trusted HTTPS JSON service. The last argument selects a dot-separated JSON field. An optional fourth argument overrides the Revline data directory. Stop with Ctrl+C.

```sh
node SmartPanel.mjs my.car https://example.org/status item.name
```

The bridge polls every 15 seconds without redirects. For private services set REVLINE_PANEL_TOKEN and REVLINE_PANEL_ORIGIN in the bridge process environment. The origin must exactly match the service, including https:// and any nonstandard port, without a trailing slash. Never put tokens in URLs, packages or project files. Token acquisition and refresh are external.

### Patch formats

Drop individual .patch or .rvpatch files together or put them in a ZIP with optional .txt or .md notes. Patch Update accepts the same ZIP. Keep packages containing mod.ini separate from patch bundles. Review all commands and confirm once. The author label is self-declared. The manager stages the entire selection before committing it. Failed validation leaves the old selection intact. Use Library → Roll back patch to restore a prior version. Disabled updates stay disabled.

```text
REVLINE-PATCH 1
id wider-decals
version 1.0.0
author Example Studio
game >=2.4.0 <3.0.0
set manager.decal_size=wide
```

Drop a .rvlivery into Workshop for the currently selected car. In the Livery Editor a dropped PNG is artwork. Elsewhere images prompt for background replacement and audio prompts for menu music replacement. Profiles and themes use their respective importers.

The garage depth fix is built in. Dropping the original garage-depth-fix.patch reports that it is already included. Other Git diffs require a source build. Keep the game and Manager from the same distribution. Windshield blades follow the cockpit mount and body motion. Custom bodies without glass geometry metadata use an estimated exterior plane.

Workshop accepts REVLINE-PATCH 1 text up to 8 KiB in .patch and .rvpatch files, including a UTF-8 BOM. A Git source diff such as Part2.patch requires the matching compiled game update. It cannot run as a Manager patch.

### Mod Workshop

Open Workshop → Mod Workshop. Create a starter or load a project folder, mod.ini or single-package ZIP. Files outside Projects are staged into a new copy. Resume reopens the last project and split layout. The editor saves mod.ini every five minutes and on close. Save before using a second editor. If the file changes externally the editor refuses to overwrite it.

Fetch filters installed packages by the current subject. For example, install Korvid RS6, start a Car project and choose Fetch → Korvid RS6 to open a private copy. Import or drop an OBJ, GLB or FBX to update the car filename, then check dimensions in the car declaration. For Interior, a dropped model adds a finish.object line. The Garage starter includes Halo Studio when examples are installed. Copy an OBJ from another project to reuse its geometry. Click filenames to copy them. Images without an automatic binding appear as asset comments until referenced.

Previews use a private snapshot. Car projects use the in-process vehicle renderer shared with Livery Editor. Click to capture controls, drag or press A/D to orbit, use W/S or the wheel to zoom, and press Escape to release. Interior, HUD, garage, sky and road previews show game-rendered frames with zoom controls. The editor marks malformed lines and quoted unknown keys when it can locate them. A failed render retains the previous view. Handling-only packages have no visual preview. Export → Separate builds a single mod ZIP. Bundled includes required dependency folders, so check redistribution rights. Both validate before writing to Exports. Increment version before exporting the same name again.

### Custom garage pages and vehicle menus

Try [Halo Studio](examples/halo.studio/mod.ini). Install that folder in CM and enable it alongside a car. It includes a complete showroom mesh, paint switcher, vehicle browser, randomized selection, specifications page and Practice button. Use one garage UI at a time. Escape returns from a custom page to main and from main to Home.

With API 3 and capabilities=graphics, repeat render.garage_item to replace the Garage menu. Each row takes page, action, caption, x, y, width, height, font size, text RGB, background RGB, focused RGB, style, delay, duration, slide X and slide Y. Use a centered 1280 × 720 canvas. Positions are top left. Times are seconds. Set delay and duration to zero to display immediately. Items draw in file order within a shared 512 KiB item allocation budget. Use comma-free captions. Flat, chip and outline are written in lowercase.

```ini
render.garage_item=main,car,< {car} >,50,540,350,58,22,FFFFFF,152536,15604A,chip,0,0.3,-24,0
render.garage_item=main,page:spec,Details,50,610,350,58,22,FFFFFF,152536,15604A,chip,0.1,0.3,-24,0
render.garage_item=spec,label,Grip {grip}%,50,80,280,60,30,FFFFFF,000000,000000,flat,0,0.2,0,12
render.garage_item=spec,back,Return,50,610,350,58,22,FFFFFF,152536,15604A,flat,0,0.3,-24,0
```

- Start on main. Every page needs an interactive control. Use page:name to open another page. Up/down cycles controls in declaration order. Click or press Enter to activate.
- Use car and paint for two-way selectors. Use prev, next, random, paint_prev, paint_next and reset (stock paint) for direct actions. Use drive for Practice and back for menu navigation. Label and panel draw decoration without a hit target.
- Captions accept {car}, {paint}, {index}, {power}, {grip} and {brakes}. Tuning values are relative percentages. See the example for case-sensitive action names.
- Repeat render.garage_shot within the per-track memory budget. Supply page, seconds to next shot, side, forward, height, yaw, pitch, roll and vertical FOV. A single shot holds position. Multiple shots interpolate and loop in order. Entering a page restarts its animation. Use continuous angles across the 360 degree boundary.

```ini
render.garage_shot=main,8,-4.3,5.8,1.8,143.45,-8,0,44
render.garage_shot=main,8,-5,4.8,1.35,133.83,-5,0,44
render.garage_shot=spec,6,5.6,-3.8,1.65,-55.84,-7,0,46
```

Use the bounded event commands below for custom actions. Native executable callbacks and arbitrary host scripts remain unavailable.

### API 3 cinematic tracks

The optional idle shot track starts after inactivity. Pointer travel, keyboard and controller activity wake the menu. The first click while mostly hidden only wakes it. The default delay, blend in, blend out and page transition times in seconds are shown below. Use zero for an instant page cut. A page needs its own shot track to blend into idle. Each track has a 64 KiB key budget. Page count follows the manifest and layout budgets.

~~~ini
render.idle=5,2.2,0.8,1.1
render.track=main,ease,1
render.track=idle,linear,1
render.garage_shot=idle,5,0,-5,1.5,0,-7,0,50
render.garage_shot=idle,5,5,0,1.5,-90,-7,0,50
render.garage_shot=idle,5,0,5,1.5,180,-7,0,50
render.garage_shot=idle,5,-5,0,1.5,90,-7,0,50
~~~

Each track takes a page name, ease or linear and speed multiplier (0.05–10). Idle defaults to linear. Other tracks ease to a pause at each key. For continuous photo orbits add render.track=camera,linear,1 and the equivalent for clean. Keys now interpolate around the car along the shorter arc. Use intermediate keys for turns of 180 degrees or more. Review close shots against your largest car.

### API 3 vehicle glass and wheel mounts

Add these optional vehicle fields to a car or player package. All distances use metres. Glass follows the cockpit eye mount and body motion. The default plane follows the shared pillars. Specify lower Y, lower Z (negative forward), rise, rearward run, half width and whether to reuse the plane in normalized exterior body coordinates (0 keeps automatic exterior placement). Blade pivot X and length use the 1.4 wide reference glass. Park angle and sweep use radians. Speed multiplies the rain-dependent motor rate. Existing beam, frame and coloured OBJ blades use the same pivots and scale. Use finish.wipers=off for baked blades. Remove static blades from the source mesh when using generated ones.

~~~ini
finish.glass_plane=0.823,-1.088,0.523,0.853,0.703,0
finish.blades=-0.63,-0.035,0.60,0.04,1.37,1
finish.glass_fx=1.4,2,0.08,0.05,0.9,775533,C0CCDD,CCFFFF
finish.wheel_offset=0.02,0,0,0.02,0,0,0.04,0,0,0.04,0,0
~~~

Glass effects take droplet density (0–3), streak multiplier (0.25–6), dust and haze (0–1 each). Weather must be enabled. Optionally add all four trailing fields for the fraction of dirt removed (0–1), dirt RGB, interior haze RGB and stock blade tint RGB. Mesh blades retain their authored colours. Wet sweeps clean the area traversed by either blade. Haze stays on the inside. Returning to the menu, disabling weather or jumping more than 75 metres resets the wash. Four-field presets keep static dust. Wheel triples are outward, up, rearward for front left, front right, rear left, rear right. Limits are ±0.25, ±0.15 and ±0.35 m. Tandems inherit rear adjustments. Positions affect visual steering and camber pivots only. Collision dimensions remain shared.

### Menu events and art (graphics capability, API 3)

Try examples/prism.room as a whole folder. It uses two instances of the same ring, a custom Home screen, a detail camera, a rotation switch and an idle orbit. Use examples/coast.squall separately or together. These new keys require the expanded engine. For older versions remove the new fields and replace emit buttons with conventional actions. Old packages need no new declarations.

- Use render.home_item with the same 16 fields as render.garage_item, page home and actions panel, label or button. Provide exactly ten buttons in this order — Endless, Rush, Practice, split screen, multiplayer, records, settings, controls, garage and quit. Reposition freely. The stock screen handles alerts. Legacy items use the centered 1280 × 720 safe area. Extended items can anchor to the full viewport.
- Use RRGGBB or RRGGBBAA in any item colour. For a panel, style bar:power, bar:grip or bar:brakes shows the resolved tuning up to 150%. Style bar:0 reads slot zero on a scale of 0–100. Focus colour is the filled portion.
- Declare render.image=logo.png before using image:logo.png as a panel or button style. The background and focus colours tint the image. Use FFFFFFFF for its original colour. A font:filename.png style draws monospace text from an ASCII bitmap atlas with 16 columns, 8 rows, code 0 upper left. Use a transparent background and white glyphs. A damaged texture falls back to normal drawing. Up to 128 lowercase local PNGs, 4096 per edge, 8 MiB compressed each, 48 MiB combined source and RGBA. Workshop exports referenced images and layer meshes.
- Commands run in declaration order inside the menu. No file, network, native code, loops or recursive dispatch. Each of 128 named events permits 64 instructions. Invalid commands, slot numbers and missing tracks reject the package. State resets on entering the garage.
- render.on=event,operation,argument,amount handles open, activation of simple built-in actions such as next and paint, or a custom emit:event button. A handler on a built-in action runs first. Use emit to replace its behaviour. Operations set, add and toggle address slots 0–15. Values are integers 0–100, add accepts signed amounts and clamps. Toggle flips between zero and 100. Use {s0} through {s15} in captions. Operation when stops the rest of this handler unless the slot equals amount. Camera selects a track or auto to follow the page. Spin sets vehicle degrees per second from −100 to 100. Supply zero for ignored numeric fields.

~~~ini
render.on=open,set,2,35
render.on=boost,add,2,10
render.on=boost,when,2,100
render.on=boost,spin,-,15
render.garage_item=main,emit:boost,Boost {s2}%,60,400,230,50,20,FFFFFF,183044CC,227755,chip,0,.2,0,8
render.garage_item=main,panel,-,60,456,230,5,10,FFFFFF,183044,66FFCC,bar:2,0,.2,0,8
~~~

### Scene layers and environment

With render.garage present, repeat render.layer=ring.obj,none,0,0.01,0,12,0,10,1,1 for instances. Fields are local mesh, declared PNG or none, XYZ in metres, Y spin (±180 degrees/s), vertical oscillation amplitude (0–20 m), period (0.2–600 s), opacity and texture repeat distance (0.01–100 m). The dominant face axis determines planar coordinates. Use glow_RRGGBB for emissive colour. Opaque layers share compiled geometry, translucent layers draw in declaration order after opaque ones. Order transparent meshes far to near. Up to 256 layers, subject to the active triangle allowance counted again for drawn instances. The base mesh stays static. Author a separate layer for moving parts.

~~~ini
render.weather=rain,2.2,0.5
render.particles=1.35,1.15,1.25,CCECFF,42,0.96,0.22,1.4
~~~

Particle fields control density (0–3), fall multiplier (0.1–4), width (0.1–8), rain RGB, storm cycle seconds (0 disables or 2–600), peak rain (0–1), coastal wave height (0–0.6 m) and wave speed multiplier (0.1–5). Weather cycles blend visual rain from the route level to peak and back. Grip, synchronized route data and collision remain unchanged. Waves require coastal terrain.

### Ultra studio lighting

Enable Ultra and add one to four render.emitter rows to a garage. The same sources light the studio and the advanced car finish in eye space. Each row takes type (point, directional, spot or area), local XYZ, beam direction XYZ, RGB, intensity (0–100) and spread (0.01–89). Directional lights use the beam direction only. Spot spread is the outer half-angle in degrees. Area approximates a soft source using its radius in metres, apparent size and facing. Supply a positive spread for point and directional sources even though it is ignored. Surface controls overall studio roughness (0.12–1), metallic (0–1) and ambient gain (0–2). The studio shader uses the engine GGX lighting function. Existing glow materials remain self-lit. Legacy OpenGL and lower settings keep vertex colours. This pass does not generate shadow maps or capture the room for reflections.

~~~ini
render.surface=0.48,0.15,0.5
render.emitter=area,-2,4,2,0,-1,0,FAFBFF,35,1.5
render.emitter=spot,3,3,-3,-1,-1,1,6DFFF2,40,38
~~~

Manager uses artist screenshots first. Without screenshots it caches two game views. Home and studio previews include custom controls. Prop views center the largest placed mesh from two angles. A bundle may use its second view for another category. Full images, thumbnails and generated captures use file names, timestamps and sizes to detect changes.

### Responsive placement and interaction colours

Both menu item types accept an optional six-field suffix after slide Y. Use all six together. Horizontal and vertical anchors are fractions of the extra viewport space after uniform scaling. Set 0 to align left or top, 1 to align right or bottom, or 0.5 for the classic centered layout. Use stretch on either axis to expand the item by the extra space. Input and drawing share the same bounds. The last four values are hover, press and selected RGBA colours and a state slot (−1 disables selection). A nonzero slot selects the item. A click or activation shows the press colour for 140 ms.

~~~ini
render.garage_item=main,car,< {car} >,60,600,310,52,20,FFFFFF,142133CC,306050,chip,0,.3,-10,0,0,1,247E72,193E52,1E4847,-1
~~~

### Vehicle reflections and contact shadows

For an opaque horizontal floor at Y=0, add render.floor=5,0.32,0.65. The fields are circular receiver radius (1–60 m), reflection gain (0–1, zero disables) and blur (0–1). Keep the receiver inside the authored floor. With Ultra reflections enabled, the renderer mirrors the selected car into a reduced-resolution target capped at 1280 × 720. This pass uses the simpler vehicle shading path and clips below the floor. Set the first emitter as your key light. It controls the direction and strength of the approximate cast shadow. Wheel contacts still follow the vehicle's base track and axles. Other platforms or non-horizontal surfaces need their own baked treatment.

Camera interpolation keeps low shots outside the car's rectangular footprint plus 0.16 m. Raise keys above the roof for overhead inspection.

### Extended solo paints

Repeat render.paint=Solar Flare,FF691F in a graphics package. Use printable comma-free names of up to 36 characters and six hex digits. Entries appear after the original eight in both garage paint selectors. Move left from Lagoon to reach the last added swatch. The engine budgets 128 KiB of swatch records and caches a single additional paint display list. These session colours work in solo driving and the garage. The last standard paint remains saved for restarts, split-screen and network compatibility. A custom model needs paint-tagged geometry.

### Garage event redirects

Handlers receive open on garage entry, idle and wake once per transition with an idle track, and car_changed or paint_changed after selector actions. A page command switches to a validated interactive page, resets focus and restarts its entrance animation. On a built-in control it consumes the original action. A guarded redirect lets authors override the control only when a condition matches. Dispatch is synchronous and never chains to destination handlers. The final page wins.

~~~ini
render.on=paint,when,3,100
render.on=paint,page,finishes,0
render.garage_item=finishes,page:main,Return,52,600,200,44,18,FFFFFF,112030CC,156657,chip,0,.2,0,0
~~~

Set slot 3 to 100 from another handler to enable this redirect. Escape still returns to main.
