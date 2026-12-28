#pragma once
#include "PluginProcessor.h"
#include "gui/Screens.h"

class StreetCheckEditor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget
{
public:
    explicit StreetCheckEditor (StreetCheckProcessor&);
    ~StreetCheckEditor() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff0d1116)); }
    void resized() override;
    void advance (float seconds);                        // un cuadro de animación (las pruebas lo llaman directo)
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    struct Backdrop final : street::RackItem
    {
        explicit Backdrop (street::Shared&);
        void paint (juce::Graphics&) override;
        void tick (float) override;
        int lastKey = -1;
    };
    struct Look final : juce::LookAndFeel_V4
    {
        Look();
        void drawCornerResizer (juce::Graphics&, int, int, bool, bool) override {}
    };
    template <typename T, typename... Args> T& add (Args&&... args)
    {
        auto p = std::make_unique<T> (shared, std::forward<Args> (args)...);
        auto& r = *p;
        panel.addAndMakeVisible (r);
        items.push_back (std::move (p));
        return r;
    }
    street::Button& button (juce::Rectangle<float>, std::function<juce::String()>, std::function<bool()>, std::function<void()>,
                            const juce::String& tip, float px = 13.0f, juce::Colour tint = {});
    void buildHeader();  void buildCentre();  void buildBottom();
    void savePreset();   void openPreset();   void impulseMenu (int device);  void chooseImpulse (int device);
    void extras (juce::PopupMenu&);

    StreetCheckProcessor& proc;
    street::Skin skin;
    street::Shared shared { proc, skin };
    street::MixModel mix;
    Look look;
    juce::Component panel;
    std::vector<std::unique_ptr<street::RackItem>> items;
    juce::TooltipWindow tips { this, 700 };
    std::unique_ptr<juce::FileChooser> chooser;
    double lastTime = 0.0;
    juce::VBlankAttachment vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StreetCheckEditor)
};
