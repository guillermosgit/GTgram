#!/bin/sh
# Refuses to build voice/video calls against a vendored tgcalls that still has
# the MediaState out-of-bounds read fixed upstream in tgcalls a6ea40e ("Fix
# camera rotation", April 2026). The old parser reads the video rotation through
# the "videoState" iterator, which points past the end of the JSON map when a
# peer leaves that field out; a crafted call can use that to read memory it
# shouldn't (the Telegram for Android call RCE disclosed by NebuSec, fixed there
# in 12.10.4). GTgram registers the v2 instances that use this parser.
#
# Fix: patch -d vendor/tgcalls -p1 < patches/tgcalls/0001-Fix-camera-rotation.patch
#
# Usage: check-tgcalls.sh <path to vendor/tgcalls>
dir="$1"
# Look the parsers up wherever they sit in the vendored tree, since its layout
# depends on where it was copied from, and fail if there is nothing to check.
files=$(find "$dir" -name Signaling.cpp -path '*v2*' -o -name Signaling_4_0_0.cpp 2>/dev/null)
if [ -z "$files" ]; then
    echo "check-tgcalls: no v2 Signaling sources found under $dir" >&2
    exit 1
fi
status=0
for f in $files; do
    if grep -q -F 'videoState->second.int_value() ==' "$f"; then
        echo "UNPATCHED: $f still has the MediaState videoRotation bug" >&2
        status=1
    fi
done
exit $status
