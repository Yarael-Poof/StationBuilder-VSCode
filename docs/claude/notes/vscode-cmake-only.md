# vscode-cmake-only

StationBuilder is built only with CMake in VS Code; don't maintain StationBuilder.vcxproj or build with Visual Studio

Work on StationBuilder only through the CMake build (build/debug, Ninja + MSVC) used from VS Code. Don't add new sources to `StationBuilder/StationBuilder.vcxproj` or check Visual Studio builds.

**Why:** the user said (2026-11-14) they'll work only in VS Code from now on; the .vcxproj is stale (old Boost 1.75 and TGUI paths).

**How to apply:** when adding a .cpp, update `CMakeLists.txt` only; new dependencies go in CMake (e.g. FetchContent), with no local-copy include paths for VS.
