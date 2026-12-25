#!/bin/sh
# Velqi OS X11 Session Entrypoint (optimized for pure 2D XCB software raster & low RAM)

export XDG_SESSION_TYPE=x11
export XDG_CURRENT_DESKTOP="Velqi"
export XDG_DATA_DIRS="/usr/local/share:/usr/share"
export QT_QPA_PLATFORM=xcb
export QT_XCB_GL_INTEGRATION=none
export QT_AUTO_SCREEN_SCALE_FACTOR=0
export QT_ENABLE_HIGHDPI_SCALING=0
export QT_NO_GLIB=0
export LC_ALL=en_US.UTF-8
export LANG=en_US.UTF-8

# Set clean cursor, dark base background, and disable VM screen blanking in background
(
  command -v xsetroot >/dev/null 2>&1 && xsetroot -cursor_name left_ptr -solid "#141518" 2>/dev/null || true
  command -v xset >/dev/null 2>&1 && xset s off -dpms 2>/dev/null || true
) &

# Execute Velqi OS desktop session directly (no unused D-Bus session daemon overhead)
exec /usr/bin/velqi-session
