/*
    This file is part of GTgram.

    GTgram is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    GTgram is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with GTgram. If not, see <http://www.gnu.org/licenses/>.
*/
#include "ringbacktone.h"

#define DEBUG_MODULE RingbackTone
#include "debuglog.h"

#include <algorithm>
#include <cmath>

namespace {
const uint32_t RATE = 48000;
const uint32_t TONE_SAMPLES = RATE;         // 1 s of tone...
const uint32_t PERIOD_SAMPLES = 5 * RATE;   // ...every 5 s
const uint32_t FADE_SAMPLES = RATE / 100;   // 10 ms, against clicks
const double FREQUENCY = 425.0;
const double AMPLITUDE = 0.15 * 32767;

int16_t sampleAt(uint32_t position)
{
    if (position >= TONE_SAMPLES) {
        return 0;
    }
    const uint32_t edge = std::min(position, TONE_SAMPLES - position);
    const double gain = std::min(1.0, double(edge) / FADE_SAMPLES);
    return static_cast<int16_t>(gain * AMPLITUDE * std::sin(2 * M_PI * FREQUENCY * position / RATE));
}
}

RingbackTone::~RingbackTone()
{
    stop();
}

bool RingbackTone::start(pa_threaded_mainloop *ml, pa_context *context, const QString &sink)
{
    if (stream) {
        return true;
    }
    pa_sample_spec spec;
    spec.format = PA_SAMPLE_S16NE;
    spec.rate = RATE;
    spec.channels = 1;
    pa_buffer_attr buffer;
    buffer.maxlength = static_cast<uint32_t>(-1);
    buffer.tlength = static_cast<uint32_t>(pa_usec_to_bytes(100000, &spec));
    buffer.prebuf = static_cast<uint32_t>(-1);
    buffer.minreq = static_cast<uint32_t>(-1);
    buffer.fragsize = static_cast<uint32_t>(-1);

    pa_threaded_mainloop_lock(ml);
    position = 0;
    pa_stream *newStream = pa_stream_new(context, "ringback", &spec, nullptr);
    if (newStream) {
        pa_stream_set_write_callback(newStream, &RingbackTone::writeCallback, this);
        const QByteArray sinkName = sink.toUtf8();
        const pa_stream_flags_t flags = static_cast<pa_stream_flags_t>(
                    PA_STREAM_ADJUST_LATENCY | PA_STREAM_START_UNMUTED);
        if (pa_stream_connect_playback(newStream, sinkName.isEmpty() ? nullptr : sinkName.constData(),
                                       &buffer, flags, nullptr, nullptr) < 0) {
            pa_stream_unref(newStream);
            newStream = nullptr;
        }
    }
    pa_threaded_mainloop_unlock(ml);

    if (!newStream) {
        WARN("Ringing tone: cannot open a PulseAudio stream");
        return false;
    }
    mainloop = ml;
    stream = newStream;
    return true;
}

void RingbackTone::stop()
{
    if (!stream) {
        return;
    }
    pa_threaded_mainloop_lock(mainloop);
    pa_stream_set_write_callback(stream, nullptr, nullptr);
    pa_stream_disconnect(stream);
    pa_stream_unref(stream);
    pa_threaded_mainloop_unlock(mainloop);
    stream = nullptr;
    mainloop = nullptr;
}

uint32_t RingbackTone::streamIndex() const
{
    if (!stream) {
        return PA_INVALID_INDEX;
    }
    pa_threaded_mainloop_lock(mainloop);
    const uint32_t index = pa_stream_get_state(stream) == PA_STREAM_READY
            ? pa_stream_get_index(stream) : PA_INVALID_INDEX;
    pa_threaded_mainloop_unlock(mainloop);
    return index;
}

void RingbackTone::writeCallback(pa_stream *stream, size_t bytes, void *userdata)
{
    RingbackTone *self = static_cast<RingbackTone *>(userdata);
    while (bytes >= sizeof(int16_t)) {
        void *data = nullptr;
        size_t chunk = bytes;
        if (pa_stream_begin_write(stream, &data, &chunk) < 0 || !data) {
            return;
        }
        chunk = std::min(chunk, bytes) & ~(sizeof(int16_t) - 1);
        int16_t *samples = static_cast<int16_t *>(data);
        for (size_t i = 0; i < chunk / sizeof(int16_t); ++i) {
            samples[i] = sampleAt(self->position);
            self->position = (self->position + 1) % PERIOD_SAMPLES;
        }
        if (chunk == 0 || pa_stream_write(stream, data, chunk, nullptr, 0, PA_SEEK_RELATIVE) < 0) {
            return;
        }
        bytes -= chunk;
    }
}
