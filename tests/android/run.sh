#!/usr/bin/env bash
# Run after building the host Qt5 library. Supply its directory as argument 1.
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
moc velqi/apps/setup/AndroidSetupWizard.h -o "$tmp/moc.cpp"
g++ -std=c++17 -fPIC -Ivelqi/libs/velqi -Ivelqi/apps/setup tests/android/setup.cpp \
    velqi/apps/setup/AndroidSetupWizard.cpp "$tmp/moc.cpp" -L"$1" -lvelqi \
    $(pkg-config --cflags --libs Qt5Widgets Qt5Network) -o "$tmp/test"
export VELQI_TEST_HOME=1 VELQI_ANDROID=1 VELQI_RUNTIME=standalone-apk QT_QPA_PLATFORM=offscreen
export LD_LIBRARY_PATH="$1:${LD_LIBRARY_PATH:-}"
for size in '496 1102' '582 1206' '1102 496' '1206 582'; do
    "$tmp/test" $size
done
