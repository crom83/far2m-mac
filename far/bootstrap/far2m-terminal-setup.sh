#!/bin/bash
# Creates and imports a macOS Terminal.app profile named "far2m".
#
# Terminal.app out of the box sends nothing for Shift+F1..F4 and Ctrl+Fn,
# sends VT220 codes for Shift+F5..F12 and maps Option+Fn to plain F(n+5).
# The profile keeps Terminal's own key map and adds xterm-style codes
# (ESC [ 1 ; m P, ESC [ 15 ; m ~ ...) for every Shift/Option/Ctrl
# combination of F1..F12, arrows, Home, End, PgUp, PgDn and Delete.
# It also makes Option act as Meta, so far2m gets Alt+letter combos.
#
# Usage: far2m-terminal-setup.sh [--default]
#   --default  also make "far2m" the default and startup Terminal profile

set -e

if [ "$(uname)" != "Darwin" ]; then
	echo "This script is for macOS Terminal.app only" >&2
	exit 1
fi

PROFILE=far2m
SYS_KEYS=/System/Applications/Utilities/Terminal.app/Contents/Resources/keyMappings.plist
PB=/usr/libexec/PlistBuddy
ESC=$'\033'

WORK=$(mktemp -d "${TMPDIR:-/tmp}/far2m-terminal.XXXXXX")
OUT="$WORK/$PROFILE.terminal"

cat > "$OUT" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>name</key><string>$PROFILE</string>
	<key>type</key><string>Window Settings</string>
	<key>ProfileCurrentVersion</key><real>2.07</real>
	<key>useOptionAsMetaKey</key><true/>
	<key>keyMapBoundKeys</key><dict/>
</dict>
</plist>
EOF

if [ -f "$SYS_KEYS" ]; then
	"$PB" -c "Merge $SYS_KEYS :keyMapBoundKeys" "$OUT" >/dev/null
fi

# set_key <key> <text without leading ESC>
set_key() {
	"$PB" -c "Delete :keyMapBoundKeys:$1" "$OUT" >/dev/null 2>&1 || true
	"$PB" -c "Add :keyMapBoundKeys:$1 string $ESC$2" "$OUT"
}

# Terminal stores a modifier combination as a prefix ($ Shift, ~ Option,
# ^ Control) before the key's hex code; the order of several prefix
# characters is not documented, so every order is bound.
# xterm modifier parameter: 1 + Shift(1) + Alt(2) + Ctrl(4).
PREFIXES_2='$' PREFIXES_3='~' PREFIXES_5='^'
PREFIXES_4='$~ ~$' PREFIXES_6='$^ ^$' PREFIXES_7='~^ ^~'
PREFIXES_8='$~^ $^~ ~$^ ~^$ ^$~ ^~$'

# bind_mods <hex> <printf format of text, %d = modifier parameter>
bind_mods() {
	local m p
	for m in 2 3 4 5 6 7 8; do
		eval "local prefixes=\$PREFIXES_$m"
		for p in $prefixes; do
			set_key "$p$1" "$(printf "$2" $m)"
		done
	done
}

# F1..F4
bind_mods F704 '[1;%dP'
bind_mods F705 '[1;%dQ'
bind_mods F706 '[1;%dR'
bind_mods F707 '[1;%dS'
# F5..F12
bind_mods F708 '[15;%d~'
bind_mods F709 '[17;%d~'
bind_mods F70A '[18;%d~'
bind_mods F70B '[19;%d~'
bind_mods F70C '[20;%d~'
bind_mods F70D '[21;%d~'
bind_mods F70E '[23;%d~'
bind_mods F70F '[24;%d~'
# Up, Down, Left, Right
bind_mods F700 '[1;%dA'
bind_mods F701 '[1;%dB'
bind_mods F702 '[1;%dD'
bind_mods F703 '[1;%dC'
# Home, End, PgUp, PgDn, Delete
bind_mods F729 '[1;%dH'
bind_mods F72B '[1;%dF'
bind_mods F72C '[5;%d~'
bind_mods F72D '[6;%d~'
bind_mods F728 '[3;%d~'

# Plain Home/End/PgUp/PgDn scroll Terminal's buffer by default:
# send them to the application instead.
set_key F729 '[H'
set_key F72B '[F'
set_key F72C '[5~'
set_key F72D '[6~'

# Option+Left/Right keep Terminal's word-jump codes (ESC b / ESC f),
# which shells understand.
set_key '~F702' 'b'
set_key '~F703' 'f'

plutil -lint "$OUT" >/dev/null

# Opening a .terminal file imports the profile and opens a window with it.
open "$OUT"

if [ "$1" = "--default" ]; then
	sleep 1
	osascript -e "tell application \"Terminal\"
		set default settings to settings set \"$PROFILE\"
		set startup settings to settings set \"$PROFILE\"
	end tell"
	echo "Terminal profile '$PROFILE' imported and set as default"
else
	echo "Terminal profile '$PROFILE' imported (use --default to make it the default)"
fi
