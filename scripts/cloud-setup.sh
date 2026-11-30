#!/usr/bin/env bash
# Installs what the game needs to build on Linux (Ubuntu/Debian): a Claude Code cloud environment's setup script, or any
# Linux box. SFML 2.6 and Boost come from the system packages; ImGui, ImGui-SFML, Eigen and toml++ are fetched by CMake
# at configure time (so the environment needs network access to github.com and gitlab.com).
#
#   bash scripts/cloud-setup.sh
#   cmake --preset linux-debug && cmake --build --preset linux-debug
set -euo pipefail

SUDO=""
if [ "$(id -u)" -ne 0 ]; then SUDO="sudo"; fi

$SUDO apt-get update -y
$SUDO apt-get install -y --no-install-recommends \
    build-essential g++ cmake ninja-build git pkg-config \
    libsfml-dev \
    libboost-serialization-dev libboost-filesystem-dev \
    libgl-dev libx11-dev libxrandr-dev libxcursor-dev libudev-dev libfreetype-dev libopenal-dev libflac-dev libvorbis-dev \
    xvfb libgl1-mesa-dri mesa-utils

# SFML must be 2.6 (older Ubuntu releases ship 2.5, which the CMake files refuse)
dpkg -s libsfml-dev 2>/dev/null | grep -E '^Version' || true
