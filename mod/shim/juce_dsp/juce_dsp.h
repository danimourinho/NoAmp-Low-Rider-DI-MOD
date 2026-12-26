// Minimal stand-in for <juce_dsp/juce_dsp.h>, used ONLY by the MOD (LV2/DPF) build in mod/.
//
// The NoAmp DSP (src/dsp) needs exactly three things from JUCE: juce::jmax, juce::dsp::AudioBlock
// (as a view over a channel-pointer array) and juce::dsp::Oversampling<double> configured as
// filterHalfBandFIREquiripple / isMaximumQuality=true / useIntegerLatency=true. This header
// re-implements that subset so the DSP builds on the MOD toolchain without JUCE.
//
// Faithfulness: the processing below is a line-for-line port of JUCE 8's
// Oversampling2TimesEquirippleFIR stage and the Thiran fractional-delay compensation
// (juce_Oversampling.cpp / juce_DelayLine.h, AGPLv3 like this project), and the filter
// coefficients in OversamplingCoefficients.h were dumped from JUCE's own
// FilterDesign<double>::designFIRLowpassHalfBandEquirippleMethod. mod/tests/os_shim_test.cpp
// checks the output against a render made with real JUCE.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "OversamplingCoefficients.h"

namespace juce
{
template <typename T>
constexpr T jmax(T a, T b) noexcept
{
    return a < b ? b : a;
}

namespace dsp
{
template <typename SampleType>
class AudioBlock
{
public:
    AudioBlock() = default;
    AudioBlock(SampleType* const* channelData, size_t numChannels, size_t numSamples) noexcept
        : channels(channelData), numCh(numChannels), numSamps(numSamples)
    {
    }
    SampleType* getChannelPointer(size_t channel) const noexcept { return channels[channel] + offset; }
    size_t getNumChannels() const noexcept { return numCh; }
    size_t getNumSamples() const noexcept { return numSamps; }

private:
    template <typename>
    friend class Oversampling;
    SampleType* const* channels = nullptr;
    size_t numCh = 0, numSamps = 0, offset = 0;
};

template <typename SampleType>
class Oversampling
{
public:
    enum FilterType
    {
        filterHalfBandFIREquiripple = 0,
        filterHalfBandPolyphaseIIR,
    };

    // Only (numChannels, numStages 1..3, filterHalfBandFIREquiripple, maxQuality=true,
    // integerLatency=true) is supported: that is the one configuration NoAmp uses.
    Oversampling(size_t numChannels, size_t numStages, FilterType, bool /*isMaximumQuality*/,
                 bool /*useIntegerLatency*/)
        : numChannels(numChannels)
    {
        for (size_t n = 0; n < numStages && n < 3; ++n)
            stages.emplace_back((int) n, numChannels);
        factor = (size_t) 1 << stages.size();

        // updateDelayLine(): fractional delay that makes the total latency an integer.
        const SampleType latency = getUncompensatedLatency();
        fractionalDelay = (SampleType) 1 - (latency - std::floor(latency));
        if (std::abs(fractionalDelay - (SampleType) 1) < (SampleType) 1e-12)
            fractionalDelay = 0;
        else if (fractionalDelay < (SampleType) 0.618)
            fractionalDelay += 1;
        delays.assign(numChannels, Thiran{});
        for (auto& d : delays)
            d.setDelay(fractionalDelay);
    }

    void initProcessing(size_t maxSamplesBeforeOversampling)
    {
        size_t n = maxSamplesBeforeOversampling;
        for (auto& s : stages)
        {
            s.initProcessing(n);
            n *= 2;
        }
        channelPtrs.assign(numChannels, nullptr);
        isReady = true;
        reset();
    }

    void reset() noexcept
    {
        if (isReady)
            for (auto& s : stages)
                s.reset();
        for (auto& d : delays)
            d.reset();
    }

    SampleType getLatencyInSamples() const noexcept { return getUncompensatedLatency() + fractionalDelay; }
    size_t getOversamplingFactor() const noexcept { return factor; }

    AudioBlock<SampleType> processSamplesUp(const AudioBlock<SampleType>& input) noexcept
    {
        size_t n = input.getNumSamples();
        for (size_t s = 0; s < stages.size(); ++s)
        {
            auto& st = stages[s];
            for (size_t ch = 0; ch < numChannels; ++ch)
            {
                const SampleType* in = s == 0 ? input.getChannelPointer(ch) : stages[s - 1].buffer[ch].data();
                st.processUp(ch, in, n);
            }
            n *= 2;
        }
        for (size_t ch = 0; ch < numChannels; ++ch)
            channelPtrs[ch] = stages.back().buffer[ch].data();
        return AudioBlock<SampleType>(channelPtrs.data(), numChannels, n);
    }

    void processSamplesDown(AudioBlock<SampleType>& output) noexcept
    {
        const size_t baseN = output.getNumSamples();
        for (size_t s = stages.size(); s-- > 0;)
        {
            const size_t outN = baseN << s; // samples at this stage's input rate
            for (size_t ch = 0; ch < numChannels; ++ch)
            {
                SampleType* out = s == 0 ? output.getChannelPointer(ch) : stages[s - 1].buffer[ch].data();
                stages[s].processDown(ch, out, outN);
            }
        }
        if (fractionalDelay > (SampleType) 0)
            for (size_t ch = 0; ch < numChannels; ++ch)
            {
                SampleType* d = output.getChannelPointer(ch);
                for (size_t i = 0; i < baseN; ++i)
                    d[i] = delays[ch].process(d[i]);
            }
    }

private:
    // JUCE DelayLine<SampleType, DelayLineInterpolationTypes::Thiran> with maximumDelay 8,
    // used exactly as Oversampling uses it (push then pop, fixed delay).
    struct Thiran
    {
        static constexpr int totalSize = 10; // jmax(4, 8 + 2)
        SampleType buf[totalSize] = {};
        int writePos = 0, readPos = 0;
        SampleType v = 0, delayFrac = 0, alpha = 0;
        int delayInt = 0;

