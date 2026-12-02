//
// Created by marie on 02/05/2024.
//

#include "assets.h"
#include <filesystem>
#include "raygui.h"
#include "song/audio.h"
#include "tracy/Tracy.hpp"
#include "tracy/TracyC.h"
#include "util/enclog.h"
#include "external/glad.h"

#include <fstream>
#include <iostream>

class Assets;
class Asset;

Assets TheAssets; // This is the single instance

const char *AssetStateName(AssetState state) {
    switch (state) {
    case UNLOADED:
        return "UNLOADED";
    case LOADING:
        return "LOADING";
    case PREFINALIZED:
        return "PREFINALIZED";
    case LOADED:
        return "LOADED";
    }
    return "INVALID";
}

Assets &Assets::getInstance() {
    return TheAssets;
}

void Asset::CheckForFetch() {
    switch (state) {
    case UNLOADED: {
        ZoneScopedN("Asset Main Thread Load")
        Load();
        Encore::Log::Warn("Asset {} was fetched before it was loaded. Loading immediately on main thread...", id);
        if (state == PREFINALIZED) {
            // TODO: Don't duplicate this logic
            Encore::Log::Info("Finalizing asset {}...", id);
            Finalize();
        }
    }
    break;
    case LOADING: {
            ZoneScopedN("Asset Finalize Waiting")
            Encore::Log::Warn("Asset {} was fetched before it was loaded. Blocking until it is loaded...", id);
            while (state == LOADING) {
            } // spin spin spin
            if (state == PREFINALIZED) {
                Encore::Log::Info("Finalizing asset {}...", id);
                Finalize();
            }
        }
        break;
    case PREFINALIZED:
        Encore::Log::Info("Finalizing asset {}...", id);
        Finalize();
        break;
    default: ;
    }
}

void Asset::SetAssetParent(Asset *newParent) {
    parent = newParent;
    DelistAsset();
}

void Asset::DelistAsset() {
    for (auto iter = TheAssets.assets.begin(); iter != TheAssets.assets.end(); ++iter) {
        auto asset = *iter;
        if (asset == this) {
            TheAssets.assets.erase(iter);
            break;
        }
    }
}

Asset::~Asset() {
    DelistAsset();
}

Asset::Asset(const std::string &id) {
    this->id = id;
    TheAssets.assets.push_back(this);
}

void Asset::StartLoad() {
    ZoneScoped;
    ZoneNameF("Start Load %s", id.c_str());
    if (state == UNLOADED) {
        state = LOADING;
        //loadingThread = std::thread([this]() { TracyCSetThreadName(TextFormat("Asset Load Thread: %s", id.c_str())); this->Load(); });
        TheAssets.loadingPool.SubmitTask([this]() {ZoneScoped; ZoneNameF("Load %s", id.c_str()); this->Load();});
        //loadingThread.detach();
        //Encore::EncoreLog(LOG_INFO, TextFormat("Loading asset %s...", id.c_str()));
    }
}

void Asset::LoadImmediate() {
    Load();
}

void FileAsset::LoadFile() {
    ZoneScoped
    std::ifstream file(GetPath(), std::ios::binary | std::ios::ate);
    fileSize = file.tellg();
    int realFileSize = fileSize;
    if (addNullTerminator)
        fileSize++;
    file.seekg(0, std::ios::beg);

    fileBuffer = (char *)malloc(fileSize);
    file.read(fileBuffer, realFileSize);
    file.close();
    if (addNullTerminator)
        fileBuffer[fileSize - 1] = '\0';
}

void FileAsset::FreeFileBuffer() {
    if (fileBuffer != nullptr) {
        free(fileBuffer);
        fileBuffer = nullptr;
    }
}

const std::filesystem::path FileAsset::GetBaseDirectory() {
    return TheAssets.getDirectory();
}

void FileAsset::Load() {
    LoadFile();
    state = LOADED;
}

void FileAsset::Unload() {
    FreeFileBuffer();
    state = UNLOADED;
}

size_t FileAsset::GetFileSize() {
    CheckForFetch();
    return fileSize;
}

