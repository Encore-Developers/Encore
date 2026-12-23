//
// Created by maria on 17/12/2024.
//
#include "inputCallbacks.h"

#include "enctime.h"
#include "menus/MenuManager.h"
#include "util/enclog.h"
#include "raylib.h"
#include "settings/settings.h"
#include "debug/EncoreDebug.h"
#include "rlImGui.h"
#include "SDL3/SDL.h"
#include <mutex>

#include <cstring>

#include "RhythmEngine/REenums.h"
#include "../menus/overshell/OvershellMenu.h"
#include "song/song.h"
#include "song/songlist.h"
#include "tracy/Tracy.hpp"
#include "tracy/TracyC.h"
#include "users/player.h"
#include "users/playerManager.h"

using namespace std::chrono_literals;

void keyCallback(SDL_KeyboardEvent *event) {
    // Encore::EncoreLog(LOG_DEBUG, TextFormat("Keyboard key %01i inputted on menu %s",
    // key, ToString(TheMenuManager.currentScreen)) );

    if (event->down) {
        if (event->key == SDLK_F11
            || (event->key == SDLK_RETURN && event->mod & SDL_KMOD_ALT)) {
            TheGameSettings.Fullscreen = !TheGameSettings.Fullscreen;
            TheGameSettings.UpdateFullscreen();
            return;
        }

        if (event->key == SDLK_F3) {
            EncoreDebug::showDebug = !EncoreDebug::showDebug;
        }
    }

    rlImGuiPushKeyEvent(*event);
    if (ImGui::GetIO().WantCaptureKeyboard) {
        return;
    }

    if (OvershellMenu *menu =
            dynamic_cast<OvershellMenu *>(TheMenuManager.ActiveMenu.get())) {
        if (OvershellKeyboardInputCallback(menu, event)) {
            return;
        }
    }
    TheMenuManager.ActiveMenu->KeyboardInputCallback(event);
}

void gamepadStateCallback(Encore::ControllerEvent event) {
    // this is a noop for now TODO remove
}

double syncAudioTime;
double inputSafeUpdateTime = 0;
uint64_t syncSDLTicks;
double lastTranslatedTime = 0;

bool wantsCharacterInput;

std::vector<gpDPadTimes> gpHeldTime;

void SyncSDLWithAudio() {
    if (TheAudioManager.loadedStreams.empty()) {
        syncAudioTime = 0;
        syncSDLTicks = 0;
    }
    syncSDLTicks = SDL_GetTicksNS();
    syncAudioTime = TheSongTime.GetElapsedTime();
    inputSafeUpdateTime = syncAudioTime;
}

double SDLTimeToAudioTime(uint64_t ticks) {
    int64_t tickDelta = ticks - syncSDLTicks;
    double secondsDelta = (float)tickDelta * 0.000000001;
    lastTranslatedTime = syncAudioTime + secondsDelta;
    return lastTranslatedTime;
}
void fuckMe(int size) {
    gpHeldTime.resize(size + 2, {{-1,-1}, {-1,-1}});
}

ControllerBindingType DetectControllerType(SDL_JoystickID joypadID) {
    auto type = SDL_GetJoystickType(SDL_GetJoystickFromID(joypadID));
    char guidStr[33];
    SDL_GUIDToString(SDL_GetJoystickGUIDForID(joypadID), guidStr, 33);
    std::string guid = guidStr;
    if (OvershellMenu::hardcodedControllerTypes.contains(guid)) {
        return OvershellMenu::hardcodedControllerTypes.at(guid);
    }
    switch (type) {
    case SDL_JOYSTICK_TYPE_GUITAR:
        if (joypadID > 0) {
            if (SDL_GetJoystickVendorForID(joypadID) == 0x12ba && SDL_GetJoystickProductForID(joypadID) == 0x0100) {
                return GUITAR_GHPS3;
            }
        }
        return GUITAR;
    case SDL_JOYSTICK_TYPE_DRUM_KIT:
        return DRUMS;
    default:
        return PAD;
    }
}

