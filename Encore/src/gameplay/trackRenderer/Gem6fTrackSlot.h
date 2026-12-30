#pragma once

#include "TrackSlot.h"
#include "particles/ParticleSystem.h"

namespace Encore {

    class Gem6fTrackSlot : public TrackSlot {
    public:
        Gem6fTrackSlot(Track *track, float xPos, float width, float length, ColorSlot colorSlot, TrackSlot* parent = nullptr) : TrackSlot(track, xPos, width, length, colorSlot, parent) {};
        Gem6fTrackSlot(Track *track, float xPos, float width, ColorSlot colorSlot) : TrackSlot(track, xPos, width, 1, colorSlot) {};

        float animTimer = 1;
        Particle* hitFlare = nullptr;
        Particle* shockwaveParticle;
        unsigned int hitFlareId;
        unsigned int shockwaveId;

        virtual void DrawNote(RhythmEngine::NoteEvent *note, bool missed);
        virtual void DrawSustainTail(double startTime, double endTime, Color color, float whammy, bool active);
        virtual void DrawSmasher(bool held);
        virtual void AnimateHit(bool perfect, Color color);
        virtual void AnimateOverhit();
    };

} // Encore