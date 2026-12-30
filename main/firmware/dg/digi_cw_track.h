static unsigned peak_pitch(const uint8_t *levels, unsigned bin) {
    unsigned center = 300 + 50*bin;
    if (!bin || bin+1 == CW_SPECTRUM_BINS)
        return center;
    int left = levels[bin-1], right = levels[bin+1];
    int slope = right-left, curve = 2*levels[bin]-left-right;
    // Round the three-bin parabolic estimate to 10 Hz without a division helper.
    int magnitude = slope < 0 ? -slope : slope;
    unsigned step = 5*magnitude > 3*curve ? 20 : 5*magnitude > curve ? 10 : 0;
    return slope < 0 ? center-step : center+step;
}

static unsigned pitch_bin(unsigned pitch) {
    return (pitch-300+25)/50;
}

static void track_pitch(Spectrum *s, const uint8_t *levels) {
    unsigned best = 0, sum = 0;
    for (unsigned i = 0; i < CW_SPECTRUM_BINS; ++i) {
        if (levels[i] > levels[best])
            best = i;
        sum += levels[i];
    }
    unsigned peak = levels[best];
    if (s->strength > 2)
        s->strength -= 2;
    if (peak < 78 || peak < sum/CW_SPECTRUM_BINS + 42) {
        if (s->quiet < 10)
            ++s->quiet;
        s->candidate = 0;
        return;
    }
    unsigned previous = s->pitch ? pitch_bin(s->pitch) : 0;
    // Hold the incumbent through Morse gaps; do not chase weaker marks between its elements.
    if (!s->pitch || s->quiet == 10 ||
        (peak >= s->strength + 24 && s->candidate == best+1)) {
        s->pitch = peak_pitch(levels, best);
        s->strength = peak;
        s->candidate = 0;
    } else {
        if (levels[previous] > s->strength)
            s->strength = levels[previous];
        s->candidate = peak >= s->strength + 24 ? best+1 : 0;
    }
    s->quiet = 0;
}