// highkey only for up/down press

#define EVENTDIR(dir) outevent.channel == Encore::InputChannel::dir

std::unordered_map<SDL_JoystickID, std::pair<bool, bool> > ControllerTriggerState;
std::unordered_map<SDL_JoystickID, std::unordered_map<uint8_t, int16_t>> ControllerAxisState;
using namespace Encore;
ControllerEvent TranslateSDLEvent(SDL_Event *event) {
    ControllerEvent outevent = {};

    Player *player = ThePlayerManager.GetPlayerForJoystick(event->gbutton.which);
    ControllerBindingType bindingType = BIND_INVALID;
    if (player) {
        bindingType = player->bindingType;
    }
    if (event->type == SDL_EVENT_GAMEPAD_REMOVED) {
        outevent.channel = InputChannel::DISCONNECT;
        outevent.timestamp = SDLTimeToAudioTime(event->gbutton.timestamp);
        outevent.slot = event->gdevice.which;
    }
    if (bindingType == BIND_INVALID) {
        bindingType = DetectControllerType(event->gbutton.which);
    }
    if (TheMenuManager.ActiveMenu && TheMenuManager.ActiveMenu->UIInput && bindingType != GUITAR_6F) {
        bindingType = GUITAR;
    }

    if (event->type == SDL_EVENT_GAMEPAD_BUTTON_UP
        || event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        outevent.channel = InputChannel::INVALID;
        outevent.timestamp = SDLTimeToAudioTime(event->gbutton.timestamp);

        if (event->type == SDL_EVENT_GAMEPAD_BUTTON_UP)
            outevent.action = Action::RELEASE;
        else if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
            outevent.action = Action::PRESS;
        // Generic inputs
        switch (event->gbutton.button) {
        case (SDL_GAMEPAD_BUTTON_DPAD_UP):
            outevent.channel = InputChannel::STRUM_UP;
            break;
        case (SDL_GAMEPAD_BUTTON_DPAD_DOWN):
            outevent.channel = InputChannel::STRUM_DOWN;
            break;
        case (SDL_GAMEPAD_BUTTON_DPAD_RIGHT):
            outevent.channel = InputChannel::INPUT_RIGHT;
            break;
        case (SDL_GAMEPAD_BUTTON_DPAD_LEFT):
            outevent.channel = InputChannel::INPUT_LEFT;
            break;
        case (SDL_GAMEPAD_BUTTON_START):
            outevent.channel = InputChannel::PAUSE;
            break;
        case (SDL_GAMEPAD_BUTTON_BACK):
            outevent.channel = InputChannel::OVERDRIVE;
            break;
        }

        if (outevent.action == Action::PRESS) {
            double val = GetTime();
            if (EVENTDIR(STRUM_UP) || EVENTDIR(STRUM_DOWN)) {
                gpHeldTime.at(event->gbutton.which).first = { val, val };
            }
            if (EVENTDIR(INPUT_LEFT) || EVENTDIR(INPUT_RIGHT)) {
                gpHeldTime.at(event->gbutton.which).second = { val, val };
            }
        }
        if (outevent.action == Action::RELEASE) {
            double val = -1;
            if (EVENTDIR(STRUM_UP) || EVENTDIR(STRUM_DOWN)) {
                gpHeldTime.at(event->gbutton.which).first = { val, val };
            }
            if (EVENTDIR(INPUT_LEFT) || EVENTDIR(INPUT_RIGHT)) {
                gpHeldTime.at(event->gbutton.which).second = { val, val };
            }
        }

        switch (bindingType) {
        case GUITAR: {
            switch (event->gbutton.button) {
            case (SDL_GAMEPAD_BUTTON_SOUTH):
                outevent.channel = Encore::InputChannel::LANE_1;
                break;
            case (SDL_GAMEPAD_BUTTON_EAST):
                outevent.channel = Encore::InputChannel::LANE_2;
                break;
            case (SDL_GAMEPAD_BUTTON_NORTH):
                outevent.channel = Encore::InputChannel::LANE_3;
                break;
            case (SDL_GAMEPAD_BUTTON_WEST):
                outevent.channel = Encore::InputChannel::LANE_4;
                break;
            case (SDL_GAMEPAD_BUTTON_LEFT_SHOULDER):
                outevent.channel = Encore::InputChannel::LANE_5;
                break;
            }
            break;
        }
        case GUITAR_6F: {
            switch (event->gbutton.button) {
            case (SDL_GAMEPAD_BUTTON_SOUTH):
                outevent.channel = Encore::InputChannel::LANE_1;
                break;
            case (SDL_GAMEPAD_BUTTON_EAST):
                outevent.channel = Encore::InputChannel::LANE_2;
                break;
            case (SDL_GAMEPAD_BUTTON_NORTH):
                outevent.channel = Encore::InputChannel::LANE_3;
                break;
            case (SDL_GAMEPAD_BUTTON_WEST):
                outevent.channel = Encore::InputChannel::LANE_4;
                break;
            case (SDL_GAMEPAD_BUTTON_LEFT_SHOULDER):
                outevent.channel = Encore::InputChannel::LANE_5;
                break;
            case (SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER):
                outevent.channel = Encore::InputChannel::LANE_6;
                break;
            }
            break;
        }
        case GUITAR_GHPS3: {
            switch (event->gbutton.button) {
            case (SDL_GAMEPAD_BUTTON_SOUTH):
                outevent.channel = Encore::InputChannel::LANE_1;
                break;
            case (SDL_GAMEPAD_BUTTON_EAST):
                outevent.channel = Encore::InputChannel::LANE_2;
                break;
            case (SDL_GAMEPAD_BUTTON_NORTH):
                outevent.channel = Encore::InputChannel::LANE_4;
                break;
            case (SDL_GAMEPAD_BUTTON_WEST):
                outevent.channel = Encore::InputChannel::LANE_3;
                break;
            case (SDL_GAMEPAD_BUTTON_LEFT_SHOULDER):
                outevent.channel = Encore::InputChannel::LANE_5;
                break;
            }
            break;
        }
        case DRUMS: {
            switch (event->gbutton.button) {
            case (SDL_GAMEPAD_BUTTON_SOUTH):
                outevent.channel = Encore::InputChannel::LANE_5;
                break;
            case (SDL_GAMEPAD_BUTTON_EAST):
                outevent.channel = Encore::InputChannel::LANE_2;
                break;
            case (SDL_GAMEPAD_BUTTON_NORTH):
                outevent.channel = Encore::InputChannel::LANE_3;
                break;
            case (SDL_GAMEPAD_BUTTON_WEST):
                outevent.channel = Encore::InputChannel::LANE_4;
                break;
            case (SDL_GAMEPAD_BUTTON_LEFT_SHOULDER):
                outevent.channel = Encore::InputChannel::LANE_1;
                break;
            }
            break;
        }
        case PAD: {
            if (player->Part->archetype != Encore::RhythmEngine::ArchetypePad) {
                switch (event->gbutton.button) {
                case (SDL_GAMEPAD_BUTTON_LEFT_SHOULDER):
                    outevent.channel = Encore::InputChannel::LANE_2;
                    break;
                case (SDL_GAMEPAD_BUTTON_SOUTH):
                    outevent.channel = Encore::InputChannel::LANE_5;
                    break;
                case (SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER):
                    outevent.channel = Encore::InputChannel::LANE_3;
                    break;
                }
            } else {
                switch (event->gbutton.button) {
                case (SDL_GAMEPAD_BUTTON_DPAD_LEFT):
                    outevent.channel = Encore::InputChannel::LANE_1;
                    break;
                case (SDL_GAMEPAD_BUTTON_DPAD_UP):
                    outevent.channel = Encore::InputChannel::LANE_2;
                    break;
                case (SDL_GAMEPAD_BUTTON_DPAD_RIGHT):
                case (SDL_GAMEPAD_BUTTON_WEST):
                    outevent.channel = Encore::InputChannel::LANE_3;
                    break;
                case (SDL_GAMEPAD_BUTTON_NORTH):
                    outevent.channel = Encore::InputChannel::LANE_4;
                    break;
                case (SDL_GAMEPAD_BUTTON_EAST):
                    outevent.channel = Encore::InputChannel::LANE_5;
                    break;
                case (SDL_GAMEPAD_BUTTON_SOUTH):
                    outevent.channel = Encore::InputChannel::OVERDRIVE;
                    break;
                }
            }
            break;
        }
        }

    }
    if (event->type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        outevent.timestamp = SDLTimeToAudioTime(event->jaxis.timestamp);
        if (event->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTX) {
            outevent.channel = Encore::InputChannel::WHAMMY;
            outevent.axis =
                int(((float(event->gaxis.value) + 32768.0f) / 65535.0f) * 255.0f);
            if (bindingType == GUITAR_GHPS3) {
                outevent.axis = int(((float(event->gaxis.value)) / 32768.0f) * 255.0f);
            }
        }
        if (bindingType == PAD
            && player->Part->archetype != Encore::RhythmEngine::ArchetypePad) {
            if (ControllerTriggerState.find(event->gaxis.which)
                == ControllerTriggerState.end()) {
                ControllerTriggerState.insert({ event->gaxis.axis, { false, false } });
            }
            if (event->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) {
                if (event->gaxis.value > SDL_JOYSTICK_AXIS_MAX / 2
                    && !ControllerTriggerState[event->gaxis.which].first) {
                    ControllerTriggerState[event->gaxis.which].first = true;
                    outevent.channel = Encore::InputChannel::LANE_1;
                    outevent.action = Encore::Action::PRESS;
                } else if (ControllerTriggerState[event->gaxis.which].first) {
                    ControllerTriggerState[event->gaxis.which].first = false;
                    outevent.channel = Encore::InputChannel::LANE_1;
                    outevent.action = Encore::Action::RELEASE;
                }
            } else if (event->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
                if (event->gaxis.value > SDL_JOYSTICK_AXIS_MAX / 2
                    && !ControllerTriggerState[event->gaxis.which].second) {
                    ControllerTriggerState[event->gaxis.which].second = true;
                    outevent.channel = Encore::InputChannel::LANE_4;
                    outevent.action = Encore::Action::PRESS;
                } else if (ControllerTriggerState[event->gaxis.which].second) {
                    ControllerTriggerState[event->gaxis.which].second = false;
                    outevent.channel = Encore::InputChannel::LANE_4;
                    outevent.action = Encore::Action::RELEASE;
                }
            }


        }
        if (bindingType == GUITAR_6F) {
            if (!ControllerAxisState.contains(event->gaxis.which)) {
                ControllerAxisState.insert({event->gaxis.which, {}});
            }
            auto& axisMap = ControllerAxisState[event->gaxis.which];
            if (!axisMap.contains(event->gaxis.axis)) {
                axisMap.insert({event->gaxis.axis, 0});
            }
            auto prevValue = axisMap[event->gaxis.axis];
            int16_t curValue = event->gaxis.value;
            if (event->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
                // Bug that would require a greater refactor: If the strum axis goes from
                // up to down in 1 controller poll a release for the strum will not be
                // emitted.
                int hits = 0;
                if (prevValue > 16383 && curValue < 16383) {
                    outevent.channel = Encore::InputChannel::STRUM_DOWN;
                    outevent.action = Encore::Action::RELEASE;
                    hits++;
                }
                if (prevValue < -16383 && curValue > -16383) {
                    outevent.channel = Encore::InputChannel::STRUM_UP;
                    outevent.action = Encore::Action::RELEASE;
                    hits++;
                }
                if (prevValue < 16383 && curValue > 16383) {
                    outevent.channel = Encore::InputChannel::STRUM_DOWN;
                    outevent.action = Encore::Action::PRESS;
                    hits++;
                }
                if (prevValue > -16383 && curValue < -16383) {
                    outevent.channel = Encore::InputChannel::STRUM_UP;
                    outevent.action = Encore::Action::PRESS;
                    hits++;
                }
                if (hits > 1) {
                    Encore::Log::Warn("Unsupported double event");
                }
            }
            axisMap[event->gaxis.axis] = curValue;
        }
    }
    outevent.slot = event->gbutton.which;
    return outevent;
}

