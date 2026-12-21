#include "ui/UiFormat.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace cs::ui
{

namespace
{
std::string fixed(double v, int decimals)
{
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.*f", decimals, v);
    std::string s = buf;
    if (s == "-0" || s == "-0.0" || s == "-0.00")
        s.erase(0, 1);
    return s;
}

std::string withSuffix(std::string s, const std::string& unit, bool withUnit)
{
    if (withUnit && !unit.empty())
        s += " " + unit;
    return s;
}

bool startsWith(const std::string& s, const char* prefix)
{
    return s.rfind(prefix, 0) == 0;
}
} // namespace

std::string threeDigits(double v)
{
    const double a = std::abs(v);
    // Arrotonda prima di scegliere i decimali (9.996 -> "10.0", non "10.00").
    if (std::round(a * 100.0) / 100.0 < 10.0)
        return fixed(v, 2);
    if (std::round(a * 10.0) / 10.0 < 100.0)
        return fixed(v, 1);
    return fixed(v, 0);
}

std::string formatValue(const ParamSpec& spec, float value, bool withUnit)
{
    switch (spec.type)
    {
        case ParamType::Bool:
            return value >= 0.5f ? "On" : "Off";
        case ParamType::Choice: {
            const int i = int(std::lround(value));
            if (i >= 0 && i < int(spec.choices.size()))
                return spec.choices[size_t(i)];
            return {};
        }
        case ParamType::Int:
            return withSuffix(std::to_string(int(std::lround(value))), spec.unit, withUnit);
        case ParamType::Float:
            break;
    }

    // Pan delle voci: C al centro, L/R con la percentuale del lato (come i pan di Live).
    if (startsWith(spec.id, "VoicePan"))
    {
        const int pct = int(std::lround(std::abs(value) * 50.0f));
        if (pct == 0)
            return "C";
        return (value < 0.0f ? "L" : "R") + std::to_string(pct);
    }

    const std::string& u = spec.unit;
    if (u == "dB")
        return withSuffix(fixed(value, 1), u, withUnit);
    if (u == "st")
        return withSuffix(fixed(value, 2), u, withUnit);
    if (u == "Hz")
    {
        if (std::abs(value) >= 1000.0f)
            return withSuffix(threeDigits(value / 1000.0), "kHz", withUnit);
        return withSuffix(threeDigits(value), u, withUnit);
    }
    if (u == "ms")
    {
        if (std::abs(value) >= 1000.0f)
            return withSuffix(threeDigits(value / 1000.0), "s", withUnit);
        return withSuffix(threeDigits(value), u, withUnit);
    }
    if (u == "%")
        return withSuffix(threeDigits(value), u, withUnit);
    if (u.empty())
        return spec.max - spec.min > 2.0f ? threeDigits(value) : fixed(value, 2); // Width 0–100: "66.7"
    return withSuffix(threeDigits(value), u, withUnit);
}

std::optional<float> parseValue(const ParamSpec& spec, const std::string& text)
{
    std::string t;
    for (char c : text)
        if (!std::isspace(static_cast<unsigned char>(c)))
            t += char(std::tolower(static_cast<unsigned char>(c)));
    if (t.empty())
        return std::nullopt;

    if (spec.type == ParamType::Choice || spec.type == ParamType::Bool)
    {
        for (size_t i = 0; i < spec.choices.size(); ++i)
        {
            std::string c;
            for (char ch : spec.choices[i])
                if (!std::isspace(static_cast<unsigned char>(ch)))
                    c += char(std::tolower(static_cast<unsigned char>(ch)));
            if (c == t)
                return float(i);
        }
    }

    if (startsWith(spec.id, "VoicePan"))
    {
        if (t == "c")
            return 0.0f;
        if (t[0] == 'l' || t[0] == 'r')
        {
            const float pct = float(std::atof(t.c_str() + 1));
            return (t[0] == 'l' ? -1.0f : 1.0f) * std::min(pct, 50.0f) / 50.0f;
        }
    }

    const char* begin = t.c_str();
    char* end = nullptr;
    double v = std::strtod(begin, &end);
    if (end == begin)
        return std::nullopt;
    const std::string rest(end);
    if (startsWith(rest, "k"))
        v *= 1000.0; // 1.2k, 1.2khz
    else if (spec.unit == "ms" && rest == "s")
        v *= 1000.0; // 1.5 s
    return float(v);
}

} // namespace cs::ui