        void setDelay(SampleType d) noexcept
        {
            d = std::min<SampleType>(std::max<SampleType>(d, 0), 8);
            delayInt = (int) std::floor(d);
            delayFrac = d - (SampleType) delayInt;
            if (delayFrac < (SampleType) 0.618 && delayInt >= 1)
            {
                delayFrac++;
                delayInt--;
            }
            alpha = (1 - delayFrac) / (1 + delayFrac);
        }
        void reset() noexcept
        {
            std::fill(buf, buf + totalSize, (SampleType) 0);
            writePos = readPos = 0;
            v = 0;
        }
        SampleType process(SampleType x) noexcept
        {
            buf[writePos] = x;
            writePos = (writePos + totalSize - 1) % totalSize;
            int i1 = readPos + delayInt, i2 = i1 + 1;
            if (i2 >= totalSize)
            {
                i1 %= totalSize;
                i2 %= totalSize;
            }
            const SampleType v1 = buf[i1], v2 = buf[i2];
            const SampleType out = delayFrac == (SampleType) 0 ? v1 : v2 + alpha * (v1 - v);
            v = out;
            readPos = (readPos + totalSize - 1) % totalSize;
            return out;
        }
    };

    // JUCE Oversampling2TimesEquirippleFIR, ported verbatim (single-rate structure, same state
    // handling, including its even-index-only shift in the up path).
    struct Stage
    {
        const double* firUp;
        const double* firDown;
        size_t NUp, NDown;
        std::vector<std::vector<SampleType>> buffer, stateUp, stateDown, stateDown2;
        std::vector<size_t> position;

        Stage(int n, size_t numCh)
        {
            switch (n)
            {
            case 0: firUp = kStage0Up; NUp = kStage0UpN; firDown = kStage0Down; NDown = kStage0DownN; break;
            case 1: firUp = kStage1Up; NUp = kStage1UpN; firDown = kStage1Down; NDown = kStage1DownN; break;
            default: firUp = kStage2Up; NUp = kStage2UpN; firDown = kStage2Down; NDown = kStage2DownN; break;
            }
            buffer.resize(numCh);
            stateUp.assign(numCh, std::vector<SampleType>(NUp, 0));
            stateDown.assign(numCh, std::vector<SampleType>(NDown, 0));
            stateDown2.assign(numCh, std::vector<SampleType>(NDown / 2 / 2 + 1, 0));
            position.assign(numCh, 0);
        }
        SampleType latency() const noexcept { return (SampleType) ((NUp - 1) + (NDown - 1)) * (SampleType) 0.5; }
        void initProcessing(size_t maxIn)
        {
            for (auto& b : buffer)
                b.assign(maxIn * 2, 0);
        }
        void reset() noexcept
        {
            for (auto* v : {&buffer, &stateUp, &stateDown, &stateDown2})
                for (auto& c : *v)
                    std::fill(c.begin(), c.end(), (SampleType) 0);
            std::fill(position.begin(), position.end(), (size_t) 0);
        }
        void processUp(size_t ch, const SampleType* samples, size_t numSamples) noexcept
        {
            const size_t N = NUp, Ndiv2 = N / 2;
            SampleType* out2 = buffer[ch].data();
            SampleType* buf = stateUp[ch].data();
            for (size_t i = 0; i < numSamples; ++i)
            {
                buf[N - 1] = 2 * samples[i];
                SampleType out = 0;
                for (size_t k = 0; k < Ndiv2; k += 2)
                    out += (buf[k] + buf[N - k - 1]) * (SampleType) firUp[k];
                out2[i << 1] = out;
                out2[(i << 1) + 1] = buf[Ndiv2 + 1] * (SampleType) firUp[Ndiv2];
                for (size_t k = 0; k < N - 2; k += 2)
                    buf[k] = buf[k + 2];
            }
        }
        void processDown(size_t ch, SampleType* samples, size_t numSamples) noexcept
        {
            const size_t N = NDown, Ndiv2 = N / 2, Ndiv4 = Ndiv2 / 2;
            const SampleType* in2 = buffer[ch].data();
            SampleType* buf = stateDown[ch].data();
            SampleType* buf2 = stateDown2[ch].data();
            size_t pos = position[ch];
            for (size_t i = 0; i < numSamples; ++i)
            {
                buf[N - 1] = in2[i << 1];
                SampleType out = 0;
                for (size_t k = 0; k < Ndiv2; k += 2)
                    out += (buf[k] + buf[N - k - 1]) * (SampleType) firDown[k];
                out += buf2[pos] * (SampleType) firDown[Ndiv2];
                buf2[pos] = in2[(i << 1) + 1];
                samples[i] = out;
                for (size_t k = 0; k < N - 2; ++k)
                    buf[k] = buf[k + 2];
                pos = (pos == 0 ? Ndiv4 : pos - 1);
            }
            position[ch] = pos;
        }
    };

    SampleType getUncompensatedLatency() const noexcept
    {
        SampleType latency = 0;
        size_t order = 1;
        for (auto& s : stages)
        {
            order *= 2;
            latency += s.latency() / (SampleType) order;
        }
        return latency;
    }

    size_t numChannels;
    size_t factor = 1;
    bool isReady = false;
    std::vector<Stage> stages;
    std::vector<Thiran> delays;
    std::vector<SampleType*> channelPtrs;
    SampleType fractionalDelay = 0;
};
} // namespace dsp
} // namespace juce
