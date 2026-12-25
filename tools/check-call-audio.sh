#!/bin/sh
# Fails the build if calls would be silent. tg_owt leaves its audio backends
# out unless it is configured with -DTG_OWT_BUILD_AUDIO_BACKENDS=ON; calls then
# use WebRTC's dummy audio device: they connect, but nothing is played or
# recorded. "WEBRTC VoiceEngine" is the PulseAudio client name of the real
# backend, and also what CallManager::routeWebrtcToCallSink() looks for.
#
# Usage: check-call-audio.sh <path to the linked harbour-gtgram binary>
if ! grep -q -a -F 'WEBRTC VoiceEngine' "$1"; then
    echo "check-call-audio: $1 has no PulseAudio call audio, calls would be silent." >&2
    echo "Rebuild libtg_owt.a with -DTG_OWT_BUILD_AUDIO_BACKENDS=ON." >&2
    exit 1
fi
