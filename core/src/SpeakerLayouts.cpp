#include "cs/SpeakerLayouts.h"

#include <algorithm>
#include <array>

namespace cs
{

const std::vector<Speaker>& speakersFor(SpeakerLayout layout)
{
    static const std::array<std::vector<Speaker>, size_t(SpeakerLayout::NumLayouts)> table = { {
        // Stereo ±30°
        { { "L", -30.0f }, { "R", 30.0f } },
        // 4.0 ±45°, ±135°
        { { "L", -45.0f }, { "R", 45.0f }, { "Ls", -135.0f }, { "Rs", 135.0f } },
        // 8.0 centro frontale, circolare in senso orario
        { { "1", 0.0f }, { "2", 45.0f }, { "3", 90.0f }, { "4", 135.0f },
          { "5", 180.0f }, { "6", -135.0f }, { "7", -90.0f }, { "8", -45.0f } },
        // 8.0 coppia frontale, a coppie L/R
        { { "1", -22.5f }, { "2", 22.5f }, { "3", -67.5f }, { "4", 67.5f },
          { "5", -112.5f }, { "6", 112.5f }, { "7", -157.5f }, { "8", 157.5f } },
        // 8.0 coppia frontale, circolare in senso orario a partire da L
        { { "1", -22.5f }, { "2", 22.5f }, { "3", 67.5f }, { "4", 112.5f },
          { "5", 157.5f }, { "6", -157.5f }, { "7", -112.5f }, { "8", -67.5f } },
        // 7.0 + centro posteriore (angoli proposti: C 0, L/R ±30, lati ±90, posteriori ±150, Cb 180)
        { { "L", -30.0f }, { "R", 30.0f }, { "C", 0.0f }, { "Lss", -90.0f },
          { "Rss", 90.0f }, { "Lrs", -150.0f }, { "Rrs", 150.0f }, { "Cb", 180.0f } },
    } };
    return table[size_t(layout)];
}

int numChannelsFor(SpeakerLayout layout)
{
    return int(speakersFor(layout).size());
}

SpeakerLayout layoutFromIndex(int index)
{
    return SpeakerLayout(std::clamp(index, 0, int(SpeakerLayout::NumLayouts) - 1));
}

} // namespace cs
