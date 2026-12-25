#!/bin/sh
# Velqi OS fast login profile — launches X11 desktop immediately on tty1

if [ ! -f /tmp/bootcnt.txt ] && [ "$(tty 2>/dev/null)" = "/dev/tty1" ]; then
  touch /tmp/bootcnt.txt
  if command -v Xorg >/dev/null 2>&1; then
    xwin
  fi
fi
