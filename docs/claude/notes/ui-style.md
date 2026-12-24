# ui-style

StationBuilder GUI art direction (amber terminal theme, effects, font) and the user's decisions about it

GUI style decided 2026-11-18: an old-computer terminal look, inspired by CRTerm's amber theme and Elite Dangerous's
orange HUD.
- Dear ImGui is kept.
- Elite Dangerous orange by default (user, 2026-12-23), with amber as the alternative (Shift+F8).
- A small set of accent colours for meaning: danger red, warning yellow, good green, info cyan. These stay separate
  from the amber, so warnings no longer use amber.
- Square corners, 1 px borders, the VT323 font (fonts/, OFL).

Effects apply to the GUI only:
- Implementation: `screenEffects` draws ImGui into a render texture, then adds a faint glow and faint scanlines. F8
  toggles them.
- No CRT curve, except a gentle curve and fade at power-on that settles flat in about 1.5 s.
- New text decodes like hnterm/ImTui (`textDecode` swaps glyph quads in ImGui's draw data for random characters,
  each line settling left to right; window text only).
- The user asked (2026-11-18) that scrolling never trigger the decode. Text that a window, child, text box or tab
  row scrolls into view, and text being typed, shows at once. Cells are keyed in content coordinates
  (Pos − Scroll).
- Text on a progress bar never decodes (user, 2026-12-24): draw bars with `uiTheme::progressBar`.
- The build menu has a full-width tab row with full titles (the user wanted titles readable, never squeezed). It
  scrolls when there are too many tabs.
- Code is in uiTheme.h/.cpp, screenEffects.h/.cpp and textDecode.h/.cpp.

The main screen, laid out again 2026-12-23 (the user approved mock pictures of it):
- Top left: the hand slots, with the button column under them. Bottom left: a small map of the region round the player
  (localMap), hidden while the nav or sector map is open.
- Top right: time controls, then the object list in tabs (objectList). A click shows details; a double click takes the
  camera there, or opens the sector map for another region.
- Bottom right: one details box, for the selected tile, body or region; the open view's key sits above it. Nothing
  detailed goes in the top right.
- No control hints or explanations on panels: they go in the guide (guide.cpp, F4 or the ? button). Text is 16 px.
- The nav map stays open after an order; the user closes it.

**Why:** the user is unsure of the art direction for the rest of the game (the world art), so the effects stay off
the world and only touch the GUI. They want it "suitable so it's not distracting".

The world lighting is separate from the GUI's screen effects. The user asked for it on 2026-11-22: lit decks, glow,
particles, F9. See [[direction-3d]].

**How to apply:** new panels should take their colours from uiTheme (panel(), accents) rather than hard-coding
black or grey; keep the effects subtle. See [[simulation-roadmap]].
