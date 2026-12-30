#include "Guitar6FretEngine.h"

// BIG TODO: this is literally just the 5 fret mask match, which is not correct for 6 fret at all but at least makes it
// playable.

bool Encore::RhythmEngine::Guitar6FretEngine::MaskMatch(const NoteEvent *itr, const uint8_t mask) const {
    uint8_t note = itr->lane;
    uint8_t maxMask = note << 1;
    if (std::has_single_bit(note))
        return (mask < maxMask) && (mask >= note);
    if (itr->type != 0) { // TODO: make hopo/tap chords anchor correctly
        if ((mask & ~note) < note) {
            return (mask & note) == note;
        }
    }
    return mask == note;
}

bool Encore::RhythmEngine::Guitar6FretEngine::MaskMatch(const uint8_t mask1, const uint8_t mask2) const {
    uint8_t maxMask = mask1 << 1;
    if (std::has_single_bit(mask1))
        return (mask2 < maxMask) && (mask2 >= mask1);
    return mask2 == mask1;
}