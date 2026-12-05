#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "EqEngine.h"

class ArpDriveEqProcessor : public juce::AudioProcessor
{
public:
    ArpDriveEqProcessor();
    ~ArpDriveEqProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "ARP DRIVE EQ"; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ex. bandId (0, "freq") -> "b1_freq"
    static juce::String bandId (int band, const char* name)
    {
        return "b" + juce::String (band + 1) + "_" + name;
    }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    struct BandPtrs
    {
        std::atomic<float>* enabled = nullptr;
        std::atomic<float>* type    = nullptr;
        std::atomic<float>* freq    = nullptr;
        std::atomic<float>* gain    = nullptr;
        std::atomic<float>* q       = nullptr;
        std::atomic<float>* drive   = nullptr;
        std::atomic<float>* sat     = nullptr;
        std::atomic<float>* satOn   = nullptr;
    };

    juce::AudioProcessorValueTreeState apvts;
    BandPtrs bands[arpdeq::kNumBands];
    std::atomic<float>* outputPtr = nullptr;
    std::atomic<float>* inputPtr  = nullptr;
    std::atomic<float>* clipPtr   = nullptr;
    std::atomic<float>* bypassPtr = nullptr;
    juce::AudioParameterBool* bypassParam = nullptr;   // ON/OFF du plug-in (bypass : le son passe)

    // crêtes mesurées (linéaires) depuis la dernière lecture par l'éditeur : [0] = gauche, [1] = droite
    std::atomic<float> meterIn[2]  { { 0.0f }, { 0.0f } };
    std::atomic<float> meterOut[2] { { 0.0f }, { 0.0f } };
    float readAndResetMeter (std::atomic<float>& m) { return m.exchange (0.0f); }

    static constexpr float kClipCeiling = 0.96605088f;   // -0,3 dBFS
    std::atomic<double> sampleRateAtomic { 44100.0 };
    std::atomic<int>    osFactorAtomic { 4 };   // facteur de suréchantillonnage du moteur (pour l'affichage)

    // analyseur de spectre : l'éditeur récupère ici le signal de sortie (mono)
    int pullAnalyserSamples (float* dest, int maxNum);

private:
    void pushAnalyserSamples (const float* src, int num);

    void processChunk (juce::AudioBuffer<float>& buffer, int start, int num, int nCh);

    arpdeq::EqEngine engine;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    int maxBlock = 512;
    arpdeq::BandSettings settings[arpdeq::kNumBands];
    float lastInGain = 1.0f;

    // bypass : signal d'origine retardé de la latence du suréchantillonnage, fondu de 15 ms
    juce::AudioBuffer<float> dryBuffer;
    std::vector<float> dryDelay[2];
    int delayPos = 0;
    float bypassMix = 0.0f;   // 0 = traité, 1 = bypass
    juce::SmoothedValue<float> outSmooth;
    bool clipOn = false;

    static void pushPeak (std::atomic<float>& m, float v)
    {
        float cur = m.load (std::memory_order_relaxed);
        while (v > cur && ! m.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }

    static constexpr int kFifoSize = 16384;
    juce::AbstractFifo fifo { kFifoSize };
    std::array<float, (size_t) kFifoSize> fifoData {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ArpDriveEqProcessor)
};
