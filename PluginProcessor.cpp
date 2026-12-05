#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
    String dbText (float v)
    {
        return String (v > 0.05f ? "+" : "") + String (v, 1) + " dB";
    }
}

ArpDriveEqProcessor::ArpDriveEqProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  AudioChannelSet::stereo(), true)
                        .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (int b = 0; b < arpdeq::kNumBands; ++b)
    {
        bands[b].enabled = apvts.getRawParameterValue (bandId (b, "on"));
        bands[b].type    = apvts.getRawParameterValue (bandId (b, "type"));
        bands[b].freq    = apvts.getRawParameterValue (bandId (b, "freq"));
        bands[b].gain    = apvts.getRawParameterValue (bandId (b, "gain"));
        bands[b].q       = apvts.getRawParameterValue (bandId (b, "q"));
        bands[b].drive   = apvts.getRawParameterValue (bandId (b, "drive"));
        bands[b].sat     = apvts.getRawParameterValue (bandId (b, "sat"));
        bands[b].satOn   = apvts.getRawParameterValue (bandId (b, "drvon"));
    }
    outputPtr = apvts.getRawParameterValue ("output");
    inputPtr  = apvts.getRawParameterValue ("input");
    clipPtr   = apvts.getRawParameterValue ("clip");
    bypassPtr = apvts.getRawParameterValue ("bypass");
    bypassParam = dynamic_cast<AudioParameterBool*> (apvts.getParameter ("bypass"));
}

AudioProcessorValueTreeState::ParameterLayout ArpDriveEqProcessor::createLayout()
{
    using R = NormalisableRange<float>;

    std::vector<std::unique_ptr<RangedAudioParameter>> params;
    static const float defaultFreq[arpdeq::kNumBands] = { 80.f, 200.f, 500.f, 1000.f, 2500.f, 5000.f, 9000.f, 14000.f };

    for (int b = 0; b < arpdeq::kNumBands; ++b)
    {
        const String n = "Band " + String (b + 1) + " ";

        params.push_back (std::make_unique<AudioParameterBool> (
            ParameterID { bandId (b, "on"), 1 }, n + "On", false));

        params.push_back (std::make_unique<AudioParameterChoice> (
            ParameterID { bandId (b, "type"), 1 }, n + "Type",
            StringArray { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" }, 0));

        R fr (20.f, 20000.f, 0.01f);
        fr.setSkewForCentre (1000.f);
        params.push_back (std::make_unique<AudioParameterFloat> (
            ParameterID { bandId (b, "freq"), 1 }, n + "Freq", fr, defaultFreq[b],
            AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int)
                {
                    return v >= 1000.f ? String (v / 1000.f, 2) + " kHz"
                                       : String (v, v < 100.f ? 1 : 0) + " Hz";
                })
                .withValueFromStringFunction ([] (const String& t)
                {
                    const float v = t.getFloatValue();
                    return t.containsIgnoreCase ("k") ? v * 1000.f : v;
                })));

        params.push_back (std::make_unique<AudioParameterFloat> (
            ParameterID { bandId (b, "gain"), 1 }, n + "Gain", R (-24.f, 24.f, 0.1f), 0.f,
            AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return dbText (v); })
                .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); })));

        R qr (0.1f, 18.f, 0.01f);
        qr.setSkewForCentre (1.0f);
        params.push_back (std::make_unique<AudioParameterFloat> (
            ParameterID { bandId (b, "q"), 1 }, n + "Q", qr, 1.0f,
            AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return String (v, 2); })
                .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); })));

        params.push_back (std::make_unique<AudioParameterFloat> (
            ParameterID { bandId (b, "drive"), 1 }, n + "Drive", R (0.f, 1.f, 0.01f), 0.f,
            AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.f)) + " %"; })
                .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue() * 0.01f; })));

        params.push_back (std::make_unique<AudioParameterChoice> (
            ParameterID { bandId (b, "sat"), 1 }, n + "Saturation", StringArray { "Tube", "Console" }, 0));

        params.push_back (std::make_unique<AudioParameterBool> (
            ParameterID { bandId (b, "drvon"), 1 }, n + "Drive On", true));
    }

    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { "input", 1 }, "Input", R (-24.f, 24.f, 0.1f), 0.f,
        AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return dbText (v); })
            .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); })));

    params.push_back (std::make_unique<AudioParameterBool> (
        ParameterID { "clip", 1 }, "Clipper -0.3 dB", false));

    params.push_back (std::make_unique<AudioParameterBool> (
        ParameterID { "bypass", 1 }, "Bypass", false));

    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { "output", 1 }, "Output", R (-24.f, 24.f, 0.1f), 0.f,
        AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return dbText (v); })
            .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); })));

    return { params.begin(), params.end() };
}

void ArpDriveEqProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    // suréchantillonnage : x4 jusqu'à 48 kHz, x2 jusqu'à 96 kHz, rien au-delà
    const int stages = sampleRate <= 50000.0 ? 2 : (sampleRate <= 100000.0 ? 1 : 0);
    maxBlock = jmax (32, samplesPerBlock);

    oversampler = std::make_unique<dsp::Oversampling<float>> (
        2, (size_t) stages, dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    oversampler->initProcessing ((size_t) maxBlock);
    oversampler->reset();

    const int factor = 1 << stages;
    osFactorAtomic.store (factor);
    sampleRateAtomic.store (sampleRate);
    engine.prepare (sampleRate * factor);
    const int latency = roundToInt (oversampler->getLatencyInSamples());
    setLatencySamples (latency);

    dryBuffer.setSize (2, maxBlock, false, true, false);
    for (auto& d : dryDelay)
        d.assign ((size_t) jmax (1, latency), 0.0f);
    delayPos = 0;
    bypassMix = bypassPtr->load() > 0.5f ? 1.0f : 0.0f;

    lastInGain = Decibels::decibelsToGain (inputPtr->load());
    outSmooth.reset (sampleRate * factor, 0.02);
    outSmooth.setCurrentAndTargetValue (Decibels::decibelsToGain (outputPtr->load()));
}

bool ArpDriveEqProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

void ArpDriveEqProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;

    const int n   = buffer.getNumSamples();
    const int nCh = jmin (buffer.getNumChannels(), 2);

    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, n);

    for (int b = 0; b < arpdeq::kNumBands; ++b)
    {
        auto& s = settings[b];
        s.enabled = bands[b].enabled->load() > 0.5f;
        s.type    = jlimit (0, (int) arpdeq::NumBandTypes - 1, (int) std::lround (bands[b].type->load()));
        s.freq    = bands[b].freq->load();
        s.gain    = bands[b].gain->load();
        s.q       = bands[b].q->load();
        s.drive   = bands[b].drive->load();
        s.sat     = arpdeq::satFromChoice ((int) std::lround (bands[b].sat->load()));
        s.satOn   = bands[b].satOn->load() > 0.5f;
    }

    // 0. copie du signal d'origine, retardé de la latence (pour un bypass parfaitement aligné)
    if (dryBuffer.getNumSamples() < n)
        dryBuffer.setSize (2, n, false, true, true);

    {
        const int L = (int) dryDelay[0].size();
        const bool hasLatency = getLatencySamples() > 0;
        for (int c = 0; c < nCh; ++c)
        {
            const float* src = buffer.getReadPointer (c);
            float* dst = dryBuffer.getWritePointer (c);
            if (! hasLatency) { std::copy (src, src + n, dst); continue; }

            auto& line = dryDelay[c];
            int pos = delayPos;
            for (int i = 0; i < n; ++i)
            {
                dst[i] = line[(size_t) pos];
                line[(size_t) pos] = src[i];
                if (++pos >= L) pos = 0;
            }
        }
        if (hasLatency)
            delayPos = (delayPos + n) % L;
    }

    // 1. gain d'entrée, puis mesure d'entrée
    const float gin = Decibels::decibelsToGain (inputPtr->load());
    buffer.applyGainRamp (0, n, lastInGain, gin);
    lastInGain = gin;

    for (int c = 0; c < nCh; ++c)
        pushPeak (meterIn[c], buffer.getMagnitude (c, 0, n));
    if (nCh == 1)
        pushPeak (meterIn[1], meterIn[0].load());

    // 2. EQ + saturations + Output + clipper, à la fréquence suréchantillonnée
    clipOn = clipPtr->load() > 0.5f;
    outSmooth.setTargetValue (Decibels::decibelsToGain (outputPtr->load()));

    for (int start = 0; start < n; start += maxBlock)
        processChunk (buffer, start, jmin (maxBlock, n - start), nCh);

    // 3. sécurité : le filtre de sous-échantillonnage peut dépasser de quelques centièmes de dB
    if (clipOn)
        for (int c = 0; c < nCh; ++c)
            FloatVectorOperations::clip (buffer.getWritePointer (c), buffer.getReadPointer (c),
                                         -kClipCeiling, kClipCeiling, n);

    // 4. bypass (ON/OFF) : fondu de 15 ms entre le signal traité et le signal d'origine
    {
        const float target = bypassPtr->load() > 0.5f ? 1.0f : 0.0f;
        if (bypassMix != target || target > 0.5f)
        {
            const float step = 1.0f / (float) jmax (1.0, getSampleRate() * 0.015);
            float bm = bypassMix;
            for (int i = 0; i < n; ++i)
            {
                bm = target > bm ? jmin (target, bm + step) : jmax (target, bm - step);
                for (int c = 0; c < nCh; ++c)
                {
                    float* w = buffer.getWritePointer (c);
                    w[i] += (dryBuffer.getReadPointer (c)[i] - w[i]) * bm;
                }
            }
            bypassMix = bm;
        }
    }

    // 5. mesure de sortie (tout en bout de chaîne : après Output, clipper et bypass)
    for (int c = 0; c < nCh; ++c)
        pushPeak (meterOut[c], buffer.getMagnitude (c, 0, n));
    if (nCh == 1)
        pushPeak (meterOut[1], meterOut[0].load());

    // signal de sortie (mono) pour l'analyseur
    float tmp[512];
    for (int start = 0; start < n; start += 512)
    {
        const int len = jmin (512, n - start);
        for (int i = 0; i < len; ++i)
        {
            float sum = 0.0f;
            for (int c = 0; c < nCh; ++c)
                sum += buffer.getReadPointer (c)[start + i];
            tmp[i] = nCh > 0 ? sum / (float) nCh : 0.0f;
        }
        pushAnalyserSamples (tmp, len);
    }
}