char *FileAsset::FetchRaw() {
    CheckForFetch();
    return fileBuffer;
}

void LegacyModelAsset::Finalize() {
    model = LoadModel(
        reinterpret_cast<const char *>(
            (TheAssets.getDirectory() / id).generic_u8string().c_str()
        )
    );
    postFinalizeFunc(&model);
    state = LOADED;
}

void LegacyModelAsset::Unload() {
    UnloadModel(model);
    state = UNLOADED;
}

void ShaderAsset::Load() {
    AssetSet code = {};
    if (fragmentCode)
        code.AddAsset(fragmentCode);
    if (vertexCode)
        code.AddAsset(vertexCode);
    code.LoadImmediate();
    state = PREFINALIZED;
}

void ShaderAsset::Finalize() {
    const char *fragString = fragmentCode ? fragmentCode->FetchRaw() : nullptr;
    const char *vertString = vertexCode ? vertexCode->FetchRaw() : nullptr;
    shader = LoadShaderFromMemory(vertString, fragString);
    for (auto &uniform : uniformPositions) {
        uniform.second = GetShaderLocation(shader, uniform.first.c_str());
        if (uniform.second == -1) {
            Encore::Log::Warn("Shader {} has uniform {} defined in assets.h but is not present in shader source code", id, uniform.first);
        }
    }
    auto trackGlobals = glGetUniformBlockIndex(shader.id, "TrackGlobals");
    if (trackGlobals != -1) {
        glUniformBlockBinding(shader.id, trackGlobals, 2);
    }
    if (postFinalizeFunc)
        postFinalizeFunc(&shader);
    state = LOADED;
}

void ShaderAsset::SetUniform(const std::string &uniformName, float value) {
    SetUniform(uniformName, &value, SHADER_UNIFORM_FLOAT);
}

void ShaderAsset::SetUniform(const std::string &uniformName, Color value) {
    Vector4 vec4 = {
        value.r / 255.0f, value.g / 255.0f, value.b / 255.0f, value.a / 255.0f
    };
    SetUniform(uniformName, &vec4, SHADER_UNIFORM_VEC4);
}

void ShaderAsset::SetUniform(const std::string &uniformName, Vector4 value) {
    SetUniform(uniformName, &value, SHADER_UNIFORM_VEC4);
}

void ShaderAsset::SetUniform(const std::string &uniformName, Vector2 value) {
    SetUniform(uniformName, &value, SHADER_UNIFORM_VEC2);
}

void ShaderAsset::SetUniform(const std::string &uniformName, Vector3 value) {
    SetUniform(uniformName, &value, SHADER_UNIFORM_VEC3);
}

void ShaderAsset::SetUniform(const std::string &uniformName, Texture2D value) {
    CheckForFetch();
    int uniformLoc = GetUniformLoc(uniformName);
    if (uniformLoc == -1) {
        Encore::Log::Warn("Attempted to set invalid uniform texture {} on shader {}", uniformName, id);
        return;
    }
    SetShaderValueTexture(shader, uniformLoc, value);
}

void ShaderAsset::SetUniform(
    const std::string &uniformName,
    void *value,
    ShaderUniformDataType type
) {
    CheckForFetch();
    int uniformLoc = GetUniformLoc(uniformName);
    if (uniformLoc == -1) {
        Encore::Log::Warn("Attempted to set invalid uniform {} on shader {}", uniformName, id);
        return;
    }
    SetShaderValue(shader, uniformLoc, value, type);
}

void ShaderAsset::Unload() {
    if (fragmentCode) {
        fragmentCode->Unload();
    }
    if (vertexCode) {
        vertexCode->Unload();
    }
    UnloadShader(shader);
    state = UNLOADED;
}

void TextureAsset::Load() {
    ZoneScoped
    LoadFile();
    image = LoadImageFromMemory(
        reinterpret_cast<const char *>(GetPath().extension().generic_u8string().c_str()),
        (const unsigned char *)fileBuffer,
        fileSize);
    width = image.width;
    height = image.height;
    FreeFileBuffer();
    state = PREFINALIZED;
}

