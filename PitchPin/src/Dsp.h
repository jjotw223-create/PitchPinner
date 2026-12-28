#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace pp {

// Monophonic pitch tracker (YIN). Analyses at roughly 48 kHz to keep CPU flat.
class Detector {
public:
    void prepare(double sampleRate) {
        stride = std::max(1, (int) std::lround(sampleRate / 48000.0));
        sr = sampleRate / stride;
        maxLag = (int) (sr / 60.0) + 2;
        window = 1024;
        buf.assign((size_t) (window + maxLag), 0.f);
        lin = buf; d.assign((size_t) maxLag, 0.f);
        pos = phase = hop = 0; hz = 0;
    }
    void setRange(float lo, float hi) { minHz = lo; maxHz = hi; }
    // Returns true when a new estimate is available.
    bool push(float x) {
        if (++phase < stride) return false;
        phase = 0;
        buf[(size_t) pos] = x;
        pos = (pos + 1) % (int) buf.size();
        if (++hop < 256) return false;
        hop = 0; analyse(); return true;
    }
    float frequency() const { return hz; }   // 0 = unvoiced
private:
    void analyse() {
        std::rotate_copy(buf.begin(), buf.begin() + pos, buf.end(), lin.begin());
        float energy = 0;
        for (float v : lin) energy += v * v;
        hz = 0;
        if (energy / (float) lin.size() < 1.0e-6f) return;
        const int lo = std::max(2, (int) (sr / maxHz));
        const int hi = std::min(maxLag - 1, (int) (sr / minHz) + 1);
        float sum = 0; d[0] = 1;
        for (int tau = 1; tau <= hi; ++tau) {
            float s = 0;
            for (int i = 0; i < window; ++i) {
                const float e = lin[(size_t) i] - lin[(size_t) (i + tau)];
                s += e * e;
            }
            sum += s;
            d[(size_t) tau] = sum > 0 ? s * (float) tau / sum : 1.f;
        }
        for (int t = lo; t < hi; ++t) {
            if (d[(size_t) t] >= 0.15f) continue;
            while (t + 1 < hi && d[(size_t) t + 1] < d[(size_t) t]) ++t;
            const float a = d[(size_t) t - 1], b = d[(size_t) t], c = d[(size_t) t + 1];
            const float den = a - 2 * b + c;
            const float off = den != 0 ? 0.5f * (a - c) / den : 0.f;
            hz = (float) (sr / ((float) t + off));
            return;
        }
    }
    std::vector<float> buf, lin, d;
    double sr = 48000;
    float minHz = 80, maxHz = 1000, hz = 0;
    int stride = 1, maxLag = 0, window = 0, pos = 0, phase = 0, hop = 0;
};

// Low-latency pitch shifter: variable-rate read, splicing by whole periods.
class Shifter {
public:
    static constexpr int size = 1 << 15, mask = size - 1;
    void prepare(double sampleRate, int channels) {
        maxPeriod = (float) (sampleRate / 60.0);
        latency = (int) (maxPeriod * 0.75f);
        ring.assign((size_t) channels, std::vector<float>(size, 0.f));
        write = 0; delay = old = (float) latency; fade = 0; fadeLen = 1;
    }
    int getLatency() const { return latency; }
    void process(float* const* io, int channels, int n, float ratio, float period) {
        period = std::clamp(period, 16.f, maxPeriod);
        for (int ch = 0; ch < channels; ++ch) ring[(size_t) ch][(size_t) write] = io[ch][n];
        delay += 1.f - ratio;
        old += 1.f - ratio;
        if (fade == 0) {
            float jump = 0;
            if (delay < (float) latency - 0.6f * period) jump = period;
            else if (delay > (float) latency + 0.6f * period) jump = -period;
            if (jump != 0) {
                old = delay; delay += jump;
                fade = fadeLen = std::max(8, (int) (period * 0.25f));
            }
        }
        const float g = fade > 0 ? (float) fade / (float) fadeLen : 0.f;
        for (int ch = 0; ch < channels; ++ch)
            io[ch][n] = read(ch, delay) * (1 - g) + (g > 0 ? read(ch, old) * g : 0.f);
        if (fade > 0) --fade;
        write = (write + 1) & mask;
    }
private:
    float read(int ch, float del) const {
        const float p = (float) write - std::max(1.f, del) + (float) size;
        const int i = (int) p;
        const float f = p - (float) i;
        const auto& r = ring[(size_t) ch];
        const float y0 = r[(size_t) ((i - 1) & mask)], y1 = r[(size_t) (i & mask)],
                    y2 = r[(size_t) ((i + 1) & mask)], y3 = r[(size_t) ((i + 2) & mask)];
        return y1 + 0.5f * f * (y2 - y0 + f * (2 * y0 - 5 * y1 + 4 * y2 - y3
                   + f * (3 * (y1 - y2) + y3 - y0)));
    }
    std::vector<std::vector<float>> ring;
    float maxPeriod = 800, delay = 0, old = 0;
    int latency = 0, write = 0, fade = 0, fadeLen = 1;
};

struct Settings {
    int key = 0, scale = 0, range = 1;
    float speedMs = 20, amount = 1, a4 = 440;
    int midiNote = -1;   // >= 0 overrides the scale
};

class Corrector {
public:
    void prepare(double sampleRate, int channels) {
        sr = sampleRate;
        det.prepare(sr); shift.prepare(sr, channels);
        corr = goal = 0; period = (float) (sr / 200); target = -1;
        detected = 0;
    }
    int getLatency() const { return shift.getLatency(); }
    void process(float* const* io, int channels, int start, int end, const Settings& s) {
        static const float lows[] = { 130, 80, 60 }, highs[] = { 1200, 700, 350 };
        det.setRange(lows[s.range], highs[s.range]);
        const float k = s.speedMs <= 0 ? 1.f
                      : 1.f - std::exp(-1.f / (float) (s.speedMs * 0.001 * sr));
        for (int n = start; n < end; ++n) {
            float mono = 0;
            for (int ch = 0; ch < channels; ++ch) mono += io[ch][n];
            if (det.push(mono / (float) channels)) update(s);
            corr += k * (goal - corr);
            shift.process(io, channels, n, std::exp2(corr * s.amount / 12.f), period);
        }
    }
    float detected = 0;   // MIDI note number, 0 = unvoiced
    int target = -1;
private:
    static bool inScale(int note, int key, int scale) {
        static const int masks[] = { 0xFFF, 0xAB5, 0x5AD, 0x9AD, 0x295, 0x4A9 };
        return (masks[scale] >> (((note - key) % 12 + 12) % 12)) & 1;
    }
    void update(const Settings& s) {
        const float f = det.frequency();
        if (f <= 0) { goal = 0; detected = 0; target = -1; return; }
        period = (float) sr / f;
        detected = 69.f + 12.f * std::log2(f / s.a4);
        int best = s.midiNote;
        if (best < 0) {
            const int c = (int) std::lround(detected);
            float dist = 100;
            for (int m = c - 6; m <= c + 6; ++m)
                if (inScale(m, s.key, s.scale) && std::abs((float) m - detected) < dist) {
                    dist = std::abs((float) m - detected); best = m;
                }
            // hysteresis: stops flicker between two neighbouring notes
            if (target >= 0 && inScale(target, s.key, s.scale)
                && std::abs((float) target - detected) < dist + 0.2f) best = target;
        }
        target = best;
        goal = std::clamp((float) best - detected, -12.f, 12.f);
    }
    Detector det; Shifter shift;
    double sr = 48000;
    float corr = 0, goal = 0, period = 240;
};
}
