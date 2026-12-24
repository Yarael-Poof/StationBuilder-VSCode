# controller

Game controllers (Xbox One, Steam Deck): how they are read, the button layout, and testing through Proton - 2026-12-23

Asked for by the user on 2026-12-23: fly with a controller, move through the panels with the D-pad, detect a controller
by itself and show its glyphs in place of keys. Xbox One and Steam Deck first. The layout was agreed from pictures.

- **Reading:** `controller.h/.cpp`. XInput on Windows, loaded at run time (SFML uses DirectInput there, where both
  triggers share an axis); `sf::Joystick` elsewhere. The last thing used, pad or keyboard, decides what is shown.
- **At the helm:** left stick turns, RT thrust, LT back, LB/RB slide, A presses, B lets go, Y nav map, Menu pauses.
- **On foot:** left stick walks, right stick looks (press = back to the player), RT/LT zoom, LB/RB hand slot, X torch,
  A takes the helm.
- **Nav map:** left stick moves a pointer, A picks, X sends the ship there, LB/RB changes between nav and sector map.
- **Glyphs:** `controllerGlyphs`, tokens such as `[rt]`. Steam Deck names (L1, R2...) when `SteamDeck=1`.
- **D-pad:** `padMenu` drives ImGui's own navigation. New panels use `padMenu::windowFlags()` in place of `NoNav`.
- **Not reachable by D-pad:** the debug teleport panel (user's decision: no key or button for it).
- **Small screens:** a desktop under 1920 x 1080 gets a borderless window that fills it.
- **Tests:** `controller_test`, `padmenu_test`; render `controller_render`.
- **Proton:** the MSVC build was run at 1280 x 800 on GE-Proton11-17 in a cloud session, with a stand-in
  `xinput1_4.dll` for the pad and software drawing. The user tested the build and had it merged on 2026-12-24.

**How to apply:** give every new key a place on the pad or leave it to the keyboard on purpose, and add it to the guide
(`guide.cpp`), never to a panel.