void TextureAsset::Finalize() {
    ZoneScoped
    tex = LoadTextureFromImage(image);
    if (filter) {
        GenTextureMipmaps(&tex);
        SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
    }
    if (clamp) {
        SetTextureWrap(tex, TEXTURE_WRAP_CLAMP);
    }
    UnloadImage(image);
    state = LOADED;
}

void TextureAsset::Unload() {
    UnloadTexture(tex);
    FileAsset::Unload();
}


void FontAsset::Load() {
    ZoneScoped
    LoadFile();
    font = {};
    font.baseSize = fontSize;
    font.glyphCount = 250;
    font.glyphPadding = 4;
    {
        ZoneScopedN("LoadFontData")
        font.glyphs = LoadFontData((const unsigned char *)fileBuffer,
                                   fileSize,
                                   fontSize,
                                   nullptr,
                                   250,
                                   FONT_SDF,
                                   &font.glyphCount);
    }
    {
        ZoneScopedN("GenImageFontAtlas")
        atlas = GenImageFontAtlas(font.glyphs, &font.recs, font.glyphCount, fontSize, 4, 0);
    }
    for (int i = 0; i < font.glyphCount; i++) {
        ZoneScopedN("Glyph Split")
        UnloadImage(font.glyphs[i].image);
        font.glyphs[i].image = ImageFromImage(atlas, font.recs[i]);
    }
    if (!keepBuffer) {
        FreeFileBuffer();
    }
    state = PREFINALIZED;
}

void FontAsset::Finalize() {
    font.texture = LoadTextureFromImage(atlas);
    UnloadImage(atlas);
    SetTextureFilter(font.texture, TEXTURE_FILTER_TRILINEAR);
    state = LOADED;
}

void FontAsset::Unload() {
    UnloadFont(font);
    FileAsset::Unload();
}


// Assets that need to be loaded in order to display the cache loading screen and the
// title screen. Adding assets to this set will affect boot times (especially fonts)
AssetSet initialSet = {
    ASSETPTR(cursor),
    ASSETPTR(encoreWhiteLogo),
    ASSETPTR(encoreTransLogo),
    ASSETPTR(encorePrideLogo),
    ASSETPTR(favicon),
    ASSETPTR(faviconTex),
    ASSETPTR(sdfShader),
    ASSETPTR(redHatDisplayBlack),
    ASSETPTR(redHatMono),
    ASSETPTR(redHatDisplayItalic),
    ASSETPTR(redHatDisplayItalicLarge),
    ASSETPTR(JetBrainsMono),
    ASSETPTR(josefinSansItalic),
    ASSETPTR(josefinSansNormal),
    ASSETPTR(josefinSansBold),
    ASSETPTR(josefinSansBoldItalic),
    ASSETPTR(rubik),
    ASSETPTR(rubikItalic),
    ASSETPTR(rubikBoldItalic),
    ASSETPTR(rubikExtraBold),
    ASSETPTR(rubikBold),
    ASSETPTR(bgShader),
    ASSETPTR(bgLoadingScreen),
    ASSETPTR(EntryBackground)
};
// Assets that are queued to load at boot but aren't critical for displaying the title
// screen. Adding assets to this set results in a smaller impact on boot times
AssetSet mainMenuSet = {
    ASSETPTR(BaseRingTexture),
    ASSETPTR(discord),
    ASSETPTR(github),
    ASSETPTR(emptyStar),
    ASSETPTR(star),
    ASSETPTR(goldStar),
    ASSETPTR(goldStarUnfilled),
    ASSETPTR(Timerbox),
    ASSETPTR(TimerboxOutline),
    ASSETPTR(Scorebox),
    ASSETPTR(highwayTexture),
    ASSETPTR(regularNoteTex),
    ASSETPTR(regularNote),
    ASSETPTR(hopoNoteTex),
    ASSETPTR(hopoNote),
    ASSETPTR(hopoMaskTex),
    ASSETPTR(regularMaskTex),
    ASSETPTR(fcindtex1),
    ASSETPTR(fcindtex2),
    ASSETPTR(fcindtex3),
    ASSETPTR(AltBackground)
};

