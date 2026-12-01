#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cmake -S "$ROOT" -B "$ROOT/build" -G Ninja -DBUILD_TESTING=ON -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build "$ROOT/build" -j2
ctest --test-dir "$ROOT/build" --output-on-failure
QT_QPA_PLATFORM=offscreen /usr/lib/qt6/bin/qmltestrunner -input "$ROOT/tests/qml"