#define CHECK_BUTTON(sdlButton, icButton)                                                \
    if (SDL_GetGamepadButton(gp, sdlButton)) {                                           \
        event.channel = Encore::InputChannel::icButton;                                  \
    }

bool GetChannelFromHTime(SDL_Gamepad* gp, SDL_JoystickID gpid, hTime& ht, double time, int which) {

    if (ht.start < 0)
        return false;
    if (ht.start + 0.3 > time)
        return false;
    bool repeatMore = time - ht.start > 2;
    float repeatTime = repeatMore ? 0.025 : 0.05;
    if (ht.repeat + repeatTime > time)
        return false;
    ControllerEvent event;
    ht.repeat = time;
    event.timestamp = TheSongTime.GetElapsedTime();
    event.action = Action::REPEAT;
    event.slot = gpid;
    if (which == 0) {
        CHECK_BUTTON(SDL_GAMEPAD_BUTTON_DPAD_UP, STRUM_UP)
        else CHECK_BUTTON(SDL_GAMEPAD_BUTTON_DPAD_DOWN, STRUM_DOWN)
    } else if (which == 1) {
        CHECK_BUTTON(SDL_GAMEPAD_BUTTON_DPAD_LEFT, INPUT_LEFT)
        else CHECK_BUTTON(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, INPUT_RIGHT)
    }

    ProcessControllerEvent(event);
    return true;
}

