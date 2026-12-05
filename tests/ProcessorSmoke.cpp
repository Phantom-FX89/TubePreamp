#include "PluginProcessor.h"

#include <cmath>
#include <iostream>

namespace
{
bool expect (bool condition, const char* message)
{
    if (! condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

void fillSine (juce::AudioBuffer<float>& buffer, float amplitude, float frequencyHz, double sampleRate)
{
    const float step = juce::MathConstants<float>::twoPi * frequencyHz / static_cast<float> (sampleRate);

    for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
    {
        const float value = amplitude * std::sin (step * static_cast<float> (sample));

        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            buffer.setSample (channel, sample, value);
    }
}

bool bufferMatches (const juce::AudioBuffer<float>& actual,
                    const juce::AudioBuffer<float>& expectedBuffer,
                    float tolerance)
{
    if (actual.getNumChannels() != expectedBuffer.getNumChannels()
        || actual.getNumSamples() != expectedBuffer.getNumSamples())
        return false;

    for (int channel = 0; channel < actual.getNumChannels(); ++channel)
        for (int sample = 0; sample < actual.getNumSamples(); ++sample)
            if (std::abs (actual.getSample (channel, sample) - expectedBuffer.getSample (channel, sample)) > tolerance)
                return false;

    return true;
}
} // namespace

int main()
{
    int failures = 0;
    TubePreampProcessor processor;

    failures += ! expect (processor.getName() == "Tube Preamp", "plugin name");
    failures += ! expect (! processor.acceptsMidi(), "effect does not accept MIDI");
    failures += ! expect (std::abs (processor.getTailLengthSeconds()) < 1.0e-9, "no tail");
    failures += ! expect (processor.getNumPrograms() == 1, "one program");

    auto* gain = processor.apvts.getParameter ("micGain");
    auto* drive = processor.apvts.getParameter ("drive");
    auto* tone = processor.apvts.getParameter ("toneMode");
    failures += ! expect (gain != nullptr && drive != nullptr && tone != nullptr, "parameter ids exist");

    if (gain == nullptr || drive == nullptr || tone == nullptr)
        return 1;

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 128;

    // Defaults: 0 dB, drive 0, tone off. Smoothers are snapped in prepareToPlay,
    // so the block is a passthrough.
    gain->setValueNotifyingHost (0.25f); // 0 dB on the -20..+60 range
    drive->setValueNotifyingHost (0.5f); // 0 on the -1..+1 range
    tone->setValueNotifyingHost (0.0f);
    processor.prepareToPlay (sampleRate, blockSize);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    fillSine (buffer, 0.2f, 440.0f, sampleRate);
    const juce::AudioBuffer<float> passthrough (buffer);
    processor.processBlock (buffer, midi);
    failures += ! expect (bufferMatches (buffer, passthrough, 1.0e-6f), "default block is a passthrough");

    // +20 dB is normalised 0.5. prepareToPlay snaps the smoother so the block
    // does not have to wait out the 20 ms ramp.
    gain->setValueNotifyingHost (0.5f);
    processor.prepareToPlay (sampleRate, blockSize);
    fillSine (buffer, 0.05f, 440.0f, sampleRate);
    juce::AudioBuffer<float> boosted (buffer);

    for (int channel = 0; channel < boosted.getNumChannels(); ++channel)
        for (int sample = 0; sample < boosted.getNumSamples(); ++sample)
            boosted.setSample (channel, sample, boosted.getSample (channel, sample) * juce::Decibels::decibelsToGain (20.0f));

    processor.processBlock (buffer, midi);
    failures += ! expect (bufferMatches (buffer, boosted, 1.0e-4f), "+20 dB mic gain settles at 10x");

    gain->setValueNotifyingHost (0.25f);
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    gain->setValueNotifyingHost (0.5f);
    const float changed = processor.apvts.getRawParameterValue ("micGain")->load();
    failures += ! expect (std::abs (changed - 20.0f) < 0.05f, "mic gain parameter accepts +20 dB");
    processor.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    const float restored = processor.apvts.getRawParameterValue ("micGain")->load();
    failures += ! expect (std::abs (restored) < 0.05f, "state restore returns mic gain to 0 dB");

    processor.releaseResources();

    if (failures == 0)
        std::cout << "TubePreampSmoke passed\n";

    return failures == 0 ? 0 : 1;
}
