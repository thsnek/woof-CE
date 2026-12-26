#!/usr/bin/env bash
# Run in a new directory containing the extracted Android runtime CI artifact.
set -euo pipefail
version="${1:?pass Android version}"
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
rt="velqi-android-runtime-$version-arm64.tar.gz"
overlay="velqi-desktop-android-$version-arm64.tar.gz"
patch="velqi-android-patch-$version-arm64.tar.gz"
sha256sum -c "$rt.sha256" "$overlay.sha256"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir "$work/usr"
tar -xzf "$overlay" -C "$work/usr" --strip-components=1
tar -xzf "$rt" -C "$work" ./usr/bin/velqi-apk-session ./etc/velqi/version ./etc/firefox-esr/zz-velqi.js
test "$(cat "$work/etc/velqi/version")" = "$version"
test -s "$work/usr/share/velqi/ota.pem"
test -s "$work/usr/share/themes/VelqiLight/gtk-3.0/gtk.css"
bash -n "$work/usr/bin/velqi-apk-session"
tar -czf "$patch" -C "$work" .
sha256sum "$patch" > "$patch.sha256"
tar -tzf "$rt" >files
for bin in velqi-shell velqi-setup velqi-apk-session Xtigervnc firefox-esr; do
    grep -Fx "./usr/bin/$bin" files
done
grep -F '/libpixbufloader-svg.so' files
for f in "$rt" "$overlay" "$patch"; do
    echo "$f $(stat -c%s "$f") $(sha256sum "$f" | cut -d' ' -f1)"
done | tee runtime-assets.txt