void SendRepeatEvents() {
    int gpCount = 0;
    auto gamepads = SDL_GetGamepads(&gpCount);
    double time = GetTime();
    for (auto g = 0; g < gpCount; g++) {
        auto gpid = gamepads[g];
        auto gp = SDL_GetGamepadFromID(gpid);
        gpDPadTimes &pad = gpHeldTime.at(gpid);
        GetChannelFromHTime(gp, gpid, pad.first, time, 0);
        GetChannelFromHTime(gp, gpid, pad.second, time, 1);
    }
}

void ProcessControllerEvent(const Encore::ControllerEvent &event) {
    ZoneScoped;
    if (TheMenuManager.ActiveMenu) {
        if (OvershellMenu *menu =
                dynamic_cast<OvershellMenu *>(TheMenuManager.ActiveMenu.get())) {
            if (!QuitPrompt && menu->hasOvershell
                && OvershellControllerInputCallback(menu, event)) {
                return;
            }
        }
        if (!ScanningSongs)
            TheMenuManager.ActiveMenu->ControllerInputCallback(event);
    }
}

int controllerPollRate = 1000;

void PollControllers(std::stop_token token) {
    // Mapping for Xbox One guitars under the xone linux module
    SDL_AddGamepadMapping(
        "060074ae6f0e00004802000000010000,PDP Rock Band 4 Jaguar,a:b3,b:b4,y:b5,x:b6,leftshoulder:b7,back:b0,start:b1,guide:b2,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,rightx:a0"
    );
    SDL_SetEventEnabled(SDL_EVENT_GAMEPAD_UPDATE_COMPLETE, true);
    SDL_SetEventEnabled(SDL_EVENT_JOYSTICK_UPDATE_COMPLETE, true);

    while (!token.stop_requested()) {
        ZoneScopedN("Controller Poll Thread") auto start =
            std::chrono::high_resolution_clock::now();
        SDL_UpdateJoysticks();

        auto end = std::chrono::high_resolution_clock::now();
        auto span = std::chrono::milliseconds(1000 / controllerPollRate) - (end - start);
        {
            ZoneScopedN("Sleep") std::this_thread::sleep_for(span);
        }
    }
}