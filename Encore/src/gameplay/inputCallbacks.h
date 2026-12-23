//
// Created by maria on 17/12/2024.
//

#ifndef INPUTCALLBACKS_H
#define INPUTCALLBACKS_H
#include "SDL3/SDL_events.h"
#include "users/player.h"

#include <functional>
#include <thread>
#include <vector>
#include <mutex>

#include "util/Input.h"

// what to check when a key changes states (what was the change? was it pressed? or
// released? what time? what window? were any modifiers pressed?)
struct hTime {
    double start;
    double repeat;
};

struct gpDPadTimes : std::pair<hTime, hTime> {
    gpDPadTimes(hTime first, hTime second) {
        this->first = first;
        this->second = second;
    }
};

void keyCallback(SDL_KeyboardEvent* event);
void gamepadStateCallback(Encore::ControllerEvent event);
void SyncSDLWithAudio();
void SendRepeatEvents();
bool GetChannelFromHTime(SDL_Gamepad* gp, SDL_JoystickID gpid, hTime& ht, double time, int which);
double SDLTimeToAudioTime(uint64_t ticks);
ControllerBindingType DetectControllerType(SDL_JoystickID joypadID);

void fuckMe(int size);


extern double syncAudioTime;
extern double inputSafeUpdateTime;
extern uint64_t syncSDLTicks;

extern double lastTranslatedTime;
extern int controllerPollRate;

extern bool wantsCharacterInput;

void PollControllers(std::stop_token token);

#define MAX_EVENTS 2000

void ProcessControllerEvent(const Encore::ControllerEvent &event);
Encore::ControllerEvent TranslateSDLEvent(SDL_Event *event);
#endif //INPUTCALLBACKS_H
