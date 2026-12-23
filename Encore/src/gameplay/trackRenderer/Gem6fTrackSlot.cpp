
#include "Gem6fTrackSlot.h"

#include "assets.h"
#include "easing/easing.h"
#include "rlgl.h"

#include "Track.h"
#include "raymath.h"

#include "song/song.h"

void Encore::Gem6fTrackSlot::DrawNote(RhythmEngine::NoteEvent *note, bool missed) {
    auto pos = track->GetNotePos3D(note->start.sec);
    Vector3 position = { xPos, yPos, pos };

    // this is kinda nasty, just wanted a quick Thing
    Color color = track->player.QueryColorProfile(colorSlot, track->ColorProfileType);
    if (track->player.engine->chart->overdrive.TimeIsInODPhrase(note->start.sec)) {
        //color = track->player.QueryColorProfile(SLOT_OVERDRIVE, track->ColorProfileType);
        ASSET(noteShader).SetUniform("frameColor", track->player.QueryColorProfile(SLOT_FRAME_OVERDRIVE, track->ColorProfileType));
    } else {
        ASSET(noteShader).SetUniform("frameColor", track->player.QueryColorProfile(SLOT_FRAME, track->ColorProfileType));
    }
    ASSET(noteShader).SetUniform("noteColor", color);
    if (missed) {
        ASSET(noteShader).SetUniform("frameColor", Color{120, 120, 120, 255});
        ASSET(noteShader).SetUniform("noteColor", Color{ 140, 140, 140, 255 });
    }

    if (note->secLen() > 0) {
        Color sustainColor = missed ? ColorBrightness(color, -0.75) : color;
        DrawSustainTail(note->start.sec, note->end.sec, ColorBrightness(sustainColor, -0.5), 0, false);
    }

    rlDrawRenderBatchActive();

    LegacyModelAsset* normalModel;
    LegacyModelAsset* hopoModel;

    if (yPos > 0) {
        DrawModelEx(ASSET(beatline), {position.x, 0, position.z}, {0}, 0, { width/5.0f, 1, 0.85f }, WHITE);
        normalModel = ASSETPTR(regularNote);
        hopoModel = ASSETPTR(hopoNote);
    } else {
        normalModel = ASSETPTR(regularNote);
        hopoModel = ASSETPTR(hopoNote);
    }

    if (note->type == RhythmEngine::NoteEvent::HOPO || note->type == RhythmEngine::NoteEvent::TAP) {
        DrawModelEx(*hopoModel,
                        position,
                        { 0 },
                        0,
                        { width, track->NoteHeight, 0.85f },
                        WHITE);
    } else {
        DrawModelEx(*normalModel,
                    position,
                    { 0 },
                    0,
                    { width, track->NoteHeight, 0.85f },
                    WHITE);
    }

    //DrawCube({xPos, 0.2, pos}, finalWidth, 0.4, 0.5, track->player.QueryColorProfile(colorSlot));
}

