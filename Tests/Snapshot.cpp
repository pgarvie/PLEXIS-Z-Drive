// Contrôle headless : instancie le processeur, traite de l'audio, restaure l'état, et rend l'éditeur en PNG.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String outDir = argc > 1 ? argv[1] : ".";

    PlexisZDriveProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000.0, 512);
    proc.prepareToPlay (48000.0, 512);

    auto set = [&] (const juce::String& id, float v)
    {
        auto* p = proc.apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (v));
    };
    set (ParamIDs::gain, 0.7f); set (ParamIDs::tone, 0.35f); set (ParamIDs::voice, 0.8f); set (ParamIDs::volume, 0.65f);

    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    double ph = 0; bool ok = true; float maxAbs = 0;
    for (int b = 0; b < 94; ++b)
    {
        for (int i = 0; i < 512; ++i, ph += 2.0 * 3.14159265358979 * 220.0 / 48000.0)
            for (int ch = 0; ch < 2; ++ch) buf.setSample (ch, i, 0.25f * (float) std::sin (ph));
        proc.processBlock (buf, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i) { const float v = buf.getSample (ch, i); if (! std::isfinite (v)) ok = false; maxAbs = std::max (maxAbs, std::abs (v)); }
    }
    std::printf ("processBlock fini : %s, crête de sortie %.4f\n", ok ? "oui" : "NON", maxAbs);

    juce::MemoryBlock state; proc.getStateInformation (state);
    PlexisZDriveProcessor proc2; proc2.setStateInformation (state.getData(), (int) state.getSize());
    std::printf ("restauration d'état : gain %.3f (attendu 0.700), voice %.3f (attendu 0.800)\n",
                 proc2.apvts.getRawParameterValue (ParamIDs::gain)->load(), proc2.apvts.getRawParameterValue (ParamIDs::voice)->load());

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    juce::File f (outDir + "/editor.png");
    juce::FileOutputStream os (f); os.setPosition (0); os.truncate();
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("snapshot %dx%d -> %s\n", img.getWidth(), img.getHeight(), f.getFullPathName().toRawUTF8());
    ed.reset();
    return ok ? 0 : 1;
}
