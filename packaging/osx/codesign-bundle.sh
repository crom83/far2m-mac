#!/bin/bash
# Sign far2mac.app with a stable identity, so macOS privacy permissions
# (Downloads, Desktop, Automation of Finder...) survive rebuilds: an ad-hoc
# (linker) signature changes with every build and macOS forgets them.
#
# far2m keeps all its files, scripts and .lng/.hlf included, inside
# Contents/MacOS, where codesign treats every file as nested code: sign each
# of them first, then the bundle.
#
# Usage: codesign-bundle.sh <far2mac.app> <identity: name or SHA-1 from `security find-identity -v -p codesigning`>
set -e
app="$1"
identity="$2"
if [ -z "$app" ] || [ -z "$identity" ]; then
	echo "Usage: $0 <far2mac.app> <codesign identity>" >&2
	exit 2
fi
main="$app/Contents/MacOS/$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$app/Contents/Info.plist")"

find "$app/Contents/MacOS" -type f ! -path "$main" -print0 \
	| xargs -0 -P 8 -n 16 codesign --force --sign "$identity" --timestamp=none 2>&1 \
	| grep -v ': replacing existing signature$' || true
codesign --force --sign "$identity" --timestamp=none "$app" 2>&1 | grep -v ': replacing existing signature$' || true
codesign --verify --strict "$app"
echo "Signed $app"
