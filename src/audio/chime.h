#pragma once
#include <cstdint>

namespace deck::chime {
// Amber / 琥珀. Two bars at 150 BPM. One step = one sixteenth note.
// MIDI channels 1 and 2 are hard-panned left and right, respectively.
struct Note {
    std::uint8_t start, length, key, velocity, channel;
};
inline constexpr unsigned stepMs = 100, soloSteps = 8, steps = 32;
inline constexpr Note score[]{
    // Call, then answer. The rests and releases never bleed across channels.
    {0, 6, 50, 46, 1}, {0, 3, 66, 88, 1}, {2, 3, 69, 79, 1}, {4, 4, 76, 92, 1},
    {8, 6, 57, 46, 2}, {8, 3, 64, 88, 2}, {10, 3, 69, 79, 2}, {12, 4, 73, 92, 2},
    // Gmaj7, A, Dadd9. Stagger the final voicing like a rolled chord.
    {16, 4, 55, 67, 1}, {16, 4, 71, 91, 2}, {18, 2, 66, 62, 1},
    {20, 4, 57, 65, 1}, {20, 3, 69, 84, 2}, {22, 2, 64, 65, 1},
    {24, 8, 50, 68, 1}, {24, 8, 74, 87, 2}, {25, 7, 69, 54, 1},
    {26, 6, 66, 53, 2}, {27, 5, 64, 37, 1},
};

} // namespace deck::chime
