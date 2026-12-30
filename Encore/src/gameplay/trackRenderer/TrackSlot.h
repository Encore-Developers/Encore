
#ifndef ENCORE_TRACKSLOT_H
#define ENCORE_TRACKSLOT_H

#include "raylib.h"
#include "RhythmEngine/events/EncEvents/EncChartEvents.h"
#include "users/ColorProfile.h"

namespace Encore {
    class Track;

    class TrackSlot {
    public:
        virtual ~TrackSlot() = default;
        float yPos = 0;
        float xPos;
        float width;
        float length;
        ColorSlot colorSlot;
        Track *track;
        size_t index = 0;

        double sustainShift = 0.0f;
        float overhitTimer = 0.0;
        bool openHitAnim = false;
        TrackSlot* parentSlot = nullptr;

        virtual void DrawNote(RhythmEngine::NoteEvent *note, bool missed) = 0;
        virtual void DrawSustainTail(double startTime, double endTime, Color color, float whammy, bool active) = 0;
        virtual void DrawSmasher(bool held) = 0;
        virtual void AnimateHit(bool perfect, Color color) = 0;
        virtual void AnimateOverhit() {}

        TrackSlot(Track *track, float xPos, float width, ColorSlot colorSlot) : xPos(xPos), width(width), length(1), colorSlot(colorSlot), track(track) {};
        TrackSlot(Track *track, float xPos, float width, float length, ColorSlot colorSlot, TrackSlot* parent = nullptr) : xPos(xPos), width(width), length(length), colorSlot(colorSlot), track(track), parentSlot(parent) {};
    };

    struct Segment {
        struct {
            Vector3 l;
            Vector3 r;
        } front;
        struct {
            Vector3 l;
            Vector3 r;
        } back;
    };

    void DrawSegment(Segment segment, Color color, float frontAlpha = 1, float backAlpha = 1);
} // Encore

#endif // ENCORE_TRACKSLOT_H
