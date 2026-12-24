# Roadmap for the C Vulkan host

This roadmap lists what remains to be done. It is based on `docs/` and the code in `host_c/`. No code changes are made by this document.

## Done so far

- C Vulkan host builds with `zig cc` and runs area models.
- Orbit camera with collision; tank player movement; gravity and floor snap.
- Per-state model swapping (Stand, Walk, Run, Turn, Reverse, Sit, Skip) with correct frame counts.
- Smooth normals, player fade near camera.
- Collision mesh from static groups; helper groups hidden.
- Tap interactions and `_AllowPickup` gate.
- NPC model swapping and chicken spawn.
- Area traps (touch volumes).
- Animation playback at 30 fps; render loop avoids per-frame buffer rebuilds.
- Attic and testroom2 run without crashes.

## Phase 1: Verify the current host

- Run the attic and testroom2. Check camera framing, fade, and tap dialog output in stderr.
- Check Stand, Walk, Run, Reverse, and Turn animations at 30 fps.
- Check NPC model swaps in testroom2.
- Tune camera distance, minimum arm, and fade threshold if needed.

## Phase 2: Rendering and assets

- Fix the magenta pillar / texture issue.
- Check skeletal (skinned) model rendering for Kit and chickens.
- Add on-screen dialog and debug text. Right now dialogs print to stderr only.
- Add texture and model caching for other actors, not only the player.
- Check group and texture counts stay stable across area loads.

## Phase 3: Gameplay host features

- Implement a script scheduler. `Pause`, `MoveToNode3D`, and cutscenes must not freeze rendering.
- Add missing Lua commands used by Testroom and Testroom2 (see docs/gameplay-architecture-and-slice.md section 7.4).
- Add `LuaVar` defaults used by Testroom2 (bead counters, shell game values, flags).
- Add actor-vs-trigger volume tests for all trap modes (Activate, Once, Continuous, NonContinuous).
- Validate tap raycast resolution for overlapping named nodes and `_AllowPickup`.
- Fix floor guard gaps that may block valid movement.

## Phase 4: Areas and content

- Add `BackYard` or intercept the Testroom2 `TestTrap` transition.
- Wire warp callbacks (`MomWarp`, `DadWarp`, `RandallWarp`) if they are no longer empty.
- Test wardrobe (attic trunk). The trunk opens a Flash `Trunk` screen. The host has no Flash renderer, so outfit changes work only through `PlayerActor` plus `ActorAddNamed3D` with a costume type. Decide whether to add a Flash renderer or a host-side costume switch.
- Add more areas one at a time after Testroom and Testroom2 pass.

## Phase 5: Menus and Flash UI

- Decide the approach for `.sdf` files (modified SWF). Options: a gameswf-compatible runtime with Lua hooks, a small set of host UI screens, or bypass menus for the slice.
- Implement the minimum menus needed for full game flow (license, main menu, slot menu, load game).

## Phase 6: Polish and full game

- Save and load (slot records, `LuaVar` serialization).
- Audio (music and sound commands).
- Full 102-command registration and stubs for unused WiFi/minigame commands.
- Visual and gameplay parity check against `refgameplay.mp4`.

## Main risks

- Collision response exact rules are not fully traced. Test against `Collision01`..`Collision05`.
- Script blocking semantics need care. A naive synchronous implementation freezes rendering.
- SDF menus are not directly portable to a standard SWF player.
- Texture and asset loading may hide bugs in named node matching.
