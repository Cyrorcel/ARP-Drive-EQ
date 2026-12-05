#pragma once
#include <juce_dsp/juce_dsp.h>
#include <map>
#include "PluginProcessor.h"

// Look & feel "aluminium brossé" : boutons métalliques usinés, rendus pixel par pixel
class ArpDriveLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ArpDriveLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&,
                         bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&,
                           bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    juce::Label* createSliderTextBox (juce::Slider&) override;

    juce::Font getLabelFont (juce::Label&) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;

    // bouton carré en plastique (verre coloré dans un cadre noir), rendu pixel par pixel et mis en cache
    void drawLamp (juce::Graphics&, juce::Rectangle<float> lens, juce::Colour, float light, bool pressed);

private:
    const juce::Image& knobImage (int diameterPx);
    const juce::Image& lampImage (int lensPx, juce::Colour, float light);
    std::map<int, juce::Image> knobCache;
    std::map<juce::uint64, juce::Image> lampCache;
};

// Texte gravé dans l'aluminium
class EngravedLabel : public juce::Component
{
public:
    void setText (const juce::String& t) { text = t; repaint(); }
    void paint (juce::Graphics&) override;

private:
    juce::String text;
};

// Inverseur à 2 positions sous le Drive : TUBE / CONSOLE
class SatSelector : public juce::Component
{
public:
    std::function<void (int)> onPick;

    void setIndex (int i);
    int  getIndex() const { return index; }

    void paint (juce::Graphics&) override;
    void mouseDown  (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true;  repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }

private:
    int  index = 0;
    bool hover = false;
};

// VU-mètre stéréo à LED (crête), dans une fenêtre noire encastrée
class LedMeter : public juce::Component
{
public:
    explicit LedMeter (const juce::String& title);

    // niveaux en dBFS (affichés), maintien de crête en dBFS,
    // voyants : 0 = éteint, 1 = ambre (le clipper travaille), 2 = rouge (dépassement de 0 dBFS)
    void setLevels (const float* levelDb, const float* holdDb, const int* over);
    void paint (juce::Graphics&) override;

    static float ledThreshold (int index);   // seuil de chaque LED, de bas en haut
    static int   numLeds();

private:
    juce::String title;
    float level[2] { -100.0f, -100.0f };
    float hold[2]  { -100.0f, -100.0f };
    int   over[2]  { 0, 0 };
};

class ArpDriveEqEditor : public juce::AudioProcessorEditor,
                      private juce::Timer
{
public:
    explicit ArpDriveEqEditor (ArpDriveEqProcessor&);
    ~ArpDriveEqEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseDown        (const juce::MouseEvent&) override;
    void mouseDrag        (const juce::MouseEvent&) override;
    void mouseUp          (const juce::MouseEvent&) override;
    void mouseMove        (const juce::MouseEvent&) override;
    void mouseExit        (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove   (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    struct Knob
    {
        juce::Slider  slider;
        EngravedLabel label;
    };

    void timerCallback() override;
    void renderBackground();
    void drawGraph (juce::Graphics&);
    void updateSpectrum();
    void selectBand (int index);
    void bandButtonClicked (int index);
    void setupKnob (Knob&, const juce::String& name, bool withLabel = true);

    // conversions graphique <-> valeurs
    float freqToX (float f) const;
    float xToFreq (float x) const;
    float gainToY (float g) const;
    float yToGain (float y) const;
    juce::Point<float> nodePos (int band, const arpdeq::BandSettings&) const;
    arpdeq::BandSettings readBand (int band) const;
    int   hitTestNode (juce::Point<float>) const;

    // paramètres (avec gestes pour l'automation)
    juce::RangedAudioParameter* param (int band, const char* name) const;
    void setParam (int band, const char* name, float plainValue);
    void addBandAt (juce::Point<float> pos);
    void showBandMenu (int band);

    ArpDriveEqProcessor& proc;
    ArpDriveLookAndFeel lnf;
    juce::Image background;

    Knob inputKnob, freqKnob, gainKnob, qKnob, driveKnob, outputKnob;
    LedMeter inMeter { "IN" }, outMeter { "OUT" };
    juce::ToggleButton clipButton;
    SatSelector satSelector;
    juce::ComboBox typeBox;
    juce::ToggleButton powerButton;   // ON/OFF du plug-in (bypass)
    juce::ToggleButton driveOnButton; // ON/OFF du module Drive de la bande sélectionnée
    juce::TextButton bandButtons[arpdeq::kNumBands];

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> freqAtt, gainAtt, qAtt, driveAtt, outputAtt, inputAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> clipAtt, driveOnAtt;
    std::unique_ptr<juce::ParameterAttachment> powerAtt;

    // balistique des VU-mètres : [0] entrée, [1] sortie ; [x][canal]
    struct MeterState
    {
        float level[2]    { -100.0f, -100.0f };
        float hold[2]     { -100.0f, -100.0f };
        float holdTime[2] { 0.0f, 0.0f };
        float overTime[2] { 0.0f, 0.0f };
        int   overKind[2] { 0, 0 };
    };
    MeterState meterState[2];
    juce::uint32 lastMeterMs = 0;
    void updateMeters();
    std::unique_ptr<juce::ParameterAttachment> satAtt;

    int selected  = 0;
    int hoverBand = -1;
    int dragBand  = -1;
    int lastType  = -1;
    int lastEnabled[arpdeq::kNumBands] = { -1, -1, -1, -1, -1, -1, -1, -1 };

    // analyseur
    static constexpr int kFFTOrder = 12;
    static constexpr int kFFT = 1 << kFFTOrder;
    juce::dsp::FFT fft { kFFTOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) kFFT, juce::dsp::WindowingFunction<float>::hann, false };
    std::array<float, 2 * kFFT> fftData {};
    std::array<float, kFFT> ring {};
    std::array<float, 8192> pullBuf {};
    std::vector<float> specDb;

    static constexpr int W = 1040;
    static constexpr int H = 616;

    const juce::Rectangle<float> graphRect { 108.f, 72.f, 824.f, 316.f };
    const juce::Rectangle<int>   inMeterRect  { 18, 72, 78, 316 };
    const juce::Rectangle<int>   outMeterRect { 944, 72, 78, 316 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ArpDriveEqEditor)
};