void ArpDriveEqProcessor::processChunk (AudioBuffer<float>& buffer, int start, int num, int nCh)
{
    if (nCh <= 0 || oversampler == nullptr)
        return;

    dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) nCh, (size_t) start, (size_t) num);
    auto up = oversampler->processSamplesUp (block);

    float* ptrs[2] = { up.getChannelPointer (0), nCh > 1 ? up.getChannelPointer (1) : nullptr };
    const int numUp = (int) up.getNumSamples();
    engine.process (ptrs, nCh, numUp, settings);

    // Output (lissé) puis clipper à genou doux : linéaire jusqu'à -1,7 dBFS, plafond -0,3 dBFS
    const float c = kClipCeiling, k = 0.85f * kClipCeiling;
    for (int i = 0; i < numUp; ++i)
    {
        const float g = outSmooth.getNextValue();
        for (int ch = 0; ch < nCh; ++ch)
        {
            float v = ptrs[ch][i] * g;
            if (clipOn)
            {
                const float a = std::abs (v);
                if (a > k)
                    v = std::copysign (k + (c - k) * std::tanh ((a - k) / (c - k)), v);
            }
            ptrs[ch][i] = v;
        }
    }

    oversampler->processSamplesDown (block);
}

void ArpDriveEqProcessor::pushAnalyserSamples (const float* src, int num)
{
    int s1, n1, s2, n2;
    fifo.prepareToWrite (num, s1, n1, s2, n2);

    if (n1 > 0) std::copy (src, src + n1, fifoData.begin() + s1);
    if (n2 > 0) std::copy (src + n1, src + n1 + n2, fifoData.begin() + s2);

    fifo.finishedWrite (n1 + n2);
}

int ArpDriveEqProcessor::pullAnalyserSamples (float* dest, int maxNum)
{
    int s1, n1, s2, n2;
    fifo.prepareToRead (maxNum, s1, n1, s2, n2);

    if (n1 > 0) std::copy (fifoData.begin() + s1, fifoData.begin() + s1 + n1, dest);
    if (n2 > 0) std::copy (fifoData.begin() + s2, fifoData.begin() + s2 + n2, dest + n1);

    fifo.finishedRead (n1 + n2);
    return n1 + n2;
}

AudioProcessorEditor* ArpDriveEqProcessor::createEditor()
{
    return new ArpDriveEqEditor (*this);
}

void ArpDriveEqProcessor::getStateInformation (MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void ArpDriveEqProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ArpDriveEqProcessor();
}
