#!/bin/bash
# Finish the Debian staging tree before Woof strips package state and holds
# every package. Keep a single main SFS for both installer and update slots.
set -euo pipefail
root=rootfs-complete
chroot bdrv apt-get install -y locales aisleriot gnome-mines gnome-sudoku gnome-nibbles
echo 'en_US.UTF-8 UTF-8' > bdrv/etc/locale.gen
chroot bdrv locale-gen
chroot bdrv apt-get check
chroot bdrv apt-get clean
# Keep Woof's init, kernel, accounts, desktop, networking and boot configuration.
rm -rf bdrv/{dev,run,home,root,tmp,boot,proc,sys} bdrv/var/{cache,log} \
    bdrv/etc/{init.d,rc*.d,systemd,network,resolv.conf,ld.so.cache,apt/sources.list*} \
    bdrv/usr/{lib/systemd,share/{man,info,help,locale,doc,lintian}}
find bdrv/usr/share/applications -name '*.desktop' ! -exec grep -qE '^Categories=.*Game;' {} \; -delete
# dpkg metadata and commands must come from the same installation.
mkdir -p "$root/var/lib" "$root/etc/default"
rm -rf "$root/var/lib/dpkg"
mv bdrv/var/lib/dpkg "$root/var/lib/"
cp -a bdrv/usr/bin/{dpkg,dpkg-query,dpkg-deb,apt-get,apt-cache} "$root/usr/bin/"
cp -a bdrv/etc/locale.gen "$root/etc/"
echo 'LANG=en_US.UTF-8' > "$root/etc/default/locale"
cp -a bdrv/usr/lib/locale "$root/usr/lib/"
# Woof links these paths to its shared data directories. GNU cp refuses
# to overlay a directory onto a symlink, even with no-clobber enabled.
for path in etc/X11/xkb usr/lib/terminfo; do
    if [ -L "$root/$path" ] && [ -d "bdrv/$path" ]; then
        target=$(realpath -m "$root/$path")
        [[ "$target" = "$PWD/$root/"* ]] || { echo "Bad target for $path: $target" >&2; exit 1; }
        mkdir -p "$target"
        cp -an "bdrv/$path/." "$target/"
        rm -rf "bdrv/$path"
    fi
done
cp -an bdrv/. "$root/"
chroot "$root" ldconfig
# Debian ships the executable in the multiarch runtime directory.
schema_compiler=("$root"/usr/lib/*-linux-gnu/glib-2.0/glib-compile-schemas)
test -x "${schema_compiler[0]}"
chroot "$root" "${schema_compiler[0]#"$root"}" /usr/share/glib-2.0/schemas
chroot "$root" locale -a | grep -ix 'en_US.utf8'
chroot "$root" apt-get check
chroot "$root" /usr/bin/velqi-pkg list-json | jq -e '[.[] | select(.category=="Games" and .installed_version!="")] | length >= 4'
rm -rf bdrv
