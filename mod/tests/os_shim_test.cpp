// Checks the JUCE-free oversampler (mod/shim) against a render made with real JUCE 8
// (mod/tests/os_ref.bin: input, then factor 2/4/8 outputs of up -> tanh(3x) -> down, 256-sample blocks).
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <cstdio>
#include <vector>
int main(int argc, char** argv)
{
    FILE* f = fopen(argc > 1 ? argv[1] : "os_ref.bin", "rb");
    if (!f) { puts("no reference file"); return 1; }
    const int len = 4096, blk = 256;
    std::vector<double> x(len), ref(len);
    if (fread(x.data(), 8, len, f) != (size_t) len) return 1;
    int fails = 0;
    for (int st = 1; st <= 3; ++st)
    {
        if (fread(ref.data(), 8, len, f) != (size_t) len) return 1;
        juce::dsp::Oversampling<double> os(1, (size_t) st, juce::dsp::Oversampling<double>::filterHalfBandFIREquiripple, true, true);
        os.initProcessing(blk);
        std::vector<double> y = x;
        for (int i = 0; i < len; i += blk)
        {
            double* ch[1] = {y.data() + i};
            juce::dsp::AudioBlock<double> b(ch, 1, (size_t) blk);
            auto up = os.processSamplesUp(b);
            for (size_t k = 0; k < up.getNumSamples(); ++k) up.getChannelPointer(0)[k] = std::tanh(3 * up.getChannelPointer(0)[k]);
            os.processSamplesDown(b);
        }
        double maxErr = 0;
        for (int i = 0; i < len; ++i) maxErr = std::fmax(maxErr, std::fabs(y[i] - ref[i]));
        printf("factor %d: latency %g, max |shim - JUCE| = %.3g\n", 1 << st, os.getLatencyInSamples(), maxErr);
        if (maxErr > 1e-9) ++fails;
    }
    puts(fails ? "FAIL" : "PASS");
    return fails;
}
