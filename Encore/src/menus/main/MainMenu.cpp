//
// Created by marie on 02/05/2024.
//

#include <functional>
#include <random>
#include <raylib.h>
#include <raygui.h>
#include <raymath.h>
#include "TheGame.h"
#include "../../assets.h"
#include "../../song/audio.h"
#include "../../old/lerp.h"
#include "MainMenu.h"

#include "SongSelectMenu.h"

#include <variant>

#include "imgui.h"
#include "../menu.h"
#include "../util/uiUnits.h"
#include "../util/locale/Locale.h"
#include "../../song/songlist.h"
#include "menus/util/ButtonActionRegistry.h"
#include "menus/util/Jukebox.h"
#include "SDL3/SDL_misc.h"
#include "menus/settings/SettingsMenu.h"
#include "song/ArtLoader.h"
#include "song/OpenSource.h"
#include "menus/util/GameMenu.h"
#include "menus/util/TextDisplay.h"
#include "../MenuManager.h"
#include "../../settings/settings.h"
#include "users/playerManager.h"


const float Width = (float)GetRenderWidth();
const float Height = (float)GetRenderHeight();

bool randomSongChosen = false;


Assets &menuAss = Assets::getInstance();
SongList &songListMenu = TheSongList;
Encore::Jukebox TheGameJukebox;
MainMenu TheGameMenu;
int MainMenu::logoInt = 0;




void MainMenu::ChooseSplashText(std::filesystem::path directory) {
    auto splashes = Encore::Locale::GetLocaleList("mainMenu.splashes");
    // Gonna do some incredibly dumb bullshit for the Steam exclusive splashes. Sorry!
#ifdef STEAM
    Encore::LocaleList ownedSplashes = *splashes;
    splashes = &ownedSplashes;
    auto steamSplashes = Encore::Locale::GetLocaleList("mainMenu.steamOnlySplashes");
    for (auto& splash : *steamSplashes) {
        ownedSplashes.push_back(splash);
    }
#endif
    if (splashes->empty()) {
        return;
    }

    std::random_device seed;
    std::mt19937 prng(seed());
    std::string line, result;
    std::uniform_int_distribution<> dist(0, splashes->size()-1);
    int selection = dist(prng);
    SplashString = splashes->at(selection);
    if (selection == Encore::Locale::GetLocaleList("mainMenu.splashes")->size()) {
        SplashString += TheGameRPC.GetSteamNickname() + "!";
    }
    std::cout << result << std::endl;
}

int ChooseRandomLogo() {
    std::random_device seed;
    std::minstd_rand prng(seed());
    std::uniform_int_distribution<> dist(0, 3);
    return dist(prng);
}