void Encore::Gem6fTrackSlot::DrawSustainTail(double startTime, double endTime, Color color, float whammy, bool active) {
    return;
    if (endTime <= startTime) {
        return;
    }
    color = track->player.QueryColorProfile(SLOT_6F_WHITE, track->ColorProfileType);
    float startPos = track->GetNotePos3D(startTime);
    float endPos = track->GetNotePos3D(endTime);
    float additiveTime = 0;
    if (startTime <= TheSongTime.GetElapsedTime() + 0.01) {
        additiveTime = TheSongTime.GetElapsedTime() * 10;
    }
    if (active) {
        additiveTime += sustainShift;
        sustainShift += whammy * GetFrameTime() * 15;
    }
    float tailPos = endPos;
    endPos -= 0.1;
    if (endPos < startPos) {
        endPos = startPos;
    }

    float widthMult = 24;
    Color dimmed = ColorBrightness(color, 0);
    if (active == false) {
        dimmed = ColorAlpha(dimmed, 0.8);
    } else {
        widthMult = 4 / ((whammy / 2) + 0.75f);
    }
    //
    Color bright = ColorBrightness(color, 0.2);
    rlSetBlendMode(RL_BLEND_ADDITIVE);
    rlDisableDepthTest();
    rlBegin(RL_QUADS);
    float regWidthMult = 0.25;
    float w = width * 1.5f;
    float whammyOffset = whammy * (w * regWidthMult);
    rlColor4ub(color.r, color.g, color.b, 0); // sets vertex color
    rlVertex3f(xPos -  w*regWidthMult - whammyOffset, 0.03, startPos); // places vertex
    rlVertex3f(xPos -  w*regWidthMult - whammyOffset, 0.03, endPos);
    rlColor4ub(bright.r, bright.g, bright.b, 64);
    rlVertex3f(xPos, 0.03, endPos);
    rlVertex3f(xPos, 0.03, startPos);
    // since thats all four it stops???? i guess because rlBegin(RL_QUADS) is being used
    // i fucking hate implicit behaviours FUCK implicit behaviours

    rlVertex3f(xPos, 0.03, startPos);
    rlVertex3f(xPos, 0.03, endPos);
    rlColor4ub(color.r, color.g, color.b, 0);
    rlVertex3f(xPos +  w*regWidthMult + whammyOffset, 0.03, endPos);
    rlVertex3f(xPos +  w*regWidthMult + whammyOffset, 0.03, startPos);


    rlColor4ub(color.r, color.g, color.b, 0);
    rlVertex3f(xPos - w*regWidthMult - whammyOffset, 0.03, endPos);
    rlVertex3f(xPos - w*regWidthMult - whammyOffset, 0.03, tailPos);
    rlVertex3f(xPos, 0.03, tailPos);
    rlColor4ub(bright.r, bright.g, bright.b, 64);
    rlVertex3f(xPos, 0.03, endPos);

    rlColor4ub(color.r, color.g, color.b, 0);
    rlVertex3f(xPos + w*regWidthMult + whammyOffset, 0.03, endPos);
    rlColor4ub(bright.r, bright.g, bright.b, 64);
    rlVertex3f(xPos, 0.03, endPos);
    rlColor4ub(color.r, color.g, color.b, 0);
    rlVertex3f(xPos, 0.03, tailPos);
    rlVertex3f(xPos + w*regWidthMult + whammyOffset, 0.03, tailPos);
    // seggs
    Segment newSeg;
    constexpr float segStep = 0.5f;
    for (float seg = startPos; seg < endPos; seg += segStep) {
        if (seg >= track->GetNotePos3D(track->GetViewEndTime())) break;
        if (seg < -3) continue;
        float endFade = Clamp(Remap(seg+segStep, endPos - 2, endPos, 1, 0), 0, 1);
        float endFadeFront = Clamp(Remap(seg, endPos - 2, endPos, 1, 0), 0, 1);
        float laneWidth = width/widthMult;
        float halfWidth = width/8;
        float dist = (seg - startPos) - additiveTime;
        float xEnd = std::sin((dist+segStep)/2) * laneWidth;
        float xStart = std::sin((dist)/2) * laneWidth;
        auto col = dimmed;
        newSeg.front.l = { (xPos-halfWidth)+xStart, 0.3, seg };
        newSeg.front.r = { (xPos+halfWidth)+xStart, 0.3, seg };

        newSeg.back.l = { (xPos-halfWidth)+xEnd, 0.3, seg+segStep };
        newSeg.back.r = { (xPos+halfWidth)+xEnd, 0.3, seg+segStep };
        //fuck it we drawin it twice
        DrawSegment(newSeg, col, endFadeFront, endFade);
        DrawSegment(newSeg, col, endFadeFront, endFade);

        newSeg.front.l = { (xPos-halfWidth)-xStart, 0.3, seg };
        newSeg.front.r = { (xPos+halfWidth)-xStart, 0.3, seg };

        newSeg.back.l = { (xPos-halfWidth)-xEnd, 0.3, seg+segStep };
        newSeg.back.r = { (xPos+halfWidth)-xEnd, 0.3, seg+segStep };
        DrawSegment(newSeg, col, endFadeFront, endFade);
        DrawSegment(newSeg, col, endFadeFront, endFade);

    }
    rlEnd();
    rlSetBlendMode(RL_BLEND_ALPHA);
    rlEnableDepthTest();
    // like i know this is a WIP but this is still really funny/cool to see
    /*

*/
    // DrawCube({ xPos, 0.1, midPos },
    //          0.2 + whammy,
    //          0.1,
    //          sustainLength * track->GetZPerSecond(),
    //          color);
}

