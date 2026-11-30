# build-env-gotcha

Running cmake --build build/debug without vcvars64 re-runs configure and wipes the CMake cache; write .bat files with the Write tool

Running `cmake --build build\debug ...` outside a vcvars64 environment breaks the build. It happens when
CMakeLists.txt has changed, because ninja then re-runs configure:
- Configure fails ("CMAKE_RC_COMPILER not set").
- It blanks the cache's flags, or deletes the cache outright.

This happened twice on 2026-11-21. Both times the cause was a scratchpad .bat file written with bash `printf` or a
heredoc: `\U`, `\r`, `\2` in the Windows paths were turned into escapes, so the `call vcvars64.bat` line silently
failed.

**Why:** a broken cache breaks the user's VS Code build (Boost and toml++ errors, missing flags) until it is
reconfigured.

**How to apply:**
- Write .bat files with the Write tool, never printf or echo.
- If it happens anyway, run `cmake --preset debug --fresh` under vcvars64 (`_deps` is reused), then rebuild.
- See [[vscode-cmake-only]].