void MainMenu::Load() {
    std::filesystem::path directory = GetPrevDirectoryPath(GetApplicationDirectory());
    ChooseSplashText(directory);
    {
        quitMenu.CreateOption<SimpleMenu::FuncOption>(Encore::Locale::Localize("mainMenu.quit"), []() {
            game.shouldQuit = true;
            Encore::Log::Info("Quitting...");
        });
        quitMenu.CreateOption<SimpleMenu::FuncOption>(Encore::Locale::Localize("generic.cancel"), [this]() {
            QuitPrompt = false;
            quitMenuOpen = false;
        });
    }
    if (GameMenu::FirstMainMenuBoot) {
        TheGameJukebox.FirstLoad();
        GameMenu::FirstMainMenuBoot = false;
    } else {
        TheGameJukebox.StartPlayback();
    };
    if (!mainMenuSet.PollLoaded()) {
        mainMenuSet.StartLoad();
    }
    buttReg.buttMap.clear();
    NEWBUTTONACTION2(buttReg, LANE_1, "generic.confirm", {
        if (_action != Encore::Action::PRESS) return;
        switch (ControllerSelected) {
        case 0:
            GotoSongSelect();
            break;
        case 1:
            TheMenuManager.CreateAndSwitchMenu<SettingsMenu>();
            break;
        case 2:
            for (int p = 0; p < ThePlayerManager.ActivePlayers.size(); p++) {
                if (OvershellState[p] == OS_ATTRACT && ThePlayerManager.ActivePlayers.at(p))
                    ThePlayerManager.RemoveActivePlayer(p);
            }
            break;
        }
    })
    logoInt = ChooseRandomLogo();
    NEWBUTTONACTION2(buttReg, STRUM_UP, "generic.confirm", {
        if (_action == Encore::Action::RELEASE) return;
        ControllerSelected -= 1;
        if (ControllerSelected < 0) ControllerSelected = 0;
    }, false)
    NEWBUTTONACTION2(buttReg, STRUM_DOWN, "generic.confirm", {
        if (_action == Encore::Action::RELEASE) return;
        ControllerSelected += 1;
        if (ControllerSelected > 2) ControllerSelected = 2;
    }, false)
    //NEWBUTTONACTION2(buttReg, LANE_2, "Drop Out", {
    //    if (_action != Encore::RhythmEngine::Action::PRESS) return;
    //    slot -= 1;
    //    if (slot == -1) return;
    //    ThePlayerManager.RemoveActivePlayer(slot);
    //})
}
void MainMenu::KeyboardInputCallback(SDL_KeyboardEvent* event) {
    if (ThePlayerManager.PlayersActive == 0) {
        if (event->key == SDLK_RETURN) {
            OvershellState[0] = OS_PLAYER_SELECTION;
        }
    }
    if (event->key == SDLK_ESCAPE) {
        quitMenuOpen = true;
        QuitPrompt = true;
    }
}
void MainMenu::ControllerInputCallback(Encore::ControllerEvent event) {
    int curSlot = 0;
    if (ThePlayerManager.GetPlayerForJoystick(event.slot)) {
        curSlot = ThePlayerManager.GetPlayerForJoystick(event.slot)->ActiveSlot;
    }
    if (ThePlayerManager.PlayersActive == 0) {
        if (quitMenuOpen) {
            quitMenu.Input(event); return;
        }
        if (event.channel == Encore::InputChannel::LANE_2 && event.action == Encore::Action::PRESS) {
            quitMenuOpen = true;
            QuitPrompt = true;
            return;
        }
    }
    buttReg.HandleInput(event);
}

std::string version = ENCORE_VERSION;
std::string branch = GIT_BRANCH;
std::string build = GIT_COMMIT_HASH;

