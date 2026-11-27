#!/usr/bin/env bash
set -euo pipefail

cd -- "$1"
./Meta/ladybird.py build
cmake --build Build/release --target TestUIQt TestProfileWindow
Build/release/bin/TestUIQt --suite ProfileManager
Build/release/bin/TestUIQt --suite ProfileRouting

profile_window=Build/release/bin/TestProfileWindow
if [[ "$(uname -s)" == Darwin ]]; then
    profile_window=Build/release/bin/Modo.app/Contents/MacOS/TestProfileWindow
fi
python3 ../tests/run-profile-window.py "$profile_window"
