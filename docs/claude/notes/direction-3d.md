# direction-3d

Engine direction - the user chose to stay 2D (SFML) on 2026-11-22 after comparing 2D and 3D lighting; lighting now in the game (lighting.h); raylib 3D prototype kept for reference

**Decision, 2026-11-22: the game stays 2D (SFML).** The user said "Lets stick with the 2D. I liked the feel you showed
me." Before that (2026-11-21) they had leaned towards 3D for immersion ("space in 2D, literally missing the dimension
of depth, seems strange"), while liking the isometric editor.

How they decided: they compared lighting prototypes side by side. Lighting matters a lot to the feel they want.

**3D prototype (`prototypes/raylib3d/`)** — kept for reference only, not planned for a port.
- It is a separate CMake project, built by `build.bat`, reading `scene.txt` from the `SceneExport` tool.
- Lighting: a sun shadow map, and point lights with shadow cubes (six tiles of a depth atlas, drawn in each vessel's
  frame). Plus glow, particles and emergency power.
- raylib gotchas:
  - The depth test is on only inside BeginMode3D.
  - An empty R32 cubemap isn't supported.
  - The display is 150% DPI scaled (FLAG_WINDOW_HIGHDPI).
  - rlBegin resets the texture.

**The 2D lighting is now in the game** (`StationBuilder/lighting.h/.cpp`, F9 on/off, Shift+F9 settings).
- Normal maps are made from the art's iso-box outline, or hand-made `tiles/<art>_normal.png`. They use screen-space
  OpenGL colours. Top (128,238,191), left (37,82,206), right (218,82,206).
- Glow maps are `<art>_glow.png`, or the art's bright, coloured pixels.
- Room masks keep light in.
- Content fields `light = {...}` and `emits = {...}`.
- Simulation-driven:
  - lamps by power, with red emergency light when power fails;
  - generators' status lights;
  - machines' fire by working speed;
  - sparks from hot cables and trips.
- `prototypes/lighting2d` is now a bench for the game's lighting (CMake target Lighting2DDemo; `shots`, `normalmap`).
- Performance: the normals, rooms and glow pictures are cached. Only the colours, the lights and the composite run
  each frame, about 0.9 ms over unlit in debug.

**Why:** the user is settling the game's art and engine direction.

**How to apply:**
- Build visual features on SFML 2D.
- Don't propose engine ports unless the user raises it again.
- See [[ui-style]] and [[simulation-roadmap]].
