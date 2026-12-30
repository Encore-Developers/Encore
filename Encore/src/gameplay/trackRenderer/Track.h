//
// Created by maria on 14/01/2026.
//

#ifndef ENCORE_BASETRACK_H
#define ENCORE_BASETRACK_H
#include "TrackSlot.h"
#include "raylib.h"
#include "events/Event.h"
#include "gameplay/enctime.h"
#include "particles/ParticleSystem.h"
#include "users/player.h"

namespace Encore {
    class TrackSlot;
    class ParticleSystem;

    struct TrackUniformBuffer {
        float trackLength;
        float fadeSize;
        float curveFac;
        float offset;
        float scale;
    };

    class Track : public EventSink {
    public:
        void DrawTrackDebugWindow();
        void DrawCountdown();
        void Draw();
        void Load();
        void DrawNotes();
        void DrawSmashers();
        void DrawBeatlines();
        void DrawReplayDebug();
        void DrawSurface();
        void DrawOverdriveMeter();
        void DrawSolo();
        void DrawUnisons();
        void DrawSoloUI();
        void DrawUsername();
        void DrawOffsetWindow();
        void DrawMultiplier();

        void DrawTrackNotifications();
        void DrawCombo();
        void DrawJudgement();
        TrackSlot **GetSlotsForNote(RhythmEngine::NoteEvent& note) const;
        TrackSlot **GetSlotsForLane(uint8_t lane, bool forceMask = false) const;

        void UpdateControllerLED();

        virtual void HandleEvent(Event *);

        void ProcessAnimation();

        void AddSlot(TrackSlot* slot);
        void Configure5Lane();
        void Configure6Lane();
        void Configure5LaneKickOpen();
        void Configure5LaneGemOpen();
        void Configure4Lane();
        void ConfigureDrums();
        void Configure5LaneDrums();
        void ConfigurePSDrums();
        void ConfigureFuckYoyDrums();
        void ConfigureDrumsGemKick();
        float GetNotePos3D(double noteTime);
        float GetViewEndTime() const;
        float GetZPerSecond() const;

        void FitToColumn(float left, float right, Camera& camera);

        unsigned char BeatToCharViaTickThing(
            int tick,
            int MinBrightness,
            int MaxBrightness,
            int QuarterNoteLength
        );
        Vector2 MultiplierUVCalculation();
        ProfileManager::ColorProfileType ColorProfileType = ProfileManager::PLASTIC;
        double currentTime = 0.0f;
        float NoteSpeed = 1;
        float BaseLength = 20;
        float Length = 20;
        float FadeSize = 3;
        float CurveFac = 50;
        float Offset = 0;
        float Scale = 1;
        float MaxScale = 1;
        float NoteHeight = 1;
        float IntroTimer = 1;
        float KickTimer = 0;
        float KickSpeedMult = 5;
        float SpotlightTimer = 0;
        float OverdriveTimer = 0;
        float JudgementTimer = 0;
        float HealthChangeTimer = 0;
        double AnimHealth = 0.0;
        float TimeFull = 100.0f;
        float HealthFade = 0.0f;
        int JudgementType = 0;
        float LastHitOffset = 0;
        // The column of the screen that this track can occupy. Used for multiplayer positioning.
        float ColumnLeft = -1;
        float ColumnRight = 1;
        bool ColumnFitting = true;
        TrackNotificationEvent* Notification = nullptr;
        Camera3D AnimCamera;
        Camera3D BaseCamera;
        bool TrackDebugToggled = false;

        Particle* multiplierFlash = nullptr;
        unsigned int flashID;

        Particle* odSides = nullptr;
        unsigned int odSidesID;
        std::unique_ptr<ParticleSystem> particleSystem;

        ThreadPool joystickLEDThread = {1};
        double lastLEDUpdateTime = 0.0;

        unsigned int trackUBO = -1;

        Track(Player &player_)
            : player(player_), engine(player.engine), beatlineTracker(engine->tempoMap->GetBeatlineTracker()) {
        };
        ~Track();
        Player& player;
        std::shared_ptr <RhythmEngine::BaseEngine> engine = nullptr;
        std::deque<ControllerEvent> recordedInputs;
    protected:

        std::vector<std::unique_ptr<TrackSlot>> slots;
        RhythmEngine::BeatlineTracker beatlineTracker;
    };
}

#endif //ENCORE_BASETRACK_H