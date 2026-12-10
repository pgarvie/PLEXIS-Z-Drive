#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout PlexisZDriveProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> params;
    const NormalisableRange<float> knob (0.0f, 1.0f, 0.001f);

    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::volume, 1 }, "Volume", knob, 0.5f));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::gain,   1 }, "Gain",   knob, 0.4f));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::tone,   1 }, "Tone",   knob, 0.6f));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::voice,  1 }, "Voice",  knob, 0.5f));
    params.push_back (std::make_unique<AudioParameterBool>  (ParameterID { ParamIDs::active, 1 }, "Active", true));

    return { params.begin(), params.end() };
}

PlexisZDriveProcessor::PlexisZDriveProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pVolume = apvts.getRawParameterValue (ParamIDs::volume);
    pGain   = apvts.getRawParameterValue (ParamIDs::gain);
    pTone   = apvts.getRawParameterValue (ParamIDs::tone);
    pVoice  = apvts.getRawParameterValue (ParamIDs::voice);
    pActive = apvts.getRawParameterValue (ParamIDs::active);
}

bool PlexisZDriveProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
}

plexis::zdrive::Params PlexisZDriveProcessor::readParams() const
{
    plexis::zdrive::Params p;
    p.volume = pVolume->load();
    p.gain   = pGain->load();
    p.tone   = pTone->load();
    p.voice  = pVoice->load();
    p.active = pActive->load() > 0.5f;
    return p;
}

void PlexisZDriveProcessor::prepareToPlay (double sampleRate, int)
{
    const auto p = readParams();
    for (auto& c : channels)
    {
        c.setParams (p, true);
        c.prepare (sampleRate);     // construit la table de l'écrêteur ici, hors thread audio
        c.setParams (p, true);
    }
}

void PlexisZDriveProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;

    const int numCh = std::min (buffer.getNumChannels(), 2);
    const int n = buffer.getNumSamples();

    const auto p = readParams();
    for (int ch = 0; ch < numCh; ++ch)
    {
        channels[(size_t) ch].setParams (p);
        channels[(size_t) ch].process (buffer.getWritePointer (ch), n);
    }
}

AudioProcessorEditor* PlexisZDriveProcessor::createEditor()
{
    return new PlexisZDriveEditor (*this);
}

void PlexisZDriveProcessor::getStateInformation (MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void PlexisZDriveProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PlexisZDriveProcessor();
}