void Encore::Gem6fTrackSlot::DrawSmasher(bool held) {
    static auto placeVert = [](const Vector3& vec) {
        rlVertex3f(vec.x, vec.y, vec.z);
    };

    float height = 0.5f;

    Vector3 bottomLeft = {xPos + width/2, yPos, 0};
    Vector3 bottomRight = {xPos - width/2, yPos, 0};
    Vector3 topRight = {xPos - width/2, yPos+height, 0};
    Vector3 topLeft = {xPos + width/2, yPos+height, 0};
    Vector3 center = {xPos, yPos+height/2, 0};

    float shrink = 0.05f;

    bottomLeft = Vector3Lerp(bottomLeft, center, shrink);
    bottomRight = Vector3Lerp(bottomRight, center, shrink);
    topRight = Vector3Lerp(topRight, center, shrink);
    topLeft = Vector3Lerp(topLeft, center, shrink);

    rlDisableDepthTest();

    rlBegin(RL_QUADS);
    rlSetTexture(ASSET(smasher6fHighlightTex).Fetch().id);
    if (held) {
        rlColor4ub(255, 255, 255, 80);
    } else {
        rlColor4ub(0, 0, 0, 20);
    }
    rlTexCoord2f(0, 1);
    placeVert(bottomLeft);
    rlTexCoord2f(1, 1);
    placeVert(bottomRight);
    rlTexCoord2f(1, 0);
    placeVert(topRight);
    rlTexCoord2f(0, 0);
    placeVert(topLeft);
    rlEnd();
    rlSetTexture(ASSET(smasher6fApproachTex).Fetch().id);

    auto chart = track->engine->chart;
    int i = 0;
    for (auto note = chart->CurrentNoteIterators.at(0); note < chart->Lanes.at(0).end(); ++note) {
        if (note->start.sec > track->GetViewEndTime()) {
            break;
        }
        i++;
        if (!(note->lane & 1 << index)) {
            continue;
        }
        auto pos = track->GetNotePos3D(note->start.sec);
        float prog = Remap(pos, 0, track->Length*0.75, 1, 0);
        if (prog < 0) {
            continue;
        }
        if (prog > 1) {
            prog = 1;
        }

        rlBegin(RL_QUADS);
        rlColor4ub(255, 255, 255, 255*(1.0f-(prog*0.25f)));
        rlTexCoord2f(0, 1);
        placeVert(Vector3Lerp(center, bottomLeft, prog));
        rlTexCoord2f(1, 1);
        placeVert(Vector3Lerp(center, bottomRight, prog));
        rlTexCoord2f(1, 0);
        placeVert(Vector3Lerp(center, topRight, prog));
        rlTexCoord2f(0, 0);
        placeVert(Vector3Lerp(center, topLeft, prog));
        rlEnd();
    }
    rlEnableDepthTest();
    // if (parentSlot) {
    //     return;
    // }
    // Color color = track->player.QueryColorProfile(colorSlot, track->ColorProfileType);
    //
    // if (held) {
    //     ASSET(smasherPiston).Fetch().materials[0].maps[0].texture = ASSET(smasherOnTex);
    // } else {
    //     ASSET(smasherPiston).Fetch().materials[0].maps[0].texture = ASSET(smasherOffTex);
    // }
    //
    // if (animTimer < 1) {
    //     animTimer += GetFrameTime() * 3.5;
    // } else {
    //     animTimer = 1;
    // }
    //
    // if (overhitTimer > 0) {
    //     overhitTimer -= GetFrameTime() * 1.8;
    // } else {
    //     overhitTimer = 0;
    // }
    //
    // static auto easeOutBounce = getEasingFunction(EaseOutBounce);
    // double ease = easeOutBounce(animTimer);
    // float bounce = (1 - ease) * 0.33;
    //
    // DrawModelEx(ASSET(smasherFrame),
    //             { xPos, 0.025, 0 },
    //             { 0 },
    //             0,
    //             { width, 1, 1.3f * length },
    //             WHITE);
    // DrawModelEx(ASSET(smasherPiston),
    //             { xPos, 0.025f + bounce, 0 - bounce * 0.2f },
    //             { 0 },
    //             0,
    //             { width, 1, 1.3f * length },
    //             ColorLerp(color, {50, 50, 50, 255}, overhitTimer));
    // // DrawCube({ xPos, 0.025, 0 }, width, 0.05, 1, color);
    // //for (auto note : track->player.engine->chart->PerfectNotePointers) {
    // //    if (!note) {
    // //        continue;
    // //    }
    // //    if (shockwaveParticle) {
    // //        if (shockwaveParticle->id == shockwaveId)
    // //            shockwaveParticle->color = GOLD;
    // //    }
    // //}
    // for (auto& sustain : track->engine->ActiveSustains) {
    //     auto note = sustain.note;
    //     if (note->end.sec < TheSongTime.GetElapsedTime()) {
    //         continue;
    //     }
    //     bool matches = false;
    //     if (note->lane & RhythmEngine::PlasticFrets[index]) {
    //         matches = true;
    //     }
    //     if (track->player.engine->chart->overdrive.TimeIsInODPhrase(note->start.sec)) {
    //         color = track->player.QueryColorProfile(SLOT_OVERDRIVE, track->ColorProfileType);
    //     }
    //     if (matches) {
    //         DrawSustainTail(TheSongTime.GetElapsedTime(),
    //                         note->end.sec, color, track->player.engine->whammy, true);
    //         if (hitFlare) {
    //             if (hitFlare->id == hitFlareId) {
    //                 hitFlare->time = (std::sin(TheSongTime.GetElapsedTime() * 100) + 1) *
    //                     0.5 * FLARE_LIFETIME * 0.1 + 0.02;
    //                 //hitFlare->time = 0;
    //             }
    //         }
    //         break;
    //     }
    // }
}

