# cloud-notes-sync

The repo carries copies of these notes and the plans (docs/claude/) for Claude Code cloud sessions; re-run scripts/sync_claude_notes.py when notes change

Set up 2026-11-30 at the user's request, so cloud sessions (claude.ai/code, Linux) know what local sessions know:
- `CLAUDE.md` (repo root) imports `docs/claude/notes/*.md` and points at `obsidian/StationBuilder/Claude Plans/`.
- `scripts/sync_claude_notes.py` compiles this memory folder and the game's plans in `~/.claude/plans/` into
  `docs/claude/`, rewriting local plan paths. Cloud sessions may edit `docs/claude/` themselves and say so.
- Tests now live in the repo: `tests/*_test.cpp` (CTest, target all_tests) and `tools/renders/*_render.cpp`
  (target all_renders), with SB_GAME_DIR/SB_WORK_DIR from CMake. Prefer these over scratchpad copies.

**Why:** cloud sessions can't see local memory; the user asked for a way to carry it over.

**Plans live in the repo now** (`obsidian/StationBuilder/Claude Plans/`): edit them there, not in `~/.claude/plans` — the sync script
only copies a plan the first time (on 2026-12-01 it overwrote the cloud's terrain plan notes from a stale local copy;
restored from git).

**How to apply:** after changing a memory note, run the sync script so the repo copy matches (and include
`docs/claude/` in the next commit the user asks for). After pulling cloud work, check `docs/claude/` for notes a cloud
session changed and bring them back into memory. Add new tests to `tests/`, new renders to `tools/renders/`. See
[[vscode-cmake-only]].