void DrawWarning(Vector2 pos, Vector2 size) {
    // this was nasty but i wanted to do this anyways
    std::string WindowName = "encore " + version + "-" + branch + ":" + build;
    ImGui::SetNextWindowPos({pos.x, pos.y}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({size.x, size.y});
    if (ImGui::Begin(WindowName.c_str(), 0, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse)) {
        ImGui::PushTextWrapPos();
        ImGui::TextColored({1, 0, 0, 1}, "%s", LOCALIZE("mainMenu.warning.warning").toChar());
        ImGui::Text("%s", LOCALIZE("mainMenu.warning.info1").toChar());
        //ImGui::Text("How the game is presented to you RIGHT NOW is not representative of the game's final state.");
        ImGui::Text("%s", LOCALIZE("mainMenu.warning.info2").toChar());
        ImGui::NewLine();
        ImGui::TextColored({1, 1, 0, 1}, "%s", LOCALIZE("mainMenu.warning.debug1").toChar());
        ImGui::Text("%s", LOCALIZE("mainMenu.warning.debug2").toChar());
        ImGui::NewLine();
        ImGui::Text("%s", LOCALIZE("mainMenu.warning.bulletList.header").toChar());
        static auto bulletText = [](const char* text) {
            ImGui::Bullet();
            ImGui::Text("%s", text);
        };
        bulletText(LOCALIZE("mainMenu.warning.bulletList.dsMode").toChar());
        bulletText(LOCALIZE("mainMenu.warning.bulletList.instType").toChar());
        bulletText(LOCALIZE("mainMenu.warning.bulletList.songPaths").toChar());
        bulletText(LOCALIZE("mainMenu.warning.bulletList.FUCKCHARTFILES").toChar());
        bulletText(LOCALIZE("mainMenu.warning.bulletList.support").toChar());
        ImGui::Indent();
        if (ImGui::TextLink(LOCALIZE("mainMenu.warning.bulletList.github").toChar())) {
            SDL_OpenURL("https://github.com/Encore-Developers/Encore");
        }
        if (ImGui::TextLink(LOCALIZE("mainMenu.warning.bulletList.discord").toChar())) {
            SDL_OpenURL("https://discord.gg/GhkgVUAC9v");
        }
        ImGui::Unindent();
        ImGui::NewLine();
        ImGui::Text("%s", LOCALIZE("mainMenu.warning.addendum").toChar());
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
}

void MainMenu::DrawMiniMTVOverlay(unsigned char alpha, Vector2 pos)
{
    const auto sourceTex = TheSourceIcons[TheSongList.curSong->source]->GetTexture();
    float TitleFontSize = Units::hinpct(0.0425f * 0.75f);
    float TitleFontOffset = (TitleFontSize * 1.25f);

    Encore::Text::DrawText(ASSET(josefinSansBold), TheSongList.curSong->title,
                           {pos.x, pos.y}, TitleFontSize,
                           {255, 255, 255, alpha}, RIGHT);
    Encore::Text::DrawText(ASSET(josefinSansBoldItalic), TheSongList.curSong->artist + ", " + TheSongList.curSong->releaseYear,
                           {pos.x - TitleFontOffset, pos.y + TitleFontOffset}, TitleFontSize * 0.85f,
                           {200, 200, 200, alpha}, RIGHT);
    DrawTexturePro(sourceTex, {0,0, (float)sourceTex.width, (float)sourceTex.height},
                   {pos.x - TitleFontSize, pos.y + TitleFontSize, TitleFontSize, TitleFontSize}, {0,0}, 0,
                   {255, 255, 255, alpha}

    );
}

void MainMenu::AttractScreen() {
    float SplashFontSize = Units::hinpct(0.03f);
    float SplashHeight =
        MeasureTextEx(menuAss.josefinSansItalic, SplashString.c_str(), SplashFontSize, 0)
            .y;
    float SplashWidth =
        MeasureTextEx(menuAss.josefinSansItalic, SplashString.c_str(), SplashFontSize, 0)
            .x;
    Color accentColor =
        ColorBrightness(ColorContrast(Color { 255, 0, 255, 128 }, -0.125f), -0.25f);

    float SongFontSize = Units::hinpct(0.03f);

    Vector2 StringBox = { Units::wpct(0.01f), Units::hpct(0.2125f) };
    DrawRectangle(0, 0, GetRenderWidth(), GetRenderHeight(), Color { 0, 0, 0, 128 });

    float LogoHeight = Units::winpct(0.1f);
    float LogoWidth = Units::winpct(0.48f);
    Vector2 GreetSplashPos = { Units::wpct(0.5f) - (SplashWidth / 2),
                               Units::hpct(0.36f) + LogoHeight };
    Rectangle LogoRect = {
        Units::wpct(0.5f) - (LogoWidth / 2), Units::hpct(0.35f), LogoWidth, LogoHeight
    };

    DrawTextEx(
        ASSET(josefinSansItalic),
        SplashString.c_str(),
        GreetSplashPos,
        SplashFontSize,
        0,
        WHITE
    );
    std::string hint = LOCALIZE("mainMenu.hint");
    float HintWidth = MeasureTextEx(menuAss.rubik, hint.c_str(), SplashFontSize, 0).x;
    Vector2 HintPos = { Units::wpct(0.5f) - (HintWidth / 2), Units::hpct(0.5f) + LogoHeight };
    DrawTextEx(menuAss.rubik, hint.c_str(), HintPos, SplashFontSize, 0, WHITE);
    switch (logoInt) {
        case (1): {
            ASSET(encorePrideLogo).Draw(LogoRect, WHITE);
            break;
        }
        case (2): {
            ASSET(encoreTransLogo).Draw(LogoRect, WHITE);
            break;
        }
        case (0):
        default: {
            ASSET(encoreWhiteLogo).Draw(LogoRect, WHITE);
            break;
        }
    }
    //DrawTexturePro(
    //    menuAss.encoreWhiteLogo,
    //    { 0,
    //      0,
     //     (float)menuAss.encoreWhiteLogo.width,
    //      (float)menuAss.encoreWhiteLogo.height },
    //    LogoRect,
    //    { 0, 0 },
    //    0,
    //    WHITE
    //);
    if (TheGameJukebox.streamsLoaded) {

        auto easeInOut = getEasingFunction(EaseInOutSine);
        if (TheAudioManager.GetMusicTimePlayed() > 5) {
            TitleAnimTimer -= GetFrameTime() * 2;
            if (TitleAnimTimer < 0) TitleAnimTimer = 0;
        } else {
            TitleAnimTimer += GetFrameTime() * 2;
            if (TitleAnimTimer > 1) TitleAnimTimer = 1;
        }
        unsigned char Alpha = 96 + (easeInOut(TitleAnimTimer) * 159);
        float TitleFontSize = Units::hinpct(0.0425f * 0.75f);
        float TitleFontOffset = (TitleFontSize * 1.25f);
        float topOfVocalBar = GetRenderHeight() - Units::hpct(0.13f) - (TitleFontOffset * 2);
        DrawMiniMTVOverlay(Alpha, {Units::wpct(0.99f),topOfVocalBar});
    }
    DrawOvershell();

    DrawWarning({float(GetRenderWidth()) - 500, 0}, {500, 650});
}
void MainMenu::GotoSongSelect() {
    TheGameJukebox.UnloadStreams();
    // GameMenu::streamsLoaded = false;
    // streamsPaused = false;
    for (auto &entry : TheSongList.listMenuEntries) {
        if (entry.song) {
            entry.titleScrollTime = GetTime();
            entry.titleTextWidth = menuAss.MeasureTextRubik(entry.song->title.c_str(), 24);
            entry.artistScrollTime = GetTime();
            entry.artistTextWidth = menuAss.MeasureTextRubik(entry.song->artist.c_str(), 20);
        }
    }
    TheMenuManager.CreateAndSwitchMenu<SongSelectMenu>();
}
void MainMenu::MainMenuScreen() {
    std::filesystem::path directory = GetPrevDirectoryPath(GetApplicationDirectory());
    float SplashFontSize = Units::hinpct(0.03f);
    float SplashHeight =
        MeasureTextEx(menuAss.josefinSansItalic, SplashString.c_str(), SplashFontSize, 0)
            .y;
    float SplashWidth =
        MeasureTextEx(menuAss.josefinSansItalic, SplashString.c_str(), SplashFontSize, 0)
            .x;
    Color accentColor =
        ColorBrightness(ColorContrast(Color { 255, 0, 255, 128 }, -0.125f), -0.25f);

    float SongFontSize = Units::hinpct(0.03f);

    Vector2 StringBox = { Units::wpct(0.01f), Units::hpct(0.2125f) };
    DrawRectangle(0, 0, GetRenderWidth(), GetRenderHeight(), Color { 0, 0, 0, 128 });

    GameMenu::DrawTopOvershell(0.2f);
    GameMenu::DrawTopBarText(false, false);
    float logoHeight = Units::hinpct(0.15f);
    float logoWidth = (float(ASSET(encoreWhiteLogo).width) / float(ASSET(encoreWhiteLogo).height)) * logoHeight;
    DrawRectangle(0, Units::hpct(0.2f), Units::LeftSide, Units::hinpct(0.05f), accentColor);
    DrawRectangleGradientH(
        Units::LeftSide,
        Units::hpct(0.2f),
        SplashWidth + Units::winpct(0.1f),
        Units::hinpct(0.05f),
        accentColor,
        Color { 0, 0, 0, 0 }
    );

    DrawTextEx(
        menuAss.josefinSansItalic, SplashString.c_str(), StringBox, SplashFontSize, 0, WHITE
    );

    Rectangle LogoRect = { Units::LeftSide + Units::winpct(0.01f), Units::hpct(0.035f), logoWidth, logoHeight };
    switch (logoInt) {
    case (1): {
        ASSET(encorePrideLogo).Draw(LogoRect, WHITE);
        break;
    }
    case (2): {
        ASSET(encoreTransLogo).Draw(LogoRect, WHITE);
        break;
    }
    case (0):
    default: {
        ASSET(encoreWhiteLogo).Draw(LogoRect, WHITE);
        break;
    }
    }
    auto DrawButtonGradient =  [](Rectangle _pos, Color _color) {
        DrawRectangle(0, _pos.y, _pos.x, _pos.height, _color);
        DrawRectangleGradientH(
            _pos.x,
            _pos.y,
            _pos.width,
            _pos.height,
            _color,
            Color { 0, 0, 0, 0 }
            );
    };
    GuiSetStyle(BUTTON, BASE_COLOR_NORMAL, 0x00000000);
    GuiSetStyle(BUTTON, BASE_COLOR_FOCUSED, 0x00000000);
    GuiSetStyle(BUTTON, BASE_COLOR_PRESSED, 0x00000000);
    GuiSetStyle(BUTTON, BORDER_COLOR_NORMAL, 0x00000000);
    GuiSetStyle(BUTTON, BORDER_COLOR_FOCUSED, 0x00000000);
    GuiSetStyle(BUTTON, BORDER_COLOR_PRESSED, 0x00000000);
    GuiSetStyle(DEFAULT, BACKGROUND_COLOR, 0x00000000);
    if (GuiButton({ 0, Units::hpct(0.8f), Units::LeftSide + SplashWidth, Units::hpct(0.05f) }, "") && !isOSOpen()) {
        ChooseSplashText(directory);
    }
    float LeftMMButton = Units::wpct(0.03f);
    Color color = {170, 170, 170, 255};
    float MainMenuButtonTopLeft = Units::hpct(0.3f);
    Rectangle pos = {LeftMMButton, MainMenuButtonTopLeft, Units::winpct(0.35), Units::hinpct(0.08f)};
    // Look. I'll admit this isnt the best thing I couldve done.
    // But I dont think any more unnecessary work should be needed for this.
    // It's three fucking buttons for crying out loud. What more should i do?
    // I mean i *guess* this could be shared with the Settings menus but. meh
    // i already have the settings menu to wrangle with
    if (!TheSongList.songs.empty()) {
        if (GuiButton(pos, "") && !isOSOpen()) {
            GotoSongSelect();
        }
        if (CheckCollisionPointRec(GetMousePosition(), pos) || ControllerSelected == 0) {
            DrawButtonGradient(pos, accentColor);
            color = WHITE;
        }
        Encore::Text::lDrawText(ASSET(redHatDisplayBlack), "generic.play", {pos.x, pos.y}, pos.height, color, LEFT);
    } else {
        Encore::Text::lDrawText(ASSET(redHatDisplayBlack), "mainMenu.invalidCache", {pos.x, pos.y}, pos.height, RED, LEFT);
    }

    {
        color = {170, 170, 170, 255};
        pos.y += Units::hinpct(0.09f);

        if (GuiButton(pos, "") && !isOSOpen()) {
            TheMenuManager.CreateAndSwitchMenu<SettingsMenu>();
        }
        if (CheckCollisionPointRec(GetMousePosition(), pos) || ControllerSelected == 1) {
            DrawButtonGradient(pos, accentColor);
            color = WHITE;
        }
        Encore::Text::lDrawText(ASSET(redHatDisplayBlack), "mainMenu.options", {pos.x, pos.y}, pos.height, color, LEFT);
    }

    {
        pos.y += Units::hinpct(0.09f);
        color = {170, 170, 170, 255};
        if (CheckCollisionPointRec(GetMousePosition(), pos) || ControllerSelected == 2) {
            DrawButtonGradient(pos, accentColor);
            color = WHITE;
        }
        if (GuiButton(pos, "") && !isOSOpen()) {
            // goes back to attract
            for (int p = 0; p < ThePlayerManager.ActivePlayers.size(); p++) {
                // Checking for OS_ATTRACT here will result in strange behavior
                // but it's better than a crash
                // TODO: can we kill this button?
                // Yes.
                if (OvershellState[p] == OS_ATTRACT && ThePlayerManager.ActivePlayers.at(p))
                    ThePlayerManager.RemoveActivePlayer(p);
            }
            TitleAnimTimer = 1;
        }
        Encore::Text::lDrawText(ASSET(redHatDisplayBlack), "mainMenu.quit", {pos.x, pos.y}, pos.height, color, LEFT);
    }

    if (GuiButton(
            { (float)GetRenderWidth() - 60,
              (float)GetRenderHeight() - Units::hpct(0.15f) - 60,
              60,
              60 },
            ""
        )) {
        OpenURL("https://github.com/Encore-Developers/Encore");
    }

    if (GuiButton(
            { (float)GetRenderWidth() - 120,
              (float)GetRenderHeight() - Units::hpct(0.15f) - 60,
              60,
              60 },
            ""
        )) {
        OpenURL("https://discord.gg/GhkgVUAC9v");
    }

    GuiSetFont(menuAss.rubik);
    DrawTextureEx(
        menuAss.github,
        { (float)GetRenderWidth() - 54, (float)GetRenderHeight() - 54 - Units::hpct(0.15f) },
        0,
        0.2,
        WHITE
    );
    DrawTextureEx(
        menuAss.discord,
        { (float)GetRenderWidth() - 113, (float)GetRenderHeight() - 48 - Units::hpct(0.15f) },
        0,
        0.075,
        WHITE
    );
    if (TheGameJukebox.streamsLoaded) {
        Vector2 TitleSize = MeasureTextEx(
            menuAss.rubikBoldItalic, TheSongList.curSong->title.c_str(), SongFontSize, 0
        );
        Vector2 ArtistSize = MeasureTextEx(
            menuAss.rubikItalic, TheSongList.curSong->artist.c_str(), SongFontSize, 0
        );

        Vector2 SongTitleBox = { Units::RightSide - Units::hinpct(0.13f),
                                 Units::hpct(0.2f) - Units::hinpct(0.131f) };
        DrawMiniMTVOverlay(255, SongTitleBox);
        // SongTitleBox.x = SongTitleBox.x - Units::hinpct(0.12f);
        // SongArtistBox.x = SongArtistBox.x - Units::hinpct(0.12f);
        // DrawTextEx(
        //     menuAss.rubikBoldItalic,
        //     TheSongList.curSong->title.c_str(),
        //     SongTitleBox,
        //     SongFontSize,
        //     0,
        //     WHITE
        // );
        // DrawTextEx(
        //     menuAss.rubikItalic,
        //     TheSongList.curSong->artist.c_str(),
        //     SongArtistBox,
        //     SongFontSize,
        //     0,
        //     WHITE
        // );

        float played = TheAudioManager.GetMusicTimePlayed();
        float length = TheAudioManager.GetMusicTimeLength();
        DrawRectangle(
            0,
            Units::hpct(0.2f) - Units::hinpct(0.01f),
            Remap(played, 0, length, 0, GetRenderWidth()),
            Units::hinpct(0.005f),
            SKYBLUE
        );

        GuiSetStyle(BUTTON, BORDER_WIDTH, 0);
        if (GuiButton(
                { Units::RightSide - Units::hinpct(0.12f),
                  Units::hpct(0.2f) - Units::hinpct(0.1f) - Units::hinpct(0.031f),
                  Units::hinpct(0.06f),
                  Units::hinpct(0.06f) },
                TheGameJukebox.playing ? "||" : ">"
            )) {
            TheGameJukebox.TogglePlayback();
        }
        if (GuiButton(
                { Units::RightSide - Units::hinpct(0.06f),
                  Units::hpct(0.2f) - Units::hinpct(0.1f) - Units::hinpct(0.031f),
                  Units::hinpct(0.06f),
                  Units::hinpct(0.06f) },
                ">>"
            )) {
            TheGameJukebox.SkipSong();
            albumArtLoaded = false;
        }
        GuiSetStyle(BUTTON, BORDER_WIDTH, 2);
    } else {
        Vector2 TitleSize =
            MeasureTextEx(menuAss.rubikBoldItalic, LOCALISE("mainMenu.noSongLoaded"), SongFontSize, 0);
        Vector2 ArtistSize = MeasureTextEx(menuAss.rubikItalic, "", SongFontSize, 0);

        Vector2 SongTitleBox = { Units::RightSide - TitleSize.x - Units::winpct(0.01f),
                                 Units::hpct(0.2f) - Units::hinpct(0.1f) - (TitleSize.y * 1.1f) };
        Vector2 SongArtistBox = { Units::RightSide - ArtistSize.x - Units::winpct(0.01f),
                                  Units::hpct(0.2f) - Units::hinpct(0.1f) };
        DrawTextEx(
            menuAss.rubikBoldItalic, LOCALISE("mainMenu.noSongLoaded"), SongTitleBox, SongFontSize, 0, WHITE
        );
        DrawTextEx(menuAss.rubikItalic, "", SongArtistBox, SongFontSize, 0, WHITE);
    }
    buttReg.DrawPrompts(isOSOpen());
    DrawOvershell();

    DrawWarning({GetRenderWidth() - 520.0f, Units::hpct(0.2f)}, {500, 650});
}
// this is really nasty shit as far as im concerned please dont think about it too much
void MainMenu::Draw() {
    TheGameJukebox.Update();

    GameMenu::DrawAlbumArtBackground();


    if (ThePlayerManager.PlayersActive == 0) {
        AttractScreen();
    } else {
        MainMenuScreen();
    }
    if (quitMenuOpen) {
        Color light = {0x25, 0x25, 0x40, 0xff};
        Color bg = {0x18, 0x18, 0x27, 0xff};
        Color warn = {0x99, 0x00, 0x00, 0xAA};
        quitMenu.bgColor = light;
        quitMenu.displayParams.Fnt(ASSET(rubik)).Size(Units::hinpct(0.03f)).Align(CENTER);
        quitMenu.displayParams.Padding(Units::hinpct(0.01f), Units::hinpct(0.01f));
        auto width = Units::hinpct(0.5f);
        auto height = Units::hinpct(0.2f);
        auto x = Units::wpct(0.5)-width/2.0f;
        auto y = Units::hpct(0.5)-height/2.0f;
        DrawRectangleRounded({x-2, y-2, width+4, height + Units::hinpct(0.01) + 4}, 0.1, 4, light);
        DrawRectangleRounded({x, y, width, height + Units::hinpct(0.01)}, 0.1, 4, bg);
        Encore::TextDisplay exit(ASSET(rubik), Units::hinpct(0.035));
        exit.Pos(x, y + Units::hinpct(0.025)).Bounds(width, height - Units::hinpct(0.1)).Align(CENTER).Padding({Units::hinpct(0.01f), Units::hinpct(0.01f)}).lDrawText("mainMenu.quitGame");
        quitMenu.displayParams.Pos(x, y + Units::hinpct(0.1)).Bounds(width, height);
        quitMenu.Draw();
        BeginBlendMode(BLEND_MULTIPLIED);
        DrawRectangleRec({x, y + Units::hinpct(0.1), width, height - Units::hinpct(0.15)}, warn);
        EndBlendMode();
    }
}
bool AlbumArtLoadingStuff = false;
// sentenced to

void GameMenu::DrawFPS(int posX, int posY) {
    Color color = LIME; // Good FPS
    int fps = GetFPS();

    if ((fps < 45) && (fps >= 15))
        color = ORANGE; // Warning FPS
    else if (fps < 20)
        color = RED; // Low FPS

    DrawTextEx(
        menuAss.josefinSansItalic,
        TextFormat("%2i FPS", fps),
        { (float)posX, (float)posY },
        Units::hinpct(0.025f),
        0,
        color
    );
}