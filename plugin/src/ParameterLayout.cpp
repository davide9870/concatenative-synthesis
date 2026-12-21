#include "ParameterLayout.h"

#include "cs/Parameters.h"

namespace cs
{

namespace
{
// Versione degli ID per VST3/AU: va incrementata solo per parametri aggiunti in release successive.
constexpr int kParamVersion = 1;

juce::String toJuce(const std::string& s)
{
    return juce::String::fromUTF8(s.c_str());
}

juce::String unitSuffix(const ParamSpec& p)
{
    return p.unit.empty() ? juce::String() : " " + toJuce(p.unit);
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (const auto& p : allParams())
    {
        const juce::ParameterID pid { toJuce(p.id), kParamVersion };
        const auto name = toJuce(p.name);

        switch (p.type)
        {
            case ParamType::Float:
            {
                // Live: v = min + (max-min) * x^exponent  <=>  JUCE skew = 1 / exponent.
                juce::NormalisableRange<float> range { p.min, p.max, p.step, 1.0f / p.exponent };
                const auto suffix = unitSuffix(p);
                auto attrs = juce::AudioParameterFloatAttributes()
                                 .withLabel(toJuce(p.unit))
                                 .withAutomatable(p.automatable)
                                 .withStringFromValueFunction([suffix](float v, int) {
                                     const auto a = std::abs(v);
                                     const int decimals = a >= 100.0f ? 0 : (a >= 10.0f ? 1 : 2);
                                     return juce::String(v, decimals) + suffix;
                                 });
                layout.add(std::make_unique<juce::AudioParameterFloat>(pid, name, range, p.def, attrs));
                break;
            }
            case ParamType::Int:
            {
                auto attrs = juce::AudioParameterIntAttributes()
                                 .withLabel(toJuce(p.unit))
                                 .withAutomatable(p.automatable);
                layout.add(std::make_unique<juce::AudioParameterInt>(pid, name, int(p.min), int(p.max), int(p.def), attrs));
                break;
            }
            case ParamType::Bool:
            {
                auto attrs = juce::AudioParameterBoolAttributes().withAutomatable(p.automatable);
                layout.add(std::make_unique<juce::AudioParameterBool>(pid, name, p.def >= 0.5f, attrs));
                break;
            }
            case ParamType::Choice:
            {
                juce::StringArray items;
                for (const auto& c : p.choices)
                    items.add(toJuce(c));
                auto attrs = juce::AudioParameterChoiceAttributes().withAutomatable(p.automatable);
                layout.add(std::make_unique<juce::AudioParameterChoice>(pid, name, items, int(p.def), attrs));
                break;
            }
        }
    }
    return layout;
}

} // namespace cs
