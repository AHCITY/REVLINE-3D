# REVLINE 3D polish branch

This is a test build. Keep the previous public release installed until the live crossplay gate passes.

## Added and fixed

- Car packages keep their engine samples per model. Added camber and front and rear lamp offsets, centered HUD readouts, two simultaneous conditions and room for 256 elements.
- Manual multiplayer gear controls, animated cabin mounts, accelerator alignment and two wiper designs.
- Static GLB and FBX import, custom garage geometry and camera, directional scenery exclusions and an optional player-run HTTPS panel bridge.
- Depth-tested livery guides and shared stock vehicle shape definitions.
- Wallpaper panel opacity, text color, still WebP and GIF support. Workshop recognizes both Revline patch extensions and explains why source diffs cannot be installed.

## Limits and verification

- Public crossplay remains a release blocker. During run 52913086564 both native builds passed, but the host reconnected to signaling while the guest timed out in both directions. The cause is still under investigation. Run 52914072067 adds negotiation diagnostics.
- The garage retains stock navigation with selectable menu side. Scenery uses anchor ranges, not persistent IDs for every decorative component.
- Imported meshes are static. Use named material colors. GIF uses a still frame. Image decoding remains memory bounded.
- External panels require a player-run Node bridge. No bundled OAuth login or token refresh.
- Check visual fit, rain, dashboard motion and audio switching on target hardware. Automated checks cannot verify these by ear or eye.

