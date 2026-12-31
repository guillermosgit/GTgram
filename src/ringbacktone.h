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
#ifndef RINGBACKTONE_H
#define RINGBACKTONE_H

#include <pulse/pulseaudio.h>
#include <QString>

// The "tuut ... tuut" a caller hears while the other side's phone rings
// (425 Hz, 1 s on, 4 s off, as on European phone networks). Generated on the
// fly and played on CallManager's own PulseAudio connection, because it has to
// come out of the earpiece like the call itself.
class RingbackTone
{
public:
    RingbackTone() = default;
    ~RingbackTone();
    RingbackTone(const RingbackTone &) = delete;
    RingbackTone &operator=(const RingbackTone &) = delete;

    // Does nothing if it's already playing. mainloop and context must outlive
    // the playback, i.e. stay valid until stop().
    bool start(pa_threaded_mainloop *mainloop, pa_context *context, const QString &sink);
    void stop();
    bool isPlaying() const { return stream != nullptr; }
    // The stream's index in PulseAudio, PA_INVALID_INDEX until it's connected.
    uint32_t streamIndex() const;

private:
    static void writeCallback(pa_stream *stream, size_t bytes, void *userdata);

    pa_threaded_mainloop *mainloop = nullptr;
    pa_stream *stream = nullptr;
    // Position within one on/off period. Only touched on PulseAudio's thread.
    uint32_t position = 0;
};

#endif // RINGBACKTONE_H
