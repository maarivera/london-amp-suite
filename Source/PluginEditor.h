#pragma once
#include "PluginProcessor.h"
#include "UI/Components.h"
#include "UI/Skin.h"

class LondonEditor : public juce::AudioProcessorEditor
{
public:
    explicit LondonEditor (LondonProcessor&);
    ~LondonEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int designW = 1200, designH = 760;

private:
    class Content;
    LondonProcessor& proc;
    LondonLookAndFeel lnf;
    std::unique_ptr<Content> content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LondonEditor)
};