AssetSet gameplaySet = {
    ASSETPTR(trackSurface),
    ASSETPTR(spotlightTex),
    ASSETPTR(overdriveTex),
    ASSETPTR(trackCurveShader),
    ASSETPTR(noteShader),
    ASSETPTR(highwayScrollShader),
    ASSETPTR(regularNote),
    ASSETPTR(hopoNote),
    ASSETPTR(openNote),
    ASSETPTR(kickNote),
    ASSETPTR(cymbalNote),
    ASSETPTR(smasherPiston),
    ASSETPTR(smasherOnTex),
    ASSETPTR(smasherOffTex),
    ASSETPTR(smasherFrame),
    ASSETPTR(smasherFrameTex),
    ASSETPTR(trackSurface),
    ASSETPTR(rails),
    ASSETPTR(trackRailsTex),
    ASSETPTR(kickFrame),
    ASSETPTR(kickPiston),
    ASSETPTR(hitFlareTex),
    ASSETPTR(shockwaveTex),
    ASSETPTR(hitFlareInnerTex),
    ASSETPTR(overdriveShader),
    ASSETPTR(overdriveMeter),
    ASSETPTR(overdriveMeterTex),
    ASSETPTR(overdriveMeterMask),
    ASSETPTR(indicatorRingShader),
    ASSETPTR(indicatorRing),
    ASSETPTR(liftNote),
    ASSETPTR(liftNoteTex),
    ASSETPTR(liftMaskTex),
    ASSETPTR(multiplierFillShader),
    ASSETPTR(multiplierFrameShader),
    ASSETPTR(multiplierFill),
    ASSETPTR(multiplierFrame),
    ASSETPTR(multNumShader),
    ASSETPTR(multNumPlane),
    ASSETPTR(multNumTex),
    ASSETPTR(mainLyricBar),
    ASSETPTR(secLyricBar),
    ASSETPTR(beatline),
    ASSETPTR(beatlineTex),
    ASSETPTR(missSound),
    ASSETPTR(activateSound)
};


void Assets::AddRingsAndInstruments() {
    for (int i = 1; i <= 6; i++) {
        TextureAsset *tex = new TextureAsset(TextFormat("ui/hugh ring/rings-%i.png", i),
                                             true);
        YargRings.push_back(tex);
        // Grabbing from the vec because it moved
        mainMenuSet.AddAsset(tex);
    }
    InstIcons.emplace("drums", new TextureAsset("ui/hugh ring/drums-inv.png", true));
    InstIcons.emplace("bass", new TextureAsset("ui/hugh ring/bass-inv.png", true));
    InstIcons.emplace("lead", new TextureAsset("ui/hugh ring/lead-inv.png", true));
    InstIcons.emplace("keys", new TextureAsset("ui/hugh ring/keys-inv.png", true));
    InstIcons.emplace("vox", new TextureAsset("ui/hugh ring/vox-inv.png", true));
    for (auto insticon : InstIcons | std::views::values) {
        mainMenuSet.AddAsset(insticon);
    }

    for (int i = 0; i <= 7; i++) {
        TextureAsset *tex = new TextureAsset(TextFormat("gameplay/ui/grade_bg/0%i.png", i),
                                             true);
        GradeBackgrounds.push_back(tex);
        // Grabbing from the vec because it moved
        mainMenuSet.AddAsset(tex);
    }
}
std::vector<std::string> buttonTextureNames {
    "f_south",
    "f_east",
    "f_west",
    "f_north",
    "back",
    "guide",
    "start",
    "stick_l",
    "stick_r",
    "l1",
    "r1",
    "d_up",
    "d_down",
    "d_left",
    "d_right",
};

void Assets::AddInputPrompts() {
    for (auto name : buttonTextureNames) {
        NxIcons.push_back(new TextureAsset("ui/inputprompts/nx/" + name + ".png", true));
        XbIcons.push_back(new TextureAsset("ui/inputprompts/xb/" + name + ".png", true));
        PSIcons.push_back(new TextureAsset("ui/inputprompts/ps/" + name + ".png", true));
    }
}

