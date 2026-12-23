//
// Created by maria on 14/01/2026.
//

#include "Track.h"

#include "Gem6fTrackSlot.h"
#include "GemTrackSlot.h"
#include "external/glad.h"
#include "GemTrackSlot.h"
#include "assets.h"
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "gameplay/enctime.h"
#include "KickTrackSlot.h"
#include "OpenTrackSlot.h"
#include "debug/EncoreDebug.h"
#include "easing/easing.h"
#include "events/Event.h"
#include "menus/util/TextDisplay.h"
#include "RhythmEngine/Replay.h"
#include "menus/util/locale/Locale.h"
#include "song/song.h"
#include "tracy/Tracy.hpp"
#include "users/playerManager.h"

void Encore::Track::DrawCountdown() { 
    ZoneScopedN("Countdown")
    double time = currentTime;
    auto start = engine->LastNoteTime();
    auto end = engine->NextNoteTime();
    double timeTillNote = double(end - start);

    if (timeTillNote < 5)
        return;
    if (start >= time)
        return;
    double cdSec = end - time;
    Vector3 worldSpace = { 0, 0, 8 };
    Vector2 screenPos = GetWorldToScreen(
        worldSpace,
        AnimCamera);
    screenPos.x += Offset * GetRenderWidth() * 0.5;
    float SoloPercentHeight = GetRenderHeight() * 0.075f;
    TextDisplay countdown;
    countdown.Size(SoloPercentHeight)
             .Pos({ screenPos.x, screenPos.y - (SoloPercentHeight / 2) })
             .Align(CENTER)
             .Fnt(ASSET(redHatMono));
    int MeasuresRemaining = 0;
    for (size_t i = beatlineTracker.currentBeatline; i < beatlineTracker.GetBeatlineCount(); i
         ++) {
        if (beatlineTracker.GetBeatline(i).type != RhythmEngine::Measure)
            continue;
        MeasuresRemaining++;
        if (beatlineTracker.GetBeatline(i).tick >= end) { break; }
    }
    // if (MeasuresRemaining > 2) {
        unsigned char alpha = 255;

        float scale = (GetRenderHeight() / 1080.0f) * 0.3;
        if ((time - start) < 1) {
            alpha = alpha * (time - start);
        }
        if (cdSec < 1) {
            alpha = float(alpha) * (cdSec * 2);
            scale *= cdSec;
            if (cdSec < 0.5)
                alpha = 0;

        }
        auto ease = getEasingFunction(EaseInQuad);
        float progress = cdSec / timeTillNote > 1.0f ? 1.0f : cdSec / timeTillNote;
        double beatDelta = engine->tempoMap->GetBeatDelta(currentTime);
        float fac = 1 - beatDelta > 1.0f ? 1.0f : 1 - beatDelta;
        Color bgC = ColorBrightness(player.AccentColor, -0.75);
        float animScale = scale + ((scale * ease(fac)) / 8);
        DrawCircleV(screenPos,
                    scale * 200.1f,
                    {bgC.r, bgC.g, bgC.b, (unsigned char)(double(alpha) * 0.75f)});
        DrawRing(screenPos,
                 scale * 200.0f,
                 animScale * 250.0f,
                 -90,
                 360 - 90,
                 64,
                 { 255, 255, 255, (unsigned char)(alpha / 3) });
        DrawRing(screenPos,
                 scale * 200.0f,
                 animScale * 250.0f,
                 -90,
                 360 * progress - 90,
                 64,
                 { 255, 255, 255, alpha });

        countdown.Col(119, 183, 255, alpha).DrawText(std::to_string(MeasuresRemaining));
        return;
    // }

    // unsigned char alpha = 255;
    if (cdSec < 1) {
        alpha = float(alpha) * (cdSec * 2);
        if (cdSec < 0.5)
            alpha = 0;
    }
    float size = GetRenderHeight() * 0.05f;
    countdown.Size(size).Fnt(ASSET(josefinSansBold)).Pos(
        { screenPos.x, screenPos.y - (size / 2) });
    float width = countdown.lTextWidth("gameplay.countdownEnd");
    Rectangle bg{ screenPos.x - ((width * 1.1f) / 2), screenPos.y - (size * 0.7f),
                  (width * 1.1f), (size * 1.3f) };
    DrawRectangleLinesEx({ bg.x - 3, bg.y - 3, bg.width + 6, bg.height + 6 },
                         6.0f,
                         { 255, 255, 255, alpha });
    DrawRectangleRec(bg, { 0, 0, 0, alpha });
    countdown.Col(255, 255, 255, alpha).lDrawText("gameplay.countdownEnd");
}

void Encore::Track::Draw() {
    ZoneScopedN("Track Draw")
    // make a copy of BaseCamera to set AnimCamera to for calculations
    // please use this
    // if (ThePlayerManager.PlayersActive > 2) {
    //    BaseCamera.target.x = Offset * 3;
    //    BaseCamera.position.x = Offset * 2;
    // }

    UpdateControllerLED();

    currentTime = TheSongTime.GetElapsedTime();
    beatlineTracker.Advance(currentTime);

    {
        ZoneScopedN("Track Animation/Position Proc")
        if (ColumnFitting) {
            FitToColumn(ColumnLeft, ColumnRight, BaseCamera);
        }

        NoteSpeed = player.NoteSpeed;
        // TODO: should probably find a better way to do this
        Length = BaseLength * player.HighwayLength;

        ProcessAnimation();
        if (ThePlayerManager.PlayersActive > 2 && ColumnFitting) {
            AnimCamera.target.x = Offset * 3;
            AnimCamera.position.x = Offset * 2;
            AnimCamera.position.y += (1 - Scale) * 6;
            AnimCamera.target.y -= (1 - Scale) * 6;
        }
        if (ColumnFitting) {
            FitToColumn(ColumnLeft, ColumnRight, AnimCamera);
        }

        BeginMode3D(AnimCamera);
    }
    {
        ZoneScopedN("Track Shader Uniforms")
        TrackUniformBuffer buf {
            Length,
            FadeSize,
            CurveFac,
            Offset,
            Scale
        };
        glBindBuffer(GL_UNIFORM_BUFFER, trackUBO);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(TrackUniformBuffer), &buf);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
        glBindBufferBase(GL_UNIFORM_BUFFER, 2, trackUBO);
    }

    {
        ZoneScopedN("Track Surface")
        BeginShaderMode(ASSET(trackCurveShader));
        rlDisableDepthTest();
        DrawSurface();
        BeginBlendMode(BLEND_ADDITIVE);
        DrawUnisons();
        DrawSolo();
        EndBlendMode();
        DrawBeatlines();
        EndShaderMode();
        EndMode3D();
    }
    {
        ZoneScopedN("Track Notes + Smashers")
        BeginMode3D(AnimCamera);
        BeginShaderMode(ASSET(trackCurveShader));
        DrawSmashers();

        DrawReplayDebug();

        rlDisableDepthTest();
        DrawNotes();

        EndShaderMode();
        EndMode3D();
    }
    {
        Vector2 bottomPos = { GetRenderWidth() / 2.0f + Offset * GetRenderWidth() / 2.0f,
                              (float)GetRenderHeight() };
        Camera2D cam = { bottomPos, bottomPos, 0, Scale };
        BeginMode2D(cam);
        ZoneScopedN("Track UI")
        DrawJudgement();
        DrawCombo();
        if (EncoreDebug::showGameplayHud) {
            if (TheGameSettings.ShowCalibrationInfo) {
                DrawOffsetWindow();
            } else {
                DrawTrackNotifications();
                DrawSoloUI();
            }
            DrawUsername();
        }
        DrawCountdown();
        EndMode2D();

        BeginMode3D(AnimCamera);
        BeginShaderMode(ASSET(trackCurveShader));
        rlDisableDepthTest();

        // {
        //     double pp = player.engine->stats->Accuracy / double(player.engine->noteCount);
        //     double end = BaseLength - FadeSize;
        //     auto easeOutQuad = getEasingFunction(EaseInCirc);
        //     auto mapVal = [easeOutQuad, end](double val) {
        //         return float(Remap(easeOutQuad(val), 0, 1, -2, end));
        //     };
        //     // double perfectpace = player.engine->stats->AttemptedNotes / double(player.engine->noteCount);
        //     // DrawModel(ASSET(pacerBlade), {-3.2f, 0, float(BaseLength * perfectpace)}, 1.0, MAGENTA);
        //
        //     // this should be replaced by the pacer type of player's choosing
        //     for (auto grade = Grades.rbegin(); grade != Grades.rend(); ++grade) {
        //
        //         double pace = (player.engine->stats->AttemptedNotes * grade->range.bottom) / double(player.engine->noteCount);
        //         // if (pace < pp) continue;
        //         DrawModel(ASSET(pacerBlade), {-3.125f, 0, mapVal(pace)}, 1.0, grade->color);
        //         // break;
        //     }
        //
        //     DrawModel(ASSET(pacerBlade), {-2.625f, 0, mapVal(pp)}, 1.0, WHITE);
        //     for (auto grade : Grades) {
        //         double pos = grade.range.bottom;
        //         DrawCubeV({-3.125f, 0, mapVal(pos)}, {1,0.0125f, 0.0125f}, grade.color);
        //     }
        // }
        DrawOverdriveMeter();
        particleSystem->Render();
        DrawMultiplier();
        EndShaderMode();
        EndMode3D();
    }
    // Makes sure all of the track is drawn with the correct bindings
    rlDrawRenderBatchActive();
}


