# subfloor

Subfloor (under-floor) runs for cables, pipes and item tubes - user decisions of 2026-11-23

Decided on 2026-11-23: cables, pipes and item tubes can run under the floor of floored tiles.

- **They join** what is on the floor of the same tile: one network node, like a junction. Keeping crossing runs apart
  (two nodes a tile) was offered for later if the user misses it.
- **Same rules otherwise:** the same per-tile limit (one cable, one pipe, one tube).
- **Why it helps:** runs under the floor don't take fixture space, so they can pass beneath big machines (which need
  their tiles free of fixtures).
- **Drawing:** hidden in the normal view; a subfloor view shows them.
- **Saving:** a hidden per-object setting, like the line shape "c".
- **Built the same day (uncommitted at first):** the setting is "u", the U key toggles the view, and the content field is
  `under_floor = true`. Taking up a floor takes up the runs under it.

**Why:** the user wants cables and pipes out of the way of the main floor.

**How to apply:** don't add separate under-floor levels or networks without asking. See [[simulation-roadmap]].
