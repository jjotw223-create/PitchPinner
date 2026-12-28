#include "../src/Dsp.h"
#include <cstdio>
int main() {
    int fails = 0;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
      for (float in : { 113.f, 227.f, 450.f }) {
        pp::Corrector c; c.prepare(sr, 1);
        pp::Detector d; d.prepare(sr); d.setRange(60, 1200);
        pp::Settings s; s.speedMs = 0; s.range = 1;
        double phase = 0, sum = 0; int count = 0;
        for (int i = 0; i < (int) sr * 2; ++i) {
            phase += 2 * 3.14159265358979 * in / sr;
            float x = (float) (0.4 * std::sin(phase) + 0.2 * std::sin(2 * phase) + 0.1 * std::sin(3 * phase));
            float* p = &x;
            c.process(&p, 1, 0, 1, s);
            if (d.push(x) && i > sr / 2 && d.frequency() > 0) { sum += d.frequency(); ++count; }
        }
        const double out = count ? sum / count : 0;
        const double want = 440 * std::exp2(std::round(12 * std::log2(in / 440.0)) / 12);
        const double cents = 1200 * std::log2(out / want);
        std::printf("sr %.0f in %.0f want %.2f got %.2f (%.1f cents)\n", sr, in, want, out, cents);
        if (!(std::abs(cents) < 8)) ++fails;
      }
    return fails;
}