void Encore::Track::Load() {
    BaseCamera = {
        { 0, 6.8f, -13.0f },
        { 0.0f, 0.0f, 15.0f },
        { 0.0f, 1.0f, 0.0f },
        40.0f,
    };
    AnimCamera = BaseCamera;
    engine->AddSink(this);
    particleSystem = std::unique_ptr<ParticleSystem>(new ParticleSystem);
    particleSystem->track = this;
    glGenBuffers(1, &trackUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, trackUBO);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(TrackUniformBuffer), nullptr, GL_STATIC_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void Encore::Track::DrawSurface() {
    ZoneScoped;
    auto ease = getEasingFunction(EaseInOutQuad);
    float time = GetNotePos3D(0) / 22.5;
    SetShaderValue(ASSET(highwayScrollShader),
                   ASSET(highwayScrollShader).GetUniformLoc("time"),
                   &time,
                   SHADER_UNIFORM_FLOAT);

    ASSET(trackSurface).Fetch().materials[0].maps[0].texture = ASSET(highwayTexture);
    auto accentColor = player.AccentColor;
    //accentColor.a /= 1.2;
    DrawModelEx(ASSET(trackSurface),
                { 0 },
                { 0 },
                0,
                { 1, 1, 1 },
                ColorBrightness(accentColor, -0.25));

    OverdriveTimer = Lerp(OverdriveTimer,
                          (int)engine->OverdriveActive,
                          GetFrameTime() * 8);
    if (OverdriveTimer > 0.01) {
        ASSET(trackSurface).Fetch().materials[0].maps[0].texture = ASSET(overdriveTex);
        DrawModelEx(ASSET(trackSurface),
                    { 0 },
                    { 0 },
                    0,
                    { 1, 1, 1 },
                    ColorAlpha(GOLD, ease(OverdriveTimer)));
    }

    SpotlightTimer = Lerp(SpotlightTimer,
                          (int)(engine->stats->ComboToMultiplier(engine->stats->Combo) >= (
                              engine->stats->ep.mult.max)),
                          GetFrameTime() * 3);
    if (SpotlightTimer > 0.01) {
        ASSET(trackSurface).Fetch().materials[0].maps[0].texture = ASSET(spotlightTex);
        DrawModelEx(ASSET(trackSurface),
                    { 0 },
                    { 0 },
                    0,
                    { 1, 1, 1 },
                    ColorAlpha(accentColor, ease(SpotlightTimer)));
    }

    Color railColor = WHITE;
    float health = engine->stats->Health;
    if (health < 0.33f) {
        float fac = 1 - health;
        float strength = getEasingFunction(EaseInSine)((fac * fac) - (health + 0.33));
        double beatDelta = engine->tempoMap->GetBeatDelta(currentTime);
        railColor = ColorBrightness(RED,
                                    (beatDelta * -strength) + 0.33f);
        Color failingColor = ColorBrightness(
            ColorAlpha(RED, (1 - beatDelta * 0.25) * strength),
            -(beatDelta * strength));
        ASSET(trackSurface).Fetch().materials[0].maps[0].texture = ASSET(overdriveTex);
        DrawModelEx(ASSET(trackSurface), { 0 }, { 0 }, 0, { 1, 1, 1 }, failingColor);
    };
    DrawModelEx(ASSET(rails), { 0 }, { 0 }, 0, { 1, 1, 1 }, railColor);
    // static std::vector<Vector3> points;
    // points.clear();
    // for (int i = 0; i <= 10; i++) {
    //    auto x = Remap(i, 0, 10, -2.5, 2.5);
    //    points.push_back({x, 0, -15});
    //    points.push_back({x, 0, Length});
    // }
    // DrawTriangleStrip3D(points.data(), points.size(), {0, 0, 0, 160});
}

void Encore::Track::DrawOverdriveMeter() {
    ZoneScoped;
    float Percentage = 1 - engine->tempoMap->GetBeatDelta(currentTime);
    Color OverdriveBarColor = ColorBrightness(GOLD, Percentage);

    // DrawTriangleStrip3D(points.data(), points.size(), OverdriveBarColor);
    ASSET(overdriveShader).SetUniform("FillColor", OverdriveBarColor);
    ASSET(overdriveShader).SetUniform("FillPct",
                                      1.0f - engine->GetOverdriveFillAtTime(currentTime));
    ASSET(overdriveShader).SetUniform("BaseColor",
                                      ColorBrightness(player.AccentColor, 0.75));

    if (AnimHealth > engine->stats->Health) {
        ASSET(healthMeterShader).SetUniform("MainColor", GREEN);
        ASSET(healthMeterShader).SetUniform("ResidualColor", RED);
        ASSET(healthMeterShader).SetUniform("FillPct", engine->stats->Health);
        ASSET(healthMeterShader).SetUniform("FillResidualPct", AnimHealth);
    } else {
        ASSET(healthMeterShader).SetUniform("MainColor", GREEN);
        ASSET(healthMeterShader).SetUniform("ResidualColor",
                                            ColorLerp(GREEN, WHITE, 0.95));
        ASSET(healthMeterShader).SetUniform("FillPct", AnimHealth);
        ASSET(healthMeterShader).SetUniform("FillResidualPct",
                                            engine->stats->Health);
    }

    if (engine->stats->Failed) {
        ASSET(healthMeterShader).SetUniform("MainColor", GRAY);
        ASSET(healthMeterShader).SetUniform("ResidualColor", DARKGRAY);
    }

    float SolidPct = Clamp(Remap(AnimHealth, 0.2, 0.5, 0.22, 0.11), 0.11, 0.22);
    float GlowBottomPct = Clamp(Remap(AnimHealth, 0.2, 0.5, 0.8, 0.5), 0.5, 0.8);
    ASSET(healthMeterShader).SetUniform("SolidPct",
                                        SolidPct + HealthChangeTimer * HealthChangeTimer *
                                        0.1);
    ASSET(healthMeterShader).SetUniform("GlowBottomPct",
                                        GlowBottomPct + HealthChangeTimer *
                                        HealthChangeTimer * 0.1);
    ASSET(healthMeterShader).SetUniform("GlowIntensity", 0.7);
    ASSET(healthMeterShader).SetUniform("Fade", HealthFade);

    DrawModelEx(ASSET(healthMeter),
                { 0, -0.1, -0.85 },
                { 1, 0, 0 },
                60,
                { 0.95, 0.8, 0.95 },
                WHITE);

    DrawModelEx(ASSET(overdriveMeter),
                { 0, -0.1, -0.85 },
                { 1, 0, 0 },
                60,
                { 0.95, 0.8, 0.95 },
                player.AccentColor);

    return;

    BeginShaderMode(ASSET(sdfShader));
    rlPushMatrix();
    rlTranslatef(0, 0.5, -0);
    rlRotatef(-90, -1, 0, 0);
    rlRotatef(180, 0, 0, 1);

    std::string multString = TextFormat("%ix", engine->Multiplier);
    Vector2 size = MeasureTextEx(ASSET(JetBrainsMono), multString.c_str(), 0.8, 0);
    DrawCircleSector({ 0, 0 }, 0.5, 0, 360, 32, BLACK);
    DrawTextEx(ASSET(JetBrainsMono),
               multString.c_str(),
               { -size.x / 2, -size.y / 2 },
               0.8,
               0,
               WHITE);
    rlPopMatrix();
    BeginShaderMode(ASSET(trackCurveShader));
}

void Encore::Track::DrawSolo() {
    for (auto solo : engine->chart->solos) {
        float midPos = GetNotePos3D((solo.start.sec + solo.end.sec) / 2);
        float soloLength = solo.secLen();
        DrawCube({ 2.55, 0, midPos },
                 0.1,
                 0.1,
                 soloLength * GetZPerSecond(),
                 { BLUE.r, BLUE.g, BLUE.b, 128 });
        DrawCube({ -2.55, 0, midPos },
                 0.1,
                 0.1,
                 soloLength * GetZPerSecond(),
                 { BLUE.r, BLUE.g, BLUE.b, 128 });
    }
}
void Encore::Track::DrawUnisons() {
    for (auto &od : engine->chart->overdrive) {
        if (!od.unison) continue;

        double startPos = GetNotePos3D(od.start.sec);
        double endPos = GetNotePos3D(od.end.sec);
        double w = 0.5;
        double right = 2.5;
        double left = -2.5;
        rlSetBlendMode(RL_BLEND_ADDITIVE);
        rlDisableDepthTest();
        rlBegin(RL_QUADS);

        // middle
        rlColor4ub(GOLD.r, GOLD.g, GOLD.b, 0); // sets vertex color
        rlVertex3f(right - w, 0.03, startPos); // places vertex
        rlVertex3f(right - w, 0.03, endPos);
        rlColor4ub(GOLD.r, GOLD.g, GOLD.b, 128);
        rlVertex3f(right, 0.03, endPos);
        rlVertex3f(right, 0.03, startPos);
        // since thats all four it stops???? i guess because rlBegin(RL_QUADS) is being used
        // i fucking hate implicit behaviours FUCK implicit behaviours

        rlVertex3f(left, 0.03, startPos);
        rlVertex3f(left, 0.03, endPos);
        rlColor4ub(GOLD.r, GOLD.g, GOLD.b, 0);
        rlVertex3f(left + w , 0.03, endPos);
        rlVertex3f(left + w, 0.03, startPos);

        // end
        rlVertex3f(right - w, 0.03, endPos);
        rlVertex3f(right - w, 0.03, endPos + (w * 5));
        rlVertex3f(right, 0.03, endPos + (w * 5));
        rlColor4ub(GOLD.r, GOLD.g, GOLD.b, 128);
        rlVertex3f(right, 0.03, endPos);

        rlVertex3f(left, 0.03, endPos);
        rlColor4ub(GOLD.r, GOLD.g, GOLD.b, 0);
        rlVertex3f(left, 0.03, endPos + (w * 5));
        rlVertex3f(left, 0.03, endPos + (w * 5));
        rlVertex3f(left + w, 0.03, endPos);

        rlEnd();
        rlSetBlendMode(RL_BLEND_ALPHA);
        rlEnableDepthTest();
        //
        // float midPos = GetNotePos3D((od.start.sec + od.end.sec) / 2);
        // float soloLength = od.secLen();
        // DrawCube({ 2.55, 0, midPos },
        //          0.1,
        //          0.1,
        //          soloLength * GetZPerSecond(),
        //          { GOLD.r, GOLD.g, GOLD.b, 128 });
        // DrawCube({ -2.55, 0, midPos },
        //          0.1,
        //          0.1,
        //          soloLength * GetZPerSecond(),
        //          { GOLD.r, GOLD.g, GOLD.b, 128 });
    }
}

void Encore::Track::DrawSoloUI() {
    if (engine->chart->solos.empty())
        return;

    RhythmEngine::solo *curSolo = &engine->chart->solos.at(
        engine->chart->solos.CurrentEvent);
    if (currentTime > curSolo->start.sec && currentTime
        < curSolo->end.sec) {
        Vector3 worldSpace = { 0, 2.5, BaseLength + 5 };
        Vector2 screenPos = GetWorldToScreen(
            worldSpace,
            AnimCamera);
        screenPos.x += Offset * GetRenderWidth() * 0.5;
        float SoloPercentHeight = GetRenderHeight() * 0.05f;
        Text::DrawText(ASSET(redHatMono),
                       TextFormat("%01i%%",
                                  int((float(curSolo->NotesHit) / float(
                                      curSolo->NoteCount)) * 100.0f)),
                       screenPos,
                       SoloPercentHeight,
                       { 119, 183, 255, 255 },
                       CENTER);
        Text::DrawText(ASSET(redHatMono),
                       TextFormat("%01i/%01i",
                                  curSolo->NotesHit,
                                  curSolo->NoteCount),
                       { screenPos.x, screenPos.y + SoloPercentHeight },
                       GetRenderHeight() * 0.025f,
                       WHITE,
                       CENTER);
    }
}

void Encore::Track::DrawUsername() {
    Vector3 worldPos = { 0, 0, -2.0 };
    Vector2 screenPos = GetWorldToScreen(worldPos, AnimCamera);

    auto easeIn = getEasingFunction(EaseInQuint);
    unsigned char alpha = (easeIn(1 - IntroTimer) * 255.0);
    if (IntroTimer >= 1) {
        alpha = 0;
    }
    Color color = WHITE;
    std::string NameText = player.Name;
    if (engine->stats->Bot) {
        color = SKYBLUE;
        NameText += " " + LOCALISE("gameplay.autoplay").toString();
    }
    if (player.PlaybackReplay) {
        color = GREEN;
        NameText += " " + LOCALISE("gameplay.replay").toString();
    }
    if (player.BrutalMode) {
        color = RED;
    }
    screenPos.x += Offset * GetRenderWidth() * 0.5;
    screenPos.y = GetRenderHeight() - GetRenderHeight() * 0.045;
    float FontSize = GetRenderHeight() * 0.035;
    float width = MeasureTextEx(ASSET(rubik), NameText.c_str(), FontSize, 0).x + FontSize;
    float left = screenPos.x - (width / 2);
    Rectangle icon = { left, screenPos.y, FontSize, FontSize };
    auto iconA = engine->part->GetIcon();
    DrawTexturePro(iconA->Fetch(),
                   { 0, 0, float(iconA->width), float(iconA->height) },
                   icon,
                   { 0, 0 },
                   0,
                   { 255, 255, 255, alpha });
    left += FontSize;
    Text::DrawText(ASSET(rubik),
                   NameText,
                   { left, screenPos.y },
                   FontSize,
                   { color.r, color.g, color.b, alpha },
                   LEFT);
}

Vector2 Encore::Track::MultiplierUVCalculation() {
    Vector2 curPos = { 0, 0 };
    auto stats = engine->stats;
    int mult = stats->Combo / stats->ep.mult.notesPerMult;
    mult = Clamp(mult, 0, stats->ep.mult.max - 1);

    curPos.x = mult * 0.25f;
    if (curPos.x >= 1) {
        curPos.x -= 1;
        curPos.y += 0.25;
    }
    if (engine->OverdriveActive) {
        curPos.y += 0.5;
    }
    return curPos;
}

void Encore::Track::DrawOffsetWindow() {
    Vector3 NotificationPoint = { 0, 0, (BaseLength + 5) * player.HighwayLength };
    Vector2 ScreenPos = GetWorldToScreen(
        NotificationPoint,
        AnimCamera);
    float FontPct = 0.0225f;
    float FontSize = GetRenderHeight() * FontPct;

    TextDisplay calib;
    try {
        double avgOffset = engine->stats->TotalOffset / engine->stats->
            NotesHit * 1000;
        double lastOffset = LastHitOffset * 1000;
        calib.Fnt(ASSET(JetBrainsMono)).Pos(ScreenPos.x, ScreenPos.y - FontSize)
             .Align(CENTER).Size(FontSize)
             .lDrawText(LOCALISE_FMT("gameplay.avgOffset", avgOffset))
             .AddY(FontSize).DrawText(LOCALISE_FMT("gameplay.lastOffset", lastOffset));
    } catch (const std::exception &e) {
        std::cout << e.what() << std::endl;
    }
}

void Encore::Track::DrawMultiplier() {
    ZoneScoped;
    Vector3 position = { 0, -0.1, -1.25 };
    Vector3 scale = { 1.1, 1.1, 1.1 };
    Color indColor = engine->stats->Bot
        ? SKYBLUE
        : ColorBrightness(player.AccentColor, -0.3);
    ASSET(indicatorRingShader).SetUniform("BaseColor",
                                          indColor);
    ASSET(indicatorRingShader).SetUniform("FCColor", GOLD);
    ASSET(indicatorRingShader).SetUniform("time", GetTime());
    ASSET(multiplierFillShader).SetUniform("BaseColor",
                                           ColorBrightness(player.AccentColor, -0.85));

    Color fillColor;
    if (engine->stats->ComboToMultiplier(engine->stats->Combo) == engine->stats->ep.mult.max) {
        fillColor = SKYBLUE;
    } else {
        fillColor = RAYWHITE;
    }
    ASSET(multiplierFillShader).SetUniform("MultiplierColor", fillColor);
    float fill = engine->stats->GetMultiplierProgress();
    if (fill <= 0.0f) {
        fill = -0.2;
    }
    if (fill >= 1.0f) {
        fill = 1.2f;
    }
    ASSET(multiplierFillShader).SetUniform("FillPercentage", fill);

    if (engine->stats->Misses == 0 && engine->stats->Overhits == 0 && !
        engine->stats->Bot) {
        ASSET(indicatorRingShader).SetUniform("isFC", 1.0f);
    } else {
        ASSET(indicatorRingShader).SetUniform("isFC", 0.0f);
    }

    Vector2 numberUV = MultiplierUVCalculation();

    ASSET(multNumShader).SetUniform("uvOffset", numberUV);
    DrawModelEx(ASSET(multiplierFill), position, { 0 }, 0, scale, WHITE);
    DrawModelEx(ASSET(indicatorRing), position, { 0 }, 0, scale, WHITE);
    DrawModelEx(ASSET(multiplierFrame),
                position,
                { 0 },
                0,
                scale,
                ColorBrightness(player.AccentColor, -0.5));
    DrawModelEx(ASSET(multNumPlane), position, { 0 }, 0, scale, WHITE);
}


void Encore::Track::DrawTrackNotifications() {
    if (!Notification)
        return;
    if (Notification->time + 3.5 < currentTime) {
        Notification = nullptr;
        return;
    }
    Vector3 NotificationPoint = { 0, 0, (BaseLength + 5) * player.HighwayLength };
    Vector2 ScreenNotifPosition = GetWorldToScreen(
        NotificationPoint,
        AnimCamera);
    float FontPct = 0.0225f;
    float FontSize = GetRenderHeight() * FontPct;
    //for (size_t i = 0; i < Notifications.size(); i++) {
    TrackNotificationEvent *notif = Notification;
    std::string Text = "";
    switch (notif->type) {
    case TrackNotificationEvent::OVERDRIVE_READY:
        Text = LOCALISE("gameplay.trackNotification.overdrive").toString();
        break;
    case TrackNotificationEvent::COMBO: {
        Text = LOCALIZE_FMT("gameplay.trackNotification.combo", notif->combo).toString();
        break;
    }
    case TrackNotificationEvent::BASSGROOVE:
        Text = LOCALISE("gameplay.trackNotification.bassgroove").toString();
        break;
    case TrackNotificationEvent::HOTSTART:
        Text = LOCALISE("gameplay.trackNotification.hotstart").toString();
        break;
    default:
        Text = "buttsex";
        break;
    }
    float TextWidth = MeasureTextEx(ASSET(josefinSansBold), Text.c_str(), FontSize, 0).x;
    float size = 0;
    if (currentTime < notif->time + 0.25) {
        size = (currentTime - notif->time) / ((notif->time + 0.25) -
            notif->time);
    } else if (currentTime > notif->time + 3.0) {
        float startTime = notif->time + 3.0;
        float endTime = notif->time + 3.5;
        size = 1 - ((currentTime - startTime) / (endTime - startTime));
    } else {
        size = 1;
    }
    if (size > 1)
        size = 1;
    if (size < 0)
        size = 0;

    Vector2 pos = { ScreenNotifPosition.x, ScreenNotifPosition.y };
    pos.x += Offset * GetRenderWidth() * 0.5;
    Text::DrawText(
        ASSET(josefinSansBold),
        Text,
        pos,
        GetRenderHeight() * getEasingFunction(EaseOutBack)(size) * FontPct,
        { 255, 255, 255, (unsigned char)(255.0f * size) },
        CENTER
    );
    // }
}

void Encore::Track::DrawCombo() {
    Vector2 pos = {};
    Vector3 WorldMultiplierPosition = { 0, -0.1, -1.3 };

    Vector3 TrackEndPoint = { 0, 0, Length };
    Vector3 TrackStartPoint = { 0, 0, 0 };
    Vector2 ScreenTrackEndPoint = GetWorldToScreen(TrackEndPoint, AnimCamera);
    Vector2 ScreenTrackStartPoint = GetWorldToScreen(TrackStartPoint, AnimCamera);
    TextDisplay comboDisplay;
    float POffset = GetRenderHeight() * 0.05f;

    Vector2 ScreenMultiplierPosition = GetWorldToScreen(
        WorldMultiplierPosition,
        AnimCamera);
    std::string comboNum = std::to_string(engine->stats->Combo);
    comboDisplay.Fnt(ASSET(rubikBold))
                .Col(ColorAlpha(WHITE, 0.75))
                .Size(GetRenderHeight() * 0.025f)
                .Pos({ ScreenMultiplierPosition.x + POffset,
                       ScreenMultiplierPosition.y - (comboDisplay.fontSize / 2) })
                .AddX(Offset * GetRenderWidth() * 0.5);

    if (engine->stats->Combo > 0) {
        comboDisplay.DrawText(comboNum);
    }
    if (EncoreDebug::showDebug) {
        float HighwayPixelsOnScreen = (ScreenTrackStartPoint.y - ScreenTrackEndPoint.y) *
            Scale;
        float NotHighwayPixelsOnScreen = GetRenderHeight() - HighwayPixelsOnScreen;
        std::string gn = std::to_string(int((Length / GetZPerSecond()) * 1000));
        std::string wn = std::to_string(
            std::abs(int((NotHighwayPixelsOnScreen / float(GetRenderHeight())) * 1000)));
        comboDisplay.AddX(comboDisplay.TextWidth("00000"))
                    .Col(ColorAlpha(RAYWHITE, 0.75))
                    .DrawText(wn)
                    .AddX(comboDisplay.TextWidth(wn) * 1.25f)
                    .Col(ColorAlpha(GREEN, 0.75))
                    .DrawText(gn);
    }
}

void Encore::Track::DrawJudgement() {
    if (JudgementTimer > 0)
        JudgementTimer -= GetFrameTime() * 5;
    else {
        JudgementTimer = 0;
    }
    //
    Color JudgementColor = WHITE;
    std::string JudgementStr = "GOOD";
    switch (JudgementType) {
    case -1: {
        JudgementColor = RED;
        JudgementStr = LOCALISE("gameplay.bad").toString();
        break;
    }
    case 1: {
        JudgementColor = GOLD;
        JudgementStr = LOCALISE("gameplay.perfect").toString();
        break;
    }
    default: {
        JudgementStr = LOCALISE("gameplay.good").toString();
        break;
    }
    }
    // Not an if-else because *technically* 0 is possible
    if (LastHitOffset > 0) {
        JudgementStr = "+" + JudgementStr;
    }
    if (LastHitOffset < 0) {
        JudgementStr = "-" + JudgementStr;
    }
    Vector2 pos = {};
    Vector3 WorldMultiplierPosition = { 0, -0.1, -1.3 };
    unsigned char alpha = 255;
    float FontSize = GetRenderHeight() * 0.025f;
    float TextWidth = MeasureTextEx(ASSET(rubikBold), JudgementStr.c_str(), FontSize, 0).
        x;
    float TextHeight = MeasureTextEx(ASSET(rubikBold), JudgementStr.c_str(), FontSize, 0).
        y;
    float POffset = GetRenderHeight() * 0.05f;
    // perfect in
    float move = 0;
    double MaxAlpha = 255;
    if (JudgementTimer > 1) {
        if (JudgementType == 1) {
            move = 1 - getEasingFunction(EaseInQuart)(JudgementTimer - 1);
            FontSize = (FontSize * 0.75f) + ((FontSize * 0.25) * move);
            TextWidth = MeasureTextEx(ASSET(rubikBold), JudgementStr.c_str(), FontSize, 0)
                .x;
            TextHeight = MeasureTextEx(
                ASSET(rubikBold),
                JudgementStr.c_str(),
                FontSize,
                0).y;
        } else {
            move = 1;
            MaxAlpha = 128.0;
        }
        alpha = (unsigned char)(MaxAlpha * (1 - getEasingFunction(EaseInQuart)(
            JudgementTimer - 1)));
    } else {
        if (JudgementType == 1) {
            move = getEasingFunction(EaseOutQuart)(JudgementTimer);
        } else {
            move = 1;
            MaxAlpha = 128.0;
        }
        float alphaF = MaxAlpha * (getEasingFunction(EaseInQuart)(JudgementTimer) * 1.5);
        if (alphaF > MaxAlpha) {
            alpha = MaxAlpha;
        } else {
            alpha = (unsigned char)(alphaF);
        }
    }

    Vector2 ScreenMultiplierPosition = GetWorldToScreen(
        WorldMultiplierPosition,
        AnimCamera);
    float subtractStuff = (TextWidth * 0.25) * move;
    float xPos = ScreenMultiplierPosition.x - subtractStuff - POffset - (TextWidth *
        0.75);
    pos = { xPos, ScreenMultiplierPosition.y - (TextHeight / 2) };
    pos.x += Offset * GetRenderWidth() * 0.5;

    Text::DrawText(
        ASSET(rubikBold),
        JudgementStr,
        pos,
        FontSize,
        { JudgementColor.r, JudgementColor.g, JudgementColor.b, alpha },
        LEFT
    );
}

unsigned char Encore::Track::BeatToCharViaTickThing(
    int tick,
    int MinBrightness,
    int MaxBrightness,
    int QuarterNoteLength
) {
    float TickModulo = tick % QuarterNoteLength;
    return Remap(
        TickModulo / float(QuarterNoteLength),
        0,
        1.0f,
        MaxBrightness,
        MinBrightness
    );
}

void Encore::Track::DrawNotes() {
    ZoneScoped;
    if (engine->chart->at(0).empty()) {
        return;
    }

    for (size_t lane = 0; lane < engine->chart->Lanes.size(); lane++) {
        std::pair<int, int> NotePoolSize = engine->GetNotePoolSize(lane);
        for (int curNote = NotePoolSize.second - 1; curNote >= NotePoolSize.first; curNote
             --) {
            auto *note = &engine->chart->at(lane).at(curNote);
            if (note->start.sec > GetViewEndTime()) {
                continue;
            }
            auto slots = GetSlotsForNote(*note);
            for (int i = 0; i < 7; i++) {
                if (slots[i]) {
                    auto slot = slots[i];
                    slot->DrawNote(note, false);
                } else
                    break;
            }
        }
    }

    for (auto note : engine->chart->MissedNotePointers) {
        if (note->end.sec < currentTime - 5) {
            continue;
        }
        auto slots = GetSlotsForNote(*note);
        for (int i = 0; i < 7; i++) {
            if (slots[i]) {
                auto slot = slots[i];
                slot->DrawNote(note, true);
            } else
                break;
        }
    }
    for (auto note : engine->chart->DroppedSustainPointers) {
        if (note->end.sec < currentTime - 5) {
            continue;
        }
        auto slots = GetSlotsForNote(*note);
        for (int i = 0; i < 7; i++) {
            if (slots[i]) {
                auto slot = slots[i];
                slot->DrawSustainTail(note->start.sec,
                                      note->end.sec,
                                      ColorBrightness(
                                          player.QueryColorProfile(
                                              slot->colorSlot,
                                              ColorProfileType),
                                          -0.75),
                                      0, false);
            } else
                break;
        }
    }
}

void Encore::Track::DrawSmashers() {
    ZoneScoped;
    rlEnableDepthTest();
    glClear(GL_DEPTH_BUFFER_BIT);
    if (engine->part->archetype == RhythmEngine::ArchetypeGuitar6f) {
        DrawModelEx(ASSET(smasher6f),
            {0, 0, 0},
            {0},
            0,
            {1, 1, 1.5},
            WHITE);
    }
    for (size_t i = 0; i < slots.size(); i++) {
        auto slot = slots.at(i).get();
        slot->DrawSmasher(engine->stats->IsFretHeld(slot->index));
    }
    rlDisableDepthTest();
}

void Encore::Track::DrawBeatlines() {
    ZoneScoped;
    if (beatlineTracker.GetBeatlineCount() > 0) {
        // if (TheSongTime.Beatlines.front().time < currentTime - 1) {
        //     TheSongTime.Beatlines.erase(TheSongTime.Beatlines.begin());
        // }

        size_t beatlinePoolMaxSize = NOTE_POOL_SIZE / 4;
        // size_t BeatlinePoolSize = TheSongTime.Beatlines.size() > beatlinePoolMaxSize
        //     ? beatlinePoolMaxSize
        //     : TheSongTime.Beatlines.size();
        int beatlineStart = beatlineTracker.currentBeatline - 8;
        if (beatlineStart < 0)
            beatlineStart = 0;
        // because i have to do bounds checks myself
        // BeatlinePool = { TheSongTime.Beatlines.begin() + beatlineStart, BeatlinePoolSize };

        int beatlineEnd = beatlineStart + beatlinePoolMaxSize;
        if (beatlineEnd > beatlineTracker.GetBeatlineCount()) {
            beatlineEnd = beatlineTracker.GetBeatlineCount();
        }
        for (int i = beatlineStart; i < beatlineEnd; i++) {
            auto beatline = beatlineTracker.GetBeatline(i);
            float ScrollPos = GetNotePos3D(
                beatline.time
            ) - 0.24;
            if (ScrollPos > Length)
                break;
            float Size = 0;
            Color beatlineColor = WHITE;
            switch (beatline.type) {
            case RhythmEngine::Major: {
                beatlineColor = { 255, 255, 255, 220 };
                Size = 0.5;
                break;
            }
            case RhythmEngine::Minor: {
                beatlineColor = { 255, 255, 255, 190 };
                Size = 0.2;
                break;
            }
            case RhythmEngine::Measure: {
                beatlineColor = { 255, 255, 255, 255 };
                Size = 0.75;
                break;
            }
            }
            DrawModelEx(ASSET(beatline),
                        { 0, 0, ScrollPos },
                        { 0 },
                        0,
                        { 1, 1, Size },
                        beatlineColor);
        }
    }
    rlDrawRenderBatchActive();
};

void Encore::Track::DrawReplayDebug() {
    if (!player.ReplayPlayer || !EncoreDebug::showDebug) {
        return;
    }
    if (player.ReplayPlayer->lastEventFetched) {
        return;
    }
    auto end = GetViewEndTime();
    for (auto it = player.ReplayPlayer->nextInput; it != player.ReplayPlayer->replayParticipant->inputs.end(); it++) {
        auto& event = *it;
        if (event.timestamp > end) {
            break;
        }
        if (event.channel == InputChannel::WHAMMY) {
            continue;
        }
        float pos = GetNotePos3D(event.timestamp);
        switch (event.channel) {
        case InputChannel::LANE_1:
        case InputChannel::LANE_2:
        case InputChannel::LANE_3:
        case InputChannel::LANE_4:
        case InputChannel::LANE_5:
            if (event.action == Action::PRESS) {
                auto& slot = slots[(int)event.channel];
                DrawCube({slot->xPos, 0, pos}, slot->width*1.35, 0.06, 0.1, player.QueryColorProfile(slot->colorSlot, ColorProfileType));
            } else {
                auto& slot = slots[(int)event.channel];
                DrawCube({slot->xPos, 0, pos}, slot->width, 0.06, 0.1, {128, 128, 128, 128});
                for (auto itback = it; itback != player.ReplayPlayer->replayParticipant->inputs.begin() && it != player.ReplayPlayer->replayParticipant->inputs.begin(); itback--) {
                    if (itback->channel == event.channel && itback->action == Action::PRESS) {
                        float pos2 = GetNotePos3D(itback->timestamp);
                        float mid = (pos + pos2) / 2.0f;
                        float dist = (pos - pos2);
                        DrawCube({slot->xPos, 0, mid}, 0.2, 0.06, dist, player.QueryColorProfile(slot->colorSlot, ColorProfileType));
                        break;
                    }
                }
            }
            break;
        case InputChannel::STRUM_UP:
        case InputChannel::STRUM_DOWN:
            if (event.action == Action::PRESS) {
                for (int i = 0; i < 5; i++) {
                    // I am *lazy*. Just draw 5 cubes and call it a day
                    DrawCube({2.0f-i, 0, pos}, 1, 0.06, 0.1, player.QueryColorProfile(SLOT_OPEN, ColorProfileType));
                }
            }
            break;
        case InputChannel::OVERDRIVE:
            if (event.action == Action::PRESS) {
                for (int i = 0; i < 5; i++) {
                    // I am *lazy*. Just draw 5 cubes and call it a day
                    DrawCube({2.0f-i, 0, pos}, 1, 0.06, 0.1, player.QueryColorProfile(SLOT_FRAME_OVERDRIVE, ColorProfileType));
                }
            }
        }
    }
}

Encore::TrackSlot **Encore::Track::GetSlotsForNote(RhythmEngine::NoteEvent &note) const {
    static TrackSlot *slotBuffer[7];
    int curIndex = 0;
    auto append_slot = [&](size_t index) {
        if (index >= slots.size()) {
            return;
        }
        slotBuffer[curIndex] = slots[index].get();
        curIndex++;
    };
    auto lane = note.lane;
    for (int i = 0; i < slots.size(); i++) {
        if (lane & (1 << (i))) {
            if (engine->part->archetype == RhythmEngine::ArchetypeDrums && note.type == 1 && engine->
                chart->size == 5) {
                append_slot(i + 4);
            } else {
                append_slot(i);
            }
        }
    }
    if (lane == 0) {
        append_slot(slots.size()-1);
    }
    slotBuffer[curIndex] = nullptr;
    return (TrackSlot **)&slotBuffer;
}

Encore::TrackSlot **Encore::Track::GetSlotsForLane(uint8_t lane, bool forceMask) const {
    static TrackSlot *slotBuffer[7];
    int curIndex = 0;
    auto append_slot = [&](size_t index) {
        if (index >= slots.size()) {
            return;
        }
        slotBuffer[curIndex] = slots[index].get();
        curIndex++;
    };
    if (engine->UsesNoteMasks() || forceMask) {
        for (int i = 0; i < slots.size(); i++) {
            if (lane & (1 << (i))) {
                append_slot(i);
            }
        }
        if (lane == 0) {
            append_slot(slots.size()-1);
        }
        slotBuffer[curIndex] = nullptr;
    } else {
        slotBuffer[0] = slots[lane].get();
        slotBuffer[1] = nullptr;
    }
    return (TrackSlot **)&slotBuffer;
}

void Encore::Track::UpdateControllerLED() {
    ZoneScoped
    if (currentTime > lastLEDUpdateTime + (1.0f/30.0f)) {
        lastLEDUpdateTime = currentTime;
        if (player.joypadID > 0) {
            auto joystick = SDL_GetJoystickFromID(player.joypadID);
            if (joystick && SDL_JoystickConnected(joystick)) {
                float beatFrac = engine->tempoMap->GetBeatDelta(currentTime);
                Color baseBaseColor = player.AccentColor;
                float health = engine->stats->Health;
                if (health < 0.33f) {
                    float fac = 1 - health;
                    float strength = getEasingFunction(EaseInSine)((fac * fac) - (health + 0.33));
                    baseBaseColor = ColorLerp(baseBaseColor, {255, 0, 0, 255}, strength);
                };
                Color baseColor = ColorLerp(baseBaseColor, { 0, 0, 0, 0 }, beatFrac);
                Color overdriveColor = ColorLerp({ 255, 255, 0, 255 }, baseColor, beatFrac);
                baseColor = ColorLerp(baseColor, overdriveColor, OverdriveTimer);
                joystickLEDThread.SubmitTask([joystick, baseColor]() {
                    SDL_SetJoystickLED(joystick, baseColor.r, baseColor.g, baseColor.b);
                });
            }
        }
    }

}

void Encore::Track::HandleEvent(Event *event) {
    if (auto bounceEvent = event->GetTyped<HighwayBounceEvent>()) {
        KickTimer = bounceEvent->timer;
        KickSpeedMult = bounceEvent->mult;
    }
    if (auto multiplierIncrease = event->GetTyped<MultFlashEvent>()) {
        Color color = multiplierIncrease->comboBreak
            ? RED
            : ColorBrightness(player.AccentColor, 0.2);
        Particle flash;
        flash.setActive(true)
             .setType(MARKIPLIER_FLASH)
             .pos({ 0, -0.099, -1.249 })
             .col(color)
             .size(1.25f);
        multiplierFlash = particleSystem->SpawnParticle(flash);
        flashID = multiplierFlash->id;
    }
    if (auto healthChangeEvent = event->GetTyped<HealthChangeEvent>()) {
        if (engine->stats->Health < 1 && engine->stats->Health > 0) {
            HealthChangeTimer = 1;
        }
    }
    if (auto gain = event->GetTyped<OverdriveEvent>()) {
        Particle flash;
        flash.setActive(true)
             .setType(OVERDRIVE_SIDES)
             .col(GOLD)
             .size(1.0f);
        odSides = particleSystem->SpawnParticle(flash);
        odSidesID = odSides->id;
        KickTimer = 0.8;
        KickSpeedMult = 3;
    }
    if (auto notifEvent = event->GetTyped<TrackNotificationEvent>()) {
        if (Notification) {
            Notification->time = notifEvent->time - 0.25;
            Notification->type = notifEvent->type;
            Notification->combo = notifEvent->combo;
        } else {
            Notification = new TrackNotificationEvent(*notifEvent);
        }
    }
    if (auto hitEvent = event->GetTyped<NoteHitEvent>()) {
        auto *note = hitEvent->note;
        auto slots = GetSlotsForNote(*note);
        JudgementTimer = 2;
        JudgementType = hitEvent->judgement;
        LastHitOffset = hitEvent->offset;
        for (int i = 0; i < 7; i++) {
            if (slots[i]) {
                auto slot = slots[i];
                if (slot->openHitAnim && hitEvent->judgement == -1) {
                    auto allSlots = GetSlotsForLane(31, true);
                    for (int i = 0; i < 7; i++) {
                        if (allSlots[i]) {
                            allSlots[i]->AnimateOverhit();
                        } else
                            break;
                    }
                    break;
                }
                if (hitEvent->judgement == -1) {
                    slot->AnimateOverhit();
                } else {
                    slot->AnimateHit(hitEvent->judgement,
                                     player.QueryColorProfile(
                                         slot->colorSlot,
                                         ColorProfileType));
                }
            } else
                break;
        }
    }
    if (auto overhitEvent = event->GetTyped<OverhitEvent>()) {
        if (engine->UsesNoteMasks()) {
            for (auto &slot : slots) {
                if (engine->stats->IsFretHeld(slot->index)) {
                    slot->AnimateOverhit();
                }
            }
        } else {
            auto slots = GetSlotsForLane(overhitEvent->lane);
            for (int i = 0; i < 7; i++) {
                if (slots[i]) {
                    auto slot = slots[i];
                    slot->AnimateOverhit();
                } else
                    break;
            }
        }
    }
}

void Encore::Track::ProcessAnimation() {
    AnimCamera = BaseCamera;
    if (KickTimer > 0)
        KickTimer -= GetFrameTime() * KickSpeedMult;
    else {
        KickTimer = 0;
    }
    if (IntroTimer > 0)
        IntroTimer -= GetFrameTime();
    else {
        IntroTimer = 0;
    }
    if (HealthChangeTimer > 0)
        HealthChangeTimer -= GetFrameTime() * 5;
    else {
        HealthChangeTimer = 0;
    }
    float ChangeAmount = GetFrameTime() / 12;
    if (HealthChangeTimer == 0)
        ChangeAmount = GetFrameTime() * 2;
    AnimHealth = Lerp(AnimHealth,
                      engine->stats->Health,
                      1 - expf(-10 * GetFrameTime()));
    if (engine->stats->Health >= 1) {
        TimeFull += GetFrameTime();
    } else {
        TimeFull = 0;
    }
    if (TimeFull > 1) {
        HealthFade = Lerp(HealthFade, 0, 1 - expf(-3 * GetFrameTime()));
    } else {
        HealthFade = 1;
    }
    auto ease = getEasingFunction(EaseInQuad);
    auto easeout = getEasingFunction(EaseInQuart);
    AnimCamera.position.y = BaseCamera.position.y - (ease(KickTimer) * 0.2);
    if (IntroTimer > 0)
        AnimCamera.target.y = Remap(easeout(IntroTimer),
                                    0,
                                    1,
                                    0,
                                    AnimCamera.position.y * 2);
    else
        AnimCamera.target.y = BaseCamera.target.y - (ease(KickTimer) * 0.1);
}

void Encore::Track::AddSlot(TrackSlot *slot) {
    slot->index = slots.size();
    slots.emplace_back(slot);
}

void Encore::Track::Configure5Lane() {
    NoteHeight = 1;
    slots.clear();
    float xMult = player.LeftyFlip ? -1 : 1;
    AddSlot(new GemTrackSlot(this, 2 * xMult, 1, SLOT_GREEN));
    AddSlot(new GemTrackSlot(this, 1 * xMult, 1, SLOT_RED));
    AddSlot(new GemTrackSlot(this, 0 * xMult, 1, SLOT_YELLOW));
    AddSlot(new GemTrackSlot(this, -1 * xMult, 1, SLOT_BLUE));
    AddSlot(new GemTrackSlot(this, -2 * xMult, 1, SLOT_ORANGE));
    AddSlot(new OpenTrackSlot(this, 0 * xMult, 5, 0.5, SLOT_OPEN));
}

void Encore::Track::Configure6Lane() {
    NoteHeight = 5.0/3.0;
    slots.clear();
    float xMult = player.LeftyFlip ? -1 : 1;
    AddSlot(new Gem6fTrackSlot(this, (5.0f/3.0f) * xMult, 5.0/3.0, SLOT_6F_BLACK));
    AddSlot(new Gem6fTrackSlot(this, 0 * xMult, 5.0/3.0, SLOT_6F_BLACK));
    AddSlot(new Gem6fTrackSlot(this, -(5.0f/3.0f) * xMult, 5.0/3.0, SLOT_6F_BLACK));
    AddSlot(new Gem6fTrackSlot(this, (5.0f/3.0f) * xMult, 5.0/3.0, SLOT_6F_WHITE));
    AddSlot(new Gem6fTrackSlot(this, 0 * xMult, 5.0/3.0, SLOT_6F_WHITE));
    AddSlot(new Gem6fTrackSlot(this, -(5.0f/3.0f), 5.0/3.0, SLOT_6F_WHITE));
    AddSlot(new OpenTrackSlot(this, 0 * xMult, 5, 0.5, SLOT_OPEN));
    slots[0]->yPos = 0.5;
    slots[1]->yPos = 0.5;
    slots[2]->yPos = 0.5;
}

void Encore::Track::Configure5LaneKickOpen() {
    NoteHeight = 1;
    slots.clear();
    float xMult = player.LeftyFlip ? -1 : 1;
    AddSlot(new GemTrackSlot(this, 2 * xMult, 1, 0.75, SLOT_GREEN));
    AddSlot(new GemTrackSlot(this, 1 * xMult, 1, 0.75, SLOT_RED));
    AddSlot(new GemTrackSlot(this, 0 * xMult, 1, 0.75, SLOT_YELLOW));
    AddSlot(new GemTrackSlot(this, -1 * xMult, 1, 0.75, SLOT_BLUE));
    AddSlot(new GemTrackSlot(this, -2 * xMult, 1, 0.75, SLOT_ORANGE));
    AddSlot(new KickTrackSlot(this, 0 * xMult, 5, SLOT_OPEN));
}

void Encore::Track::Configure5LaneGemOpen() {
    NoteHeight = 1;
    slots.clear();
    float xMult = player.LeftyFlip ? -1 : 1;
    AddSlot(new GemTrackSlot(this, 1.25 * xMult, 5.0 / 6.0, SLOT_GREEN));
    AddSlot(new GemTrackSlot(this, 0.41666 * xMult, 5.0 / 6.0, SLOT_RED));
    AddSlot(new GemTrackSlot(this, -0.41666 * xMult, 5.0 / 6.0, SLOT_YELLOW));
    AddSlot(new GemTrackSlot(this, -1.25 * xMult, 5.0 / 6.0, SLOT_BLUE));
    AddSlot(new GemTrackSlot(this, -2.08333 * xMult, 5.0 / 6.0, SLOT_ORANGE));
    AddSlot(new GemTrackSlot(this, 2.08333 * xMult, 5.0 / 6.0, SLOT_OPEN));
}

void Encore::Track::Configure4Lane() {
    NoteHeight = 1.25;
    slots.clear();
    AddSlot(new GemTrackSlot(this, 1.875, 1.25, SLOT_GREEN));
    AddSlot(new GemTrackSlot(this, 0.625, 1.25, SLOT_RED));
    AddSlot(new GemTrackSlot(this, -0.625, 1.25, SLOT_YELLOW));
    AddSlot(new GemTrackSlot(this, -1.875, 1.25, SLOT_BLUE));
}

void Encore::Track::ConfigureDrums() {
    NoteHeight = 1.25;
    slots.clear();
    AddSlot(new KickTrackSlot(this, 0, 5, SLOT_KICK));
    AddSlot(new GemTrackSlot(this, 1.875, 1.25, 0.75, SLOT_RED));
    AddSlot(new GemTrackSlot(this, 0.625, 1.25, 0.75, SLOT_YELLOW));
    AddSlot(new GemTrackSlot(this, -0.625, 1.25, 0.75, SLOT_BLUE));
    AddSlot(new GemTrackSlot(this, -1.875, 1.25, 0.75, SLOT_GREEN));

    AddSlot(new GemTrackSlot(this, 1.875, 1.25, 0.75, SLOT_CRASH, slots[1].get()));
    if (player.LeftyFlip) {
        AddSlot(new GemTrackSlot(this, 0.625, 1.25, 0.75, SLOT_RIDE, slots[2].get()));
        AddSlot(new GemTrackSlot(this, -0.625, 1.25, 0.75, SLOT_HIHAT, slots[3].get()));
    } else {
        AddSlot(new GemTrackSlot(this, 0.625, 1.25, 0.75, SLOT_HIHAT, slots[2].get()));
        AddSlot(new GemTrackSlot(this, -0.625, 1.25, 0.75, SLOT_RIDE, slots[3].get()));
    }
    AddSlot(new GemTrackSlot(this, -1.875, 1.25, 0.75, SLOT_CRASH, slots[4].get()));
}

void Encore::Track::Configure5LaneDrums() {
    NoteHeight = 1;
    slots.clear();
    float xMult = 1;
    AddSlot(new KickTrackSlot(this, 0 * xMult, 5, SLOT_OPEN));
    AddSlot(new GemTrackSlot(this, 2 * xMult, 1, 0.75, SLOT_RED));
    AddSlot(new GemTrackSlot(this, 1 * xMult, 1, 0.75, SLOT_YELLOW));
    AddSlot(new GemTrackSlot(this, 0 * xMult, 1, 0.75, SLOT_BLUE));
    AddSlot(new GemTrackSlot(this, -1 * xMult, 1, 0.75, SLOT_ORANGE));
    AddSlot(new GemTrackSlot(this, -2 * xMult, 1, 0.75, SLOT_GREEN));
}

void Encore::Track::ConfigurePSDrums() {
    NoteHeight = 1;
    slots.clear();
    AddSlot(new KickTrackSlot(this, 0, 5, SLOT_KICK));
    AddSlot(new GemTrackSlot(this, 2.25, 0.5, 0.75, SLOT_RED));
    AddSlot(new GemTrackSlot(this, 0.75, 0.5, 0.75, SLOT_YELLOW));
    AddSlot(new GemTrackSlot(this, -0.75, 0.5, 0.75, SLOT_BLUE));
    AddSlot(new GemTrackSlot(this, -2.25, 0.5, 0.75, SLOT_GREEN));
    AddSlot(new GemTrackSlot(this, 1.5, 1.0, 0.75, SLOT_HIHAT));
    AddSlot(new GemTrackSlot(this, 0.0, 1.0, 0.75, SLOT_RIDE));
    AddSlot(new GemTrackSlot(this, -1.5, 1.0, 0.75, SLOT_CRASH));
}

void Encore::Track::ConfigureFuckYoyDrums() {
    NoteHeight = 1;
    slots.clear();
    AddSlot(new GemTrackSlot(this, 0.3125, 0.625, 0.75, SLOT_KICK));
    AddSlot(new GemTrackSlot(this, 2.18, 0.625, 0.75, SLOT_RED));
    AddSlot(new GemTrackSlot(this, 0.9375, 0.625, 0.75, SLOT_YELLOW));
    AddSlot(new GemTrackSlot(this, -0.9375, 0.625, 0.75, SLOT_BLUE));
    AddSlot(new GemTrackSlot(this, -2.18, 0.625, 0.75, SLOT_GREEN));
    AddSlot(new GemTrackSlot(this, 1.5625, 0.625, 0.75, SLOT_HIHAT));
    AddSlot(new GemTrackSlot(this, -0.3125, 0.625, 0.75, SLOT_RIDE));
    AddSlot(new GemTrackSlot(this, -1.5625, 0.625, 0.75, SLOT_CRASH));
}

void Encore::Track::ConfigureDrumsGemKick() {
    NoteHeight = 1;
    slots.clear();
    AddSlot(new GemTrackSlot(this, 2, 1, SLOT_KICK));
    AddSlot(new GemTrackSlot(this, 1, 1, SLOT_RED));
    AddSlot(new GemTrackSlot(this, 0, 1, SLOT_YELLOW));
    AddSlot(new GemTrackSlot(this, -1, 1, SLOT_BLUE));
    AddSlot(new GemTrackSlot(this, -2, 1, SLOT_GREEN));

    AddSlot(new GemTrackSlot(this, 0, 1, 1, SLOT_YELLOW, slots[2].get()));
    AddSlot(new GemTrackSlot(this, -1, 1, 1, SLOT_BLUE, slots[3].get()));
    AddSlot(new GemTrackSlot(this, -2, 1, 1, SLOT_GREEN, slots[4].get()));
}

float Encore::Track::GetNotePos3D(double noteTime) {
    // if you want bpm based scrolling :trol:
    //return (TheSongTime.SecondsToBeat(noteTime) - TheSongTime.SecondsToBeat(currentTime)) * GetZPerSecond();
    return (noteTime - currentTime) * GetZPerSecond();
}

float Encore::Track::GetViewEndTime() const {
    return currentTime + (Length / GetZPerSecond());
}

float Encore::Track::GetZPerSecond() const {
    return NoteSpeed * BaseLength;
}

void Encore::Track::FitToColumn(float left, float right, Camera &camera) {
    float currentLeft = GetWorldToScreenEx({ 3, 0, 0 },
                                           camera,
                                           GetRenderWidth(),
                                           GetRenderHeight()).x;
    float currentRight = GetWorldToScreenEx({ -3, 0, 0 },
                                            camera,
                                            GetRenderWidth(),
                                            GetRenderHeight()).x;
    currentLeft = Remap(currentLeft, 0, GetRenderWidth(), -1.0f, 1.0f);
    currentRight = Remap(currentRight, 0, GetRenderWidth(), -1.0f, 1.0f);
    float currentMidPos = (currentLeft + currentRight) / 2;
    float midPos = (left + right) / 2;
    float currentWidth = currentRight - currentLeft;
    float targetWidth = right - left;
    float scale = Clamp(targetWidth / currentWidth, 0.3, MaxScale);
    Offset = midPos - (currentMidPos);
    Scale = scale;
}

Encore::Track::~Track() {
    glDeleteBuffers(1, &trackUBO);
}
