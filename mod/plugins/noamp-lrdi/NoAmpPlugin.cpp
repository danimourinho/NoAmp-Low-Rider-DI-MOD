// NoAmp Low Rider DI for MOD devices: a DPF (LV2) wrapper around the desktop plugin's circuit model.
//
// The sound is the desktop plugin's: src/dsp (V1EarlyDSP / V1LateDSP / V2DSP) is compiled as-is, and
// run() mirrors NoAmpLowRiderDIAudioProcessor::processBlock (src/PluginProcessor.cpp): input trim ->
// volts (kInputRef) -> the selected revision's circuit -> makeup / kInputRef -> output trim, with the
// 30 ms revision crossfade and a 5 ms bypass crossfade back to the untouched input.
//
// MOD-specific differences, all deliberate:
//   - mono in/out (one circuit instance per revision), as MOD pedalboards are mono by default;
//   - knobs read 0..10 like the pedal's skirt (the model takes 0..1);
//   - oversampling offers 1x/2x/4x (8x is too heavy for the units), no separate render factor;
//   - no trim lock (a desktop UI feature) and no meters;
//   - everything that allocates happens in activate(), never in run().
#include "DistrhoPlugin.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "dsp/Calibration.h"
#include "dsp/V1EarlyDSP.h"
#include "dsp/V1LateDSP.h"
#include "dsp/V2DSP.h"

START_NAMESPACE_DISTRHO

namespace
{
constexpr int kMaxBlock = 256;                     // internal chunk; run() splits longer host blocks
constexpr double kTrimRampSeconds = 0.02;          // same as the desktop plugin's trim smoothing
constexpr double kBypassRampSeconds = 0.005;       // desktop plugin: ~5 ms bypass crossfade
constexpr double kRevisionCrossfadeSeconds = 0.030;

inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }

// juce::SmoothedValue<float> (linear) equivalent: ramps to a new target over a fixed time.
struct LinearRamp
{
    double current = 0, target = 0, step = 0;
    int stepsLeft = 0, rampSteps = 1;
    void reset(double sampleRate, double seconds) { rampSteps = std::max(1, (int) std::floor(seconds * sampleRate)); }
    void snap(double v) { current = target = v; stepsLeft = 0; }
    void setTarget(double v)
    {
        if (v == target) return;
        target = v;
        stepsLeft = rampSteps;
        step = (target - current) / rampSteps;
    }
    double next()
    {
        if (stepsLeft <= 0) return target;
        if (--stepsLeft == 0) current = target;
        else current += step;
        return current;
    }
    bool isSmoothing() const { return stepsLeft > 0; }
};
} // namespace

class NoAmpPlugin : public Plugin
{
public:
    NoAmpPlugin()
        : Plugin(kParameterCount, 0, 0)
    {
        for (uint32_t i = 0; i < kParameterCount; ++i)
        {
            Parameter p;
            initParameter(i, p);
            fParams[i] = p.ranges.def;
        }
    }

protected:
    const char* getLabel() const override { return "NoAmpLowRiderDI"; }
    const char* getDescription() const override
    {
        return "Circuit model of the three SansAmp Bass Driver DI revisions (V1 Early, V1 Late, V2). "
               "Original plugin: NoAmp Low Rider DI by Leigh Pierce (tehguitarist), "
               "https://github.com/tehguitarist/NoAmp-Low-Rider-DI, AGPL-3.0. "
               "Ported to MOD Devices By HLG Audio Labs.";
    }
    const char* getMaker() const override { return DISTRHO_PLUGIN_BRAND; }
    const char* getHomePage() const override { return DISTRHO_PLUGIN_URI; }
    const char* getLicense() const override { return "AGPL-3.0-or-later"; }
    uint32_t getVersion() const override { return d_version(1, 0, 2); } // = lv2:minorVersion 2, lv2:microVersion 2
    int64_t getUniqueId() const override { return d_cconst('N', 'L', 'R', 'm'); }

