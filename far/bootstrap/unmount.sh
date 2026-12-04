#!/bin/sh
if [ "$(uname)" = "Darwin" ]; then
	# As Finder's Eject: the whole disk (all its volumes), disk images too;
	# volumes that are not disks (network shares) are unmounted
	if [ "$2" = 'force' ]; then
		diskutil unmount force "$1"
	else
		diskutil eject "$1" 2>/dev/null || diskutil unmount "$1"
	fi
elif [ "$2" = 'force' ]; then
	sudo umount -f "$1"
else
	umount "$1"
fi
