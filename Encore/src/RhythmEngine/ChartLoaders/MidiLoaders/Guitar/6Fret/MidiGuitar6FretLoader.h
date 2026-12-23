#pragma once

#include "../../BaseLoader.h"
#include "RhythmEngine/ChartLoaders/MidiLoaders/Guitar/MidiGuitarLoader.h"

#include <queue>

namespace Encore::RhythmEngine {
    class MidiGuitar6FretLoader final : public MidiGuitarLoader {
    public:
        [[nodiscard]] int GetEventLane(int diff, const smf::MidiEvent &event) override {
            auto lane = event[1] - Guitar6fMinMaxDiff[diff].first;
            if (lane >= 4) {
                lane -= 3;
            } else if (lane != 0) {
                lane += 3;
            }
            return lane;
        }
        MidiGuitar6FretLoader(ChartLoadContext ctx, int thresh_, smf::MidiFile* midiFile_)
            : MidiGuitarLoader(ctx, thresh_, midiFile_)  {
        }
    };
}