void Encore::Gem6fTrackSlot::AnimateHit(bool perfect, Color colorg) {
    if (parentSlot) {
        parentSlot->AnimateHit(perfect, colorg);
        return;
    }
    if (track->player.engine->chart->overdrive.TimeIsInODPhrase(TheSongTime.GetElapsedTime())) {
        colorg = ColorBrightness(WHITE, -0.5);
    }
    float size = 2.0f;
    if (!perfect) {
        colorg = ColorBrightness(colorg, -0.7);
    } else {
        colorg = ColorBrightness(GOLD, -0.5);
        size = 2.6f;
    }
    animTimer = 0;
    overhitTimer = 0;
    Particle part;
    part.setActive(true)
        .setType(FLARE)
        .pos(xPos, yPos+0.25, 0)
        .size(size)
        .col(colorg);
    hitFlare = track->particleSystem->SpawnParticle(part);
    hitFlareId = hitFlare->id;
    sustainShift = 0;

    float shockSize = 1.0f;
    Particle shockwave;
    Color color = WHITE;
    color.a = 48;

    if (perfect) {
        color = GOLD;
        color.a = 128;
        shockSize = 2.0f;
    }

    shockwave.setActive(true)
             .setType(SHOCKWAVE)
             .pos(xPos, yPos+0.25, 0)
             .col(color)
             .size(shockSize);
    shockwaveParticle = track->particleSystem->SpawnParticle(shockwave);
    shockwaveId = shockwaveParticle->id;
}
void Encore::Gem6fTrackSlot::AnimateOverhit() {
    if (parentSlot) {
        parentSlot->AnimateOverhit();
    }
    animTimer = 0.25;
    overhitTimer = 1;
}