    void initParameter(uint32_t index, Parameter& p) override
    {
        p.hints = kParameterIsAutomatable;
        auto knob = [&p](const char* name, const char* symbol) {
            p.name = name;
            p.symbol = symbol;
            p.ranges.min = 0.0f;
            p.ranges.max = 10.0f;
            p.ranges.def = 5.0f;
        };
        auto choice = [&p](const char* name, const char* symbol, uint32_t count, int def,
                           const char* const* labels) {
            p.hints |= kParameterIsInteger;
            p.name = name;
            p.symbol = symbol;
            p.ranges.min = 0.0f;
            p.ranges.max = (float) (count - 1);
            p.ranges.def = (float) def;
            p.enumValues.count = count;
            p.enumValues.restrictedMode = true;
            ParameterEnumerationValue* const v = new ParameterEnumerationValue[count];
            for (uint32_t i = 0; i < count; ++i)
            {
                v[i].value = (float) i;
                v[i].label = labels[i];
            }
            p.enumValues.values = v;
        };
        switch (index)
        {
        case kRevision: {
            static const char* const labels[] = {"V1 Early", "V1 Late", "V2"};
            choice("Revision", "revision", 3, 0, labels);
            break;
        }
        case kDrive: knob("Drive", "drive"); break;
        case kPresence: knob("Presence", "presence"); break;
        case kBlend: knob("Blend", "blend"); break;
        case kLevel: knob("Level", "level"); break;
        case kBass: knob("Bass", "bass"); break;
        case kTreble: knob("Treble", "treble"); break;
        case kMid: knob("Mid (V2)", "mid"); break;
        case kMidShift: {
            static const char* const labels[] = {"500 Hz", "1000 Hz"};
            choice("Mid Shift (V2)", "mid_shift", 2, 0, labels);
            break;
        }
        case kBassShift: {
            static const char* const labels[] = {"40 Hz", "80 Hz"};
            choice("Bass Shift (V2)", "bass_shift", 2, 0, labels);
            break;
        }
        case kInputTrim:
            p.name = "Input Trim";
            p.symbol = "input_trim";
            p.unit = "dB";
            p.ranges.min = -18.0f;
            p.ranges.max = 18.0f;
            p.ranges.def = 0.0f;
            break;
        case kOutputTrim:
            p.name = "Output Trim";
            p.symbol = "output_trim";
            p.unit = "dB";
            p.ranges.min = -18.0f;
            p.ranges.max = 18.0f;
            p.ranges.def = 0.0f;
            break;
        case kOversampling: {
            static const char* const labels[] = {"1x", "2x", "4x"};
            choice("Oversampling", "oversampling", 3, 1, labels);
            break;
        }
        case kHQ:
            p.hints |= kParameterIsInteger | kParameterIsBoolean;
            p.name = "HQ";
            p.symbol = "hq";
            p.ranges.min = 0.0f;
            p.ranges.max = 1.0f;
            p.ranges.def = 1.0f;
            break;
        case kBypass:
            p.initDesignation(kParameterDesignationBypass);
            break;
        }
    }

    float getParameterValue(uint32_t i) const override { return i < kParameterCount ? fParams[i] : 0.0f; }
    void setParameterValue(uint32_t i, float v) override
    {
        if (i < kParameterCount)
            fParams[i] = v;
    }

    void activate() override
    {
        fSampleRate = getSampleRate();
        const int os = osFactor();
        fEarly.setOversamplingFactor(os);
        fEarly.prepare(fSampleRate, kMaxBlock);
        fEarly.reset();
        fLate.setOversamplingFactor(os);
        fLate.prepare(fSampleRate, kMaxBlock);
        fLate.reset();
        fV2.setOversamplingFactor(os);
        fV2.prepare(fSampleRate, kMaxBlock);
        fV2.reset();
        fVolts.assign(kMaxBlock, 0.0);
        fVoltsPrev.assign(kMaxBlock, 0.0);
        fInTrim.reset(fSampleRate, kTrimRampSeconds);
        fOutTrim.reset(fSampleRate, kTrimRampSeconds);
        fBypassMix.reset(fSampleRate, kBypassRampSeconds);
        fRevisionFade.reset(fSampleRate, kRevisionCrossfadeSeconds);
        fFirst = true;
    }

    void run(const float** inputs, float** outputs, uint32_t frames) override
    {
        const float* in = inputs[0];
        float* out = outputs[0];

        const int targetRevision = std::clamp((int) std::lround(fParams[kRevision]), 0, 2);
        const double inTrim = dbToGain(fParams[kInputTrim]);
        const double outTrim = dbToGain(fParams[kOutputTrim]);
        const double bypass = fParams[kBypass] > 0.5f ? 1.0 : 0.0;

        if (fFirst) // controls arrive with the first run(): start there, no ramps or crossfade
        {
            fFirst = false;
            fActive = targetRevision;
            fFadingFrom = -1;
            fInTrim.snap(inTrim);
            fOutTrim.snap(outTrim);
            fBypassMix.snap(bypass);
            fRevisionFade.snap(1.0);
            // The oversampling setting may differ from the one activate() assumed. Apply it with an
            // empty block (the circuit switches factor at the start of processBlock) and clear the state,
            // so playback starts exactly like a desktop instance prepared at this factor.
            const int os0 = osFactor();
            double none = 0.0;
            fEarly.setOversamplingFactor(os0);
            fEarly.processBlock(&none, 0);
            fEarly.reset();
            fLate.setOversamplingFactor(os0);
            fLate.processBlock(&none, 0);
            fLate.reset();
            fV2.setOversamplingFactor(os0);
            fV2.processBlock(&none, 0);
            fV2.reset();
        }

        if (targetRevision != fActive)
        {
            fFadingFrom = fActive;
            fActive = targetRevision;
            fRevisionFade.snap(0.0);
            fRevisionFade.setTarget(1.0);
        }

        // Pots and switches to all three graphs (change-gated inside setParams), as the desktop
        // plugin does, so a revision switch never starts from stale settings.
        const double drive = knob(kDrive), presence = knob(kPresence), blend = knob(kBlend), level = knob(kLevel);
        const double bass = knob(kBass), treble = knob(kTreble), mid = knob(kMid);
        const bool midLow = fParams[kMidShift] < 0.5f;   // index 0 = 500 Hz = the lower throw
        const bool bassLow = fParams[kBassShift] < 0.5f; // index 0 = 40 Hz
        const bool hq = fParams[kHQ] > 0.5f;
        const int os = osFactor();
        fEarly.setOversamplingFactor(os);
        fEarly.setHighQuality(hq);
        fEarly.setParams(drive, presence, blend, level, bass, treble);
        fLate.setOversamplingFactor(os);
        fLate.setHighQuality(hq);
        fLate.setParams(drive, presence, blend, level, bass, treble);
        fV2.setOversamplingFactor(os);
        fV2.setHighQuality(hq);
        fV2.setParams(drive, presence, blend, level, mid, midLow, bass, treble, bassLow);

        fInTrim.setTarget(inTrim);
        fOutTrim.setTarget(outTrim);
        fBypassMix.setTarget(bypass);

        for (uint32_t done = 0; done < frames;)
        {
            const int n = (int) std::min<uint32_t>(frames - done, (uint32_t) kMaxBlock);
            processChunk(in + done, out + done, n);
            done += (uint32_t) n;
        }
    }

private:
    double knob(uint32_t i) const { return std::clamp((double) fParams[i] / 10.0, 0.0, 1.0); }
    int osFactor() const { return 1 << std::clamp((int) std::lround(fParams[kOversampling]), 0, 2); }

    void runRevision(int revision, double* data, int n)
    {
        if (revision == 0)
            fEarly.processBlock(data, n);
        else if (revision == 1)
            fLate.processBlock(data, n);
        else
            fV2.processBlock(data, n);
    }

    static double outputScale(int revision)
    {
        // Per-revision makeup and the volts -> float conversion (outputGainFor() in the desktop plugin).
        return nalr::kOutputMakeup[revision] / nalr::kInputRef[revision];
    }

    void processChunk(const float* in, float* out, int n)
    {
        const bool crossfading = fFadingFrom >= 0;
        const double inRef = nalr::kInputRef[fActive];
        for (int i = 0; i < n; ++i)
            fVolts[(size_t) i] = (double) in[i] * fInTrim.next() * inRef;
        if (crossfading)
        {
            const double scale = nalr::kInputRef[fFadingFrom] / inRef;
            for (int i = 0; i < n; ++i)
                fVoltsPrev[(size_t) i] = fVolts[(size_t) i] * scale;
        }

        runRevision(fActive, fVolts.data(), n);
        if (crossfading)
            runRevision(fFadingFrom, fVoltsPrev.data(), n);

        const double gActive = outputScale(fActive);
        const double gFrom = crossfading ? outputScale(fFadingFrom) : gActive;
        for (int i = 0; i < n; ++i)
        {
            double wet = fVolts[(size_t) i] * gActive;
            if (crossfading)
            {
                const double f = fRevisionFade.next();
                wet = wet * f + fVoltsPrev[(size_t) i] * gFrom * (1.0 - f);
            }
            wet *= fOutTrim.next();
            const double mix = fBypassMix.next();
            out[i] = (float) (wet * (1.0 - mix) + (double) in[i] * mix);
        }
        if (crossfading && !fRevisionFade.isSmoothing())
            fFadingFrom = -1;
    }

    float fParams[kParameterCount];
    double fSampleRate = 48000.0;
    bool fFirst = true;
    int fActive = 0, fFadingFrom = -1;

    nalr::V1EarlyDSP fEarly;
    nalr::V1LateDSP fLate;
    nalr::V2DSP fV2;
    std::vector<double> fVolts, fVoltsPrev;
    LinearRamp fInTrim, fOutTrim, fBypassMix, fRevisionFade;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NoAmpPlugin)
};

Plugin* createPlugin()
{
    return new NoAmpPlugin();
}

END_NAMESPACE_DISTRHO
