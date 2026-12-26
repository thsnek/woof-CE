#!/usr/bin/env bash
# Exercise the session and X launcher with isolated files and inert power commands.
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export HOME=$tmp PATH="$tmp:$PATH"
mkdir -p "$tmp/.config/velqi"
printf 'output=DP-1\nmode=1920x1080\nrate=59.94\nrotation=normal\n' > "$tmp/.config/velqi/display.conf"
cat >"$tmp/xrandr" <<'SH'
#!/bin/sh
echo "$*" > "$HOME/randr"
SH
cat >"$tmp/velqi-shell" <<'SH'
#!/bin/sh
echo "${VELQI_LIVE:-disk}" > "$HOME/mode"
SH
chmod +x "$tmp/xrandr" "$tmp/velqi-shell"
sed -e "s@/proc/cmdline@$tmp/cmdline@g;s@/usr/bin/velqi-shell@$tmp/velqi-shell@g" \
    -e "s@/etc/@$tmp/etc/@g;s@/var/lib/@$tmp/var/lib/@g" velqi/desktop/session/velqi-session > "$tmp/session"
for args in 'pmedia=cd pfix=ram' 'pmedia=cd pfix=ram,copy' 'pmedia=atahd psubdir=/slot_a' 'psubdir=/slot_b pfix=ram'; do
    echo "$args" > "$tmp/cmdline"
    sh "$tmp/session"
    case "$args" in
        pmedia=cd*) grep -qx 1 "$tmp/mode" ;;
        *) grep -qx disk "$tmp/mode" ;;
    esac
    grep -qx -- '--output DP-1 --mode 1920x1080 --rate 59.94 --rotate normal' "$tmp/randr"
done
for arch in x86 x86_64; do
    distro="woof-distro/$arch/debian/velqi"
    (source "$distro/_00build.conf"; bash -n <<< "$EXTRA_COMMANDS")
    sed -n '/^while true/,$p' "$distro/rootfs-skeleton/usr/bin/xwin" |
        sed -e 's@^  /usr/bin/xinit .*@  echo "$action" > "$HOME/action"@' \
            -e 's@/run/velqi-power-action@$HOME/action@g;s@exec /sbin/@exec echo @g' > "$tmp/dispatch"
    for action in reboot poweroff exit; do
        result=$(action=$action sh "$tmp/dispatch")
        if [ "$action" = exit ]; then test -z "$result"; else test "$result" = "$action"; fi
        test ! -e "$tmp/action"
    done
done
echo "Session mode, saved refresh rate and power dispatch checks passed"
