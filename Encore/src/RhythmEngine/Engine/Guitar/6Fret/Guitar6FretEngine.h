#pragma once
#include "RhythmEngine/Engine/Guitar/GuitarEngine.h"

namespace Encore::RhythmEngine {
    class Guitar6FretEngine : public GuitarEngine {
        bool MaskMatch(const NoteEvent *itr, uint8_t mask) const override;
        bool MaskMatch(uint8_t mask1, uint8_t mask2) const override;
    public:
        Guitar6FretEngine(auto _chart, Player* _player)
            : GuitarEngine(_chart, _player) {
        };
        ~Guitar6FretEngine() override = default;
    };
}
