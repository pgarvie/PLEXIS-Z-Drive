#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "Dsp/ZDriveDsp.h"

namespace ParamIDs
{
    static const juce::String volume { "volume" };
    static const juce::String gain   { "gain" };
    static const juce::String tone   { "tone" };
    static const juce::String voice  { "voice" };
    static const juce::String active { "active" };   // footswitch : true = effet engagé
}

class PlexisZDriveProcessor : public juce::AudioProcessor
{
public:
    PlexisZDriveProcessor();
    ~PlexisZDriveProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PLEXIS Z-Drive"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    plexis::zdrive::Params readParams() const;

    std::array<plexis::zdrive::ZDriveChannel, 2> channels;   // double-mono en stéréo

    std::atomic<float>* pVolume = nullptr;
    std::atomic<float>* pGain   = nullptr;
    std::atomic<float>* pTone   = nullptr;
    std::atomic<float>* pVoice  = nullptr;
    std::atomic<float>* pActive = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlexisZDriveProcessor)
};
