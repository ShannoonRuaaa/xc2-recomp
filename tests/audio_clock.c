// Deterministic producer and sink clocks. No device, sleeps or game files.
#include "../runtime/audio_mixer.c"
#include <assert.h>

unsigned cfg_version(void) { return 0; }
const char *cfg_value(const char *name) { return "default"; }
void rt_log(const char *fmt, ...) {}

static void simulate(int hz, int period, int ppm, int adjust) {
    static float samples[2048];
    Mixer m = {.rate = hz, .frame = hz / 200, .prefill = 4, .audio_initialized = 1};
    AudioRenderer r = {.mixer = &m};
    const uint64_t tick = 5000000;
    const uint64_t pull_ns = (uint64_t)period * 1000000000000000ull / ((uint64_t)hz * (1000000 + ppm));
    uint64_t producer = 0, sink = pull_ns;
    assert(audio_mixer_interval_ns(&r, 0, tick) == tick);
    m.stream = (SDL_AudioStream *)&m; // Identity only, no SDL calls use this stream.
    m.playing = 1;
    m.request_frames = period;
    assert(audio_mixer_interval_ns(&r, 0, tick) == tick);
    while (producer < 60000000000ull) {
        if (sink <= producer) {
            ring_pull(&m, samples, period);
            sink += pull_ns;
        } else {
            output_push(&m, samples, m.frame);
            uint64_t interval = adjust ? audio_mixer_interval_ns(&r, producer, tick) : tick;
            assert(interval >= 4900000 && interval <= 5100000);
            producer += interval;
        }
    }
    uint64_t queue = m.wr - m.rd;
    printf("%d Hz %d frames %+d ppm %s: %llu underruns, %llu overruns, %llu queued\n",
           hz, period, ppm, adjust ? "paced" : "fixed", (unsigned long long)m.underruns,
           (unsigned long long)m.overruns, (unsigned long long)queue);
    if (adjust) {
        assert(!m.underruns && !m.overruns && queue <= queue_target(&m) + period + m.frame);
        assert(audio_mixer_interval_ns(&r, producer + 200000000, tick) == tick);
        m.playing = 0;
        assert(audio_mixer_interval_ns(&r, producer, tick) == tick);
    } else if (ppm > 0) assert(m.underruns);
    else if (ppm < 0) assert(m.overruns);
}

int main(void) {
    for (int i = 0; i < 2; ++i) {
        simulate(48000, 1024, 5000, i);
        simulate(48000, 512, -10000, i);
        simulate(32000, 512, 10000, i);
        simulate(48000, 256, 0, i);
    }
}
