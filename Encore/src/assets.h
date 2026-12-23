#pragma once
#include "raylib.h"
#include "tracy/Tracy.hpp"
#include "util/enclog.h"

#include <cassert>
#include <filesystem>
#include <functional>
#include <thread>
#include <unordered_map>
#include <vector>

#include "song/audio.h"
#include "util/threadpool.h"

enum AssetState : uint8_t {
    UNLOADED,
    LOADING,
    PREFINALIZED,
    LOADED
};

const char *AssetStateName(AssetState state);

class Asset {
protected:
    virtual void Load() {
    }

    virtual void Finalize() {
    }

    //Asset(Asset& other) {}
public:
    AssetState state = UNLOADED;
    std::string id;
    std::thread loadingThread;
    /// Used for assets created by another and not stored in TheAssets (ShaderAsset)
    Asset *parent;

    Asset(const std::string &id);

    /// Empty constructor provided so vectors can initialize. Do not use!
    Asset() {
    }

    /// Starts loading this asset.
    virtual void StartLoad();

    /// Starts loading this asset and blocks until it is loaded.
    virtual void LoadImmediate();
    /// Checks if this asset is loaded. Only use in the render thread!
    void CheckForFetch();
    void SetAssetParent(Asset *newParent);

    /// Removes the asset from the internal list, hiding it from the debug Assets window
    void DelistAsset();

    /// Unloads this asset. Only use in render thread!
    virtual void Unload() {
    }

    /// Call when you're polling the asset's for when it's loaded.
    bool CanFetch() const {
        return state == LOADED || state == PREFINALIZED;
    }

    Asset(Asset &&other) noexcept
        : state(other.state),
          id(std::move(other.id)),
          loadingThread() {
    }

    ~Asset();
};

class FileAsset : public Asset {
protected:
    size_t fileSize;
    void LoadFile();
    virtual void Load();
    void FreeFileBuffer();

public:
    char *fileBuffer;
    bool addNullTerminator = false;

    static const std::filesystem::path GetBaseDirectory();

    FileAsset(const std::string &id)
        : Asset(id) {
    }

    FileAsset() {
    }

    virtual void Unload();

    std::filesystem::path GetPath() {
        return ResolveAssetPath(id);
    }

    static std::filesystem::path ResolveAssetPath(const std::string& id) {
        return GetBaseDirectory() / id;
    }

    size_t GetFileSize();
    char *FetchRaw();

    operator const unsigned char *() {
        return (const unsigned char *)FetchRaw();
    }

    virtual ~FileAsset() {
        //FreeFileBuffer();
    }

    FileAsset(FileAsset &&other) noexcept
        : fileSize(other.fileSize),
          fileBuffer(other.fileBuffer) {
    }
};

class LegacyModelAsset : public Asset {
    Model model;
    std::function<void(Model *)> postFinalizeFunc;

protected:
    virtual void Load() {
        this->state = PREFINALIZED;
    };
    virtual void Finalize();

public:
    LegacyModelAsset(const std::string &id, std::function<void(Model *)> postFinalizeFunc)
        : Asset(id) {
        this->postFinalizeFunc = postFinalizeFunc;
    };

    Model Fetch() {
        CheckForFetch();
        return model;
    };

    virtual void Unload();

    operator Model() {
        return Fetch();
    }
};

class ShaderAsset : public Asset {
    FileAsset *fragmentCode;
    FileAsset *vertexCode;
    std::unordered_map<std::string, int> uniformPositions;
    const char *fStr;
    const char *vStr;
    std::function<void(Shader *)> postFinalizeFunc;
    Shader shader;

protected:
    virtual void Load();
    virtual void Finalize();

public:
    ShaderAsset(const std::string &fsPath,
                const std::string &vsPath,
                std::initializer_list<const char *> uniforms,
                std::function<void(Shader *)> postFinalizeFunc)
        : Asset(fsPath) {
        if (!fsPath.empty()) {
            fragmentCode = new FileAsset(fsPath);
            fragmentCode->addNullTerminator = true;
            fragmentCode->SetAssetParent(this);
        }
        if (!vsPath.empty()) {
            vertexCode = new FileAsset(vsPath);
            vertexCode->addNullTerminator = true;
            vertexCode->SetAssetParent(this);
        }
        this->postFinalizeFunc = postFinalizeFunc;
        for (auto uniform : uniforms) {
            uniformPositions.emplace(uniform, 0);
        }
    }

    void SetUniform(const std::string &uniformName, float value);
    void SetUniform(const std::string &uniformName, Color value);
    void SetUniform(const std::string &uniformName, Vector4 value);
    void SetUniform(const std::string &uniformName, Vector2 value);
    void SetUniform(const std::string &uniformName, Vector3 value);
    void SetUniform(const std::string &uniformName, Texture2D value);
    void SetUniform(const std::string &uniformName,
                    void *value,
                    ShaderUniformDataType type);

    int GetUniformLoc(const std::string &uniformName) {
        if (!uniformPositions.contains(uniformName)) {
            Encore::Log::Error("Attempted to get unknown uniform {} on asset {}",
                                  uniformName,
                                  id);
            return -1;
        }
        auto found = uniformPositions.find(uniformName);
        return found->second;
    }

    virtual void Unload();

    Shader Fetch() {
        CheckForFetch();
        return shader;
    }

    operator Shader() {
        return Fetch();
    }
};

class TextureAsset : public FileAsset {
    Texture2D tex;
    Image image;
    virtual void Load();
    virtual void Finalize();
    bool filter;
    bool clamp;

public:
    int width = 0;
    int height = 0;
    void Draw(Rectangle dest, Color tint) {
        DrawTexturePro(Fetch(), {0,0,float(tex.width), float(tex.height)}, dest, {0}, 0, tint);
    };
    TextureAsset(const std::string &id, bool filter, bool clamp = false)
        : FileAsset(id) {
        this->filter = filter;
        this->clamp = clamp;
    }


    TextureAsset() {
    }

    virtual void Unload();

    Texture2D Fetch() {
        CheckForFetch();
        return tex;
    }

    operator Texture2D() {
        return Fetch();
    }

    TextureAsset(TextureAsset &&other) noexcept
        : FileAsset(std::move(other)),
          tex(other.tex),
          image(other.image),
          filter(other.filter) {
    }
};

class SampleAsset : public FileAsset {
    uint32_t sample;

    virtual void Load() {
        LoadFile();
        sample = TheAudioManager.loadSample(true, fileBuffer, fileSize);
        state = LOADED;
    }
public:
    SampleAsset(const std::string &id) : FileAsset(id) {}

    SampleAsset() {}

    virtual void Unload() {
        TheAudioManager.unloadSample(sample);
        sample = 0;
    }

    uint32_t Fetch() {
        CheckForFetch();
        return sample;
    }

    operator uint32_t() {
        return Fetch();
    }
};

class FontAsset : public FileAsset {
    Font font;
    int fontSize;
    Image atlas;
    bool keepBuffer = false;
    virtual void Load();
    virtual void Finalize();

public:
    FontAsset(const std::string &id, int fontSize)
        : FileAsset(id) {
        this->fontSize = fontSize;
    }

    FontAsset(const std::string &id, int fontSize, bool keepBuffer)
        : FileAsset(id) {
        this->fontSize = fontSize;
        this->keepBuffer = true;
    }

    virtual void Unload();

    Font Fetch() {
        CheckForFetch();
        return font;
    }

    operator Font() {
        return Fetch();
    }

    char *RawData() {
        CheckForFetch();
        return fileBuffer;
    }

    size_t RawDataSize() {
        CheckForFetch();
        return fileSize;
    }
};

#define ASSET(varname) TheAssets.varname
#define ASSETPTR(varname) &TheAssets.varname


#define NEWFILEASSET(varname, path) FileAsset varname = FileAsset(path)
#define NEWFONTASSET(varname, path, size) FontAsset varname = FontAsset(path, size)
#define NEWFONTASSET_KEEPRAW(varname, path, size) FontAsset varname = FontAsset(path, size, true)
#define NEWTEXASSET(varname, path) TextureAsset varname = TextureAsset(path, true)
#define NEWTEXASSET_NOFILTER(varname, path) TextureAsset varname = TextureAsset(path, false)
#define NEWTEXASSET_CLAMP(varname, path) TextureAsset varname = TextureAsset(path, false, true)
// Have to use variadic macros here because the preprocessor can't understand that the
// commas in the initializer list are not parameter seperators
#define NEWSHADERASSET(varname, ...) ShaderAsset varname = ShaderAsset(__VA_ARGS__, {})
#define NEWSHADERASSET_POSTFINALIZE(varname, ...) ShaderAsset varname = ShaderAsset(__VA_ARGS__)
#define NEWLEGACYMODELASSET(varname, ...) LegacyModelAsset varname = LegacyModelAsset(__VA_ARGS__)
#define NEWSAMPLEASSET(varname, path) SampleAsset varname = SampleAsset(path)

class Assets {
private:
    std::filesystem::path directory = std::filesystem::path(
        GetPrevDirectoryPath(GetApplicationDirectory())) / "Assets";

public:
    ThreadPool loadingPool = std::thread::hardware_concurrency()-1;

    std::vector<Asset *> assets; // Stored for debugging
    Assets() {
    }

    void AddRingsAndInstruments();
    void AddInputPrompts();

    static Assets &getInstance();

    void setDirectory(std::filesystem::path assetsDirectory) {
        directory = assetsDirectory;
    }

    std::filesystem::path getDirectory() {
        return directory;
    }

    Assets(const Assets &) = delete;
    void operator=(const Assets &) = delete;

    std::vector<TextureAsset *> XbIcons;
    std::vector<TextureAsset *> PSIcons;
    std::vector<TextureAsset *> NxIcons;
    NEWTEXASSET(cursor, "cursor.png");

    NEWFILEASSET(favicon, "encore_favicon-NEW.png");
    NEWTEXASSET(faviconTex, "encore_favicon-NEW.png");


    NEWTEXASSET(starBlank, "gameplay/ui/stars/empty.png");
    NEWTEXASSET(starReg, "gameplay/ui/stars/reg.png");
    NEWTEXASSET(starRegProg, "gameplay/ui/stars/reg_progress.png");
    NEWTEXASSET(starGold, "gameplay/ui/stars/gold.png");
    NEWTEXASSET(starGoldProg, "gameplay/ui/stars/gold_progress.png");
    NEWTEXASSET(starProg, "gameplay/ui/stars/prog.png");

    NEWTEXASSET(goldStarUnfilled, "ui/gold-star_unfilled.png");
    NEWTEXASSET(star, "ui/star.png");
    NEWTEXASSET(goldStar, "ui/gold-star.png");
    NEWTEXASSET(emptyStar, "ui/empty-star.png");

    NEWTEXASSET(scoreBlade, "gameplay/ui/blade.png");

    NEWTEXASSET(Scorebox, "gameplay/ui/Scorebox.png");
    NEWTEXASSET(Timerbox, "gameplay/ui/Timerbox.png");
    NEWTEXASSET(EntryBackground, "gameplay/ui/entry_background.png");
    NEWTEXASSET(AltBackground, "gameplay/ui/alt_background.png");
    NEWTEXASSET(TimerboxOutline, "gameplay/ui/TimerboxOutline.png");
    NEWTEXASSET(borderShadow, "gameplay/ui/shadow.png");
    NEWTEXASSET(borderShadowLight, "gameplay/ui/shadowLight.png");
    NEWTEXASSET(resultsBox, "gameplay/ui/resultsBox.png");
    NEWTEXASSET(missingAlbumArt, "ui/missing.png");

    NEWSAMPLEASSET(missSound, "gameplay/sfx/combobreak.wav");
    NEWSAMPLEASSET(activateSound, "gameplay/sfx/od_activate.mp3");

    NEWTEXASSET(BaseRingTexture, "ui/hugh ring/rings.png");
    std::vector<TextureAsset *> YargRings;
    std::unordered_map<std::string, TextureAsset *> InstIcons;
    std::vector<TextureAsset *> GradeBackgrounds;
    NEWTEXASSET(cheese, "gameplay/ui/grade_bg/cheese.png");
    NEWTEXASSET(overshellTip, "gameplay/ui/overshellTip.png");
    NEWTEXASSET(fretButtonPrompt, "gameplay/ui/fret_button.png");
    Image icon;
    NEWTEXASSET(encoreWhiteLogo, "encore-white.png");
    NEWTEXASSET(encoreTransLogo, "encore-trans.png");
    NEWTEXASSET(encorePrideLogo, "encore-pride.png");
    NEWTEXASSET(bgLoadingScreen, "bg.png");
    Texture2D songBackground;

    NEWTEXASSET_CLAMP(mlBlade, "gameplay/ui/song_select/blade.png");
    NEWTEXASSET_CLAMP(mlSelBlade, "gameplay/ui/song_select/selblade.png");
    NEWTEXASSET_CLAMP(mlHiBlade, "gameplay/ui/song_select/selbladehi.png");

    // Used as a default background for the menu
#define FONT_SMALL 64
#define FONT_MEDIUM 96
#define FONT_LARGE 128


    NEWFONTASSET(redHatDisplayItalic, "fonts/RedHatDisplay-BlackItalic.ttf", FONT_LARGE);
    NEWFONTASSET(redHatDisplayBlack, "fonts/RedHatDisplay-Black.ttf", FONT_LARGE);
    NEWFONTASSET(redHatDisplayItalicLarge, "fonts/RedHatDisplay-Black.ttf", FONT_LARGE);
    NEWFONTASSET(josefinSansItalic, "fonts/JosefinSans-Italic.ttf", FONT_LARGE);
    NEWFONTASSET(josefinSansNormal, "fonts/JosefinSans-Normal.ttf", FONT_LARGE);
    NEWFONTASSET(josefinSansBold, "fonts/JosefinSans-Bold.ttf", FONT_SMALL);
    NEWFONTASSET(josefinSansBoldItalic, "fonts/JosefinSans-SemiBoldItalic.ttf", FONT_SMALL);
    NEWFONTASSET(redHatMono, "fonts/RedHatMono-Bold.ttf", FONT_LARGE);
    NEWFONTASSET(rubik, "fonts/Rubik-Regular.ttf", FONT_SMALL);
    NEWFONTASSET(rubikItalic, "fonts/Rubik-Italic.ttf", FONT_LARGE);
    NEWFONTASSET_KEEPRAW(JetBrainsMono, "fonts/JetBrainsMonoNL-Regular.ttf", FONT_SMALL);
    NEWFONTASSET(rubikBoldItalic, "fonts/Rubik-BoldItalic.ttf", FONT_SMALL);
    NEWFONTASSET(rubikExtraBold, "fonts/Rubik-ExtraBold.ttf", FONT_SMALL);

    NEWFONTASSET(rubikBold, "fonts/Rubik-Bold.ttf", FONT_MEDIUM);

    NEWTEXASSET(discord, "ui/discord-mark-white.png");
    NEWTEXASSET(github, "ui/github-mark-white.png");


    NEWSHADERASSET(sdfShader, "fonts/sdf.fs", "", {});
    NEWSHADERASSET(bgShader, "ui/wavy.fs", "", {"time"});
    NEWSHADERASSET(trackCurveShader,
                   "gameplay/track/fade.fsh",
                   "gameplay/track/trackCurve.vsh",
                   {});

    NEWSHADERASSET_POSTFINALIZE(noteShader,
                                "gameplay/track/notes/noteShader.fsh",
                                "gameplay/track/trackCurve.vsh",
                                {"maskTexture",
                                "noteColor",
                                "frameColor",},
                                [this](Shader* asset) {
                                asset->locs[SHADER_LOC_MAP_EMISSION] = noteShader.
                                GetUniformLoc("maskTexture");
                                });

    NEWSHADERASSET(highwayScrollShader,
                   "gameplay/track/surface/trackScroll.fsh",
                   "gameplay/track/trackCurve.vsh",
                   {"time"});

    NEWTEXASSET(overdriveSideTex, "gameplay/track/particles/overdrive_side.png");
    NEWLEGACYMODELASSET(overdriveSide,
                        "gameplay/track/particles/overdrive_side.obj",
                        [this](Model* model) {
                        SetTextureWrap(regularNoteTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(regularMaskTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = overdriveSideTex;
                        // const Texture2D mask = regularMaskTex.Fetch();

                        model->materials[0].shader = trackCurveShader;
                        });

    NEWTEXASSET(regularNoteTex, "gameplay/track/notes/normal/diffuse.png");
    NEWTEXASSET(hopoNoteTex, "gameplay/track/notes/hopo/diffuse.png");
    NEWTEXASSET(kickNoteTex, "gameplay/track/notes/kick/diffuse.png");
    NEWTEXASSET(openNoteTex, "gameplay/track/notes/open/diffuse.png");
    NEWTEXASSET(openHopoNoteTex, "gameplay/track/notes/open hopo/diffuse.png");
    NEWTEXASSET(cymbalNoteTex, "gameplay/track/notes/cymbal/diffuse.png");
    NEWTEXASSET(liftNoteTex, "gameplay/track/notes/lift/diffuse.png");
    NEWTEXASSET(normal6fNoteTex, "gameplay/track/notes/6f/normal/diffuse.png");
    NEWTEXASSET(hopo6fNoteTex, "gameplay/track/notes/6f/hopo/diffuse.png");

    NEWTEXASSET(regularMaskTex, "gameplay/track/notes/normal/color_mask.png");
    NEWTEXASSET(hopoMaskTex, "gameplay/track/notes/hopo/color_mask.png");
    NEWTEXASSET(kickMaskTex, "gameplay/track/notes/kick/color_mask.png");
    NEWTEXASSET(openMaskTex, "gameplay/track/notes/open/color_mask.png");
    NEWTEXASSET(cymbalMaskTex, "gameplay/track/notes/cymbal/color_mask.png");
    NEWTEXASSET(liftMaskTex, "gameplay/track/notes/lift/color_mask.png");
    NEWTEXASSET(normal6fMaskTex, "gameplay/track/notes/6f/normal/color_mask.png");
    NEWTEXASSET(hopo6fMaskTex, "gameplay/track/notes/6f/hopo/color_mask.png");


    NEWLEGACYMODELASSET(regularNote,
                        "gameplay/track/notes/normal/model.obj",
                        [this](Model* model) {
                        SetTextureWrap(regularNoteTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(regularMaskTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = regularNoteTex;
                        // const Texture2D mask = regularMaskTex.Fetch();

                        model->materials[0].shader = noteShader;
                        model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                        regularMaskTex;
                        });

    NEWLEGACYMODELASSET(hopoNote,
                        "gameplay/track/notes/hopo/model.obj",
                        [this](Model* model) {
                        SetTextureWrap(hopoNoteTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(hopoMaskTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = hopoNoteTex;
                        // const Texture2D mask = hopoMaskTex.Fetch();

                        model->materials[0].shader = noteShader;
                        model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                        hopoMaskTex;
                        });

    NEWLEGACYMODELASSET(openNote,
                        "gameplay/track/notes/open/model.obj",
                        [this](Model* model) {
                        SetTextureWrap(openNoteTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(openMaskTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = openNoteTex;
                        // const Texture2D mask = hopoMaskTex.Fetch();

                        model->materials[0].shader = noteShader;
                        model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                        openMaskTex;
                        });

    NEWLEGACYMODELASSET(openHopoNote,
                        "gameplay/track/notes/open hopo/model.obj",
                        [this](Model* model) {
                        SetTextureWrap(openHopoNoteTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(openMaskTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = openHopoNoteTex;
                        // const Texture2D mask = hopoMaskTex.Fetch();

                        model->materials[0].shader = noteShader;
                        model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                        openMaskTex;
                        });

    NEWLEGACYMODELASSET(kickNote,
                        "gameplay/track/notes/kick/model.obj",
                        [this](Model* model) {
                        SetTextureWrap(kickNoteTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(kickMaskTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = kickNoteTex;
                        // const Texture2D mask = hopoMaskTex.Fetch();

                        model->materials[0].shader = noteShader;
                        model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                        kickMaskTex;
                        });

    NEWLEGACYMODELASSET(cymbalNote,
                        "gameplay/track/notes/cymbal/model.obj",
                        [this](Model* model) {
                        SetTextureWrap(cymbalNoteTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(cymbalMaskTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = cymbalNoteTex;
                        // const Texture2D mask = hopoMaskTex.Fetch();

                        model->materials[0].shader = noteShader;
                        model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                        cymbalMaskTex;
                        });

    NEWLEGACYMODELASSET(liftNote,
                        "gameplay/track/notes/lift/model.obj",
                        [this](Model* model) {
                        SetTextureWrap(liftNoteTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(liftNoteTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = liftNoteTex;
                        // const Texture2D mask = hopoMaskTex.Fetch();

                        model->materials[0].shader = noteShader;
                        model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                        liftMaskTex;
                        });

    NEWLEGACYMODELASSET(normal6fUpNote,
                        "gameplay/track/notes/6f/normal/up.obj",
                        [this](Model* model) {
                        SetTextureWrap(liftNoteTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(liftNoteTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = normal6fNoteTex;
                        // const Texture2D mask = hopoMaskTex.Fetch();

                        model->materials[0].shader = noteShader;
                        model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                        normal6fMaskTex;
                        });

    NEWLEGACYMODELASSET(normal6fDownNote,
                        "gameplay/track/notes/6f/normal/down.obj",
                        [this](Model* model) {
                        SetTextureWrap(liftNoteTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(liftNoteTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = normal6fNoteTex;
                        // const Texture2D mask = hopoMaskTex.Fetch();

                        model->materials[0].shader = noteShader;
                        model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                        normal6fMaskTex;
                        });

    NEWLEGACYMODELASSET(hopo6fUpNote,
                        "gameplay/track/notes/6f/hopo/up.obj",
                        [this](Model* model) {
                        SetTextureWrap(liftNoteTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(liftNoteTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = hopo6fNoteTex;
                        // const Texture2D mask = hopoMaskTex.Fetch();

                        model->materials[0].shader = noteShader;
                        model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                        hopo6fMaskTex;
                        });

    NEWLEGACYMODELASSET(hopo6fDownNote,
                        "gameplay/track/notes/6f/hopo/down.obj",
                        [this](Model* model) {
                        SetTextureWrap(liftNoteTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(liftNoteTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = hopo6fNoteTex;
                        // const Texture2D mask = hopoMaskTex.Fetch();

                        model->materials[0].shader = noteShader;
                        model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                        hopo6fMaskTex;
                        });




    NEWTEXASSET(pacerBladeTex, "gameplay/track/pacer/blade.png");
    NEWLEGACYMODELASSET(pacerBlade,
                    "gameplay/track/pacer/plane.obj",
                    [this](Model* model) {
                    SetTextureWrap(pacerBladeTex, TEXTURE_WRAP_CLAMP);
                    SetTextureWrap(pacerBladeTex, TEXTURE_WRAP_CLAMP);
                    model->materials[0].maps[0].texture = pacerBladeTex;
                    // const Texture2D mask = hopoMaskTex.Fetch();

                    model->materials[0].shader = trackCurveShader;
                    // model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                    // liftMaskTex;
                    });

    NEWTEXASSET(smasherOffTex, "gameplay/track/smashers/normal/piston_off.png");
    NEWTEXASSET(smasherOnTex, "gameplay/track/smashers/normal/piston_on.png");
    NEWTEXASSET(smasherFrameTex, "gameplay/track/smashers/normal/frame.png");
    NEWTEXASSET(kickFrameTex, "gameplay/track/smashers/kick/frame.png");
    NEWTEXASSET(trackRailsTex, "gameplay/track/surface/rails.png");
    NEWTEXASSET(smasher6fTex, "gameplay/track/smashers/6f/diffuse.png");

    NEWTEXASSET(smasher6fHighlightTex, "gameplay/track/smashers/6f/highlight.png");
    NEWTEXASSET(smasher6fApproachTex, "gameplay/track/smashers/6f/approach.png");

    NEWLEGACYMODELASSET(smasherPiston,
                        "gameplay/track/smashers/normal/piston.obj",
                        [this](Model* model) {
                        SetTextureWrap(smasherOffTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(smasherOnTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = smasherOffTex;
                        model->materials[0].shader = trackCurveShader;
                        });

    NEWLEGACYMODELASSET(smasherFrame,
                        "gameplay/track/smashers/normal/frame.obj",
                        [this](Model* model) {
                        SetTextureWrap(smasherFrameTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = smasherFrameTex;
                        model->materials[0].shader = trackCurveShader;
                        });

    NEWLEGACYMODELASSET(smasher6f,
                        "gameplay/track/smashers/6f/smasher.obj",
                        [this](Model* model) {
                        SetTextureWrap(smasherFrameTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = smasher6fTex;
                        model->materials[0].shader = trackCurveShader;
                        });


    NEWTEXASSET(highwayTexture, "gameplay/track/surface/surface.png");
    NEWTEXASSET(overdriveTex, "gameplay/track/surface/overdrive.png");
    NEWTEXASSET(spotlightTex, "gameplay/track/surface/spotlight.png");

    NEWLEGACYMODELASSET(trackSurface,
                        "gameplay/track/surface/track.obj",
                        [this](Model* model) {
                        model->materials[0].maps[0].texture = highwayTexture;
                        model->materials[0].shader = highwayScrollShader;
                        });

    NEWLEGACYMODELASSET(rails,
                        "gameplay/track/surface/rails.obj",
                        [this](Model* model) {
                        SetTextureWrap(trackRailsTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = trackRailsTex;
                        model->materials[0].shader = trackCurveShader;
                        });

    NEWLEGACYMODELASSET(kickFrame,
                        "gameplay/track/smashers/kick/frame.obj",
                        [this](Model* model) {
                        SetTextureWrap(kickFrameTex, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = kickFrameTex;
                        model->materials[0].shader = trackCurveShader;
                        });

    NEWLEGACYMODELASSET(kickPiston,
                        "gameplay/track/smashers/kick/piston.obj",
                        [this](Model* model) {
                        model->materials[0].shader = trackCurveShader;
                        });

    NEWTEXASSET(hitFlareTex, "gameplay/track/particles/hit_flare.png");
    NEWTEXASSET(hitFlareInnerTex, "gameplay/track/particles/hit_flare_inner.png");
    NEWTEXASSET(shockwaveTex, "gameplay/track/particles/shockwave.png");
    NEWTEXASSET(markiplierFlash, "gameplay/track/particles/markiplier-flash.png");

    NEWTEXASSET(overdriveMeterTex, "gameplay/track/meters/overdrive_base.png");
    NEWTEXASSET(overdriveMeterMask, "gameplay/track/meters/overdrive_fill.png");

    NEWTEXASSET(kickFlareTex, "gameplay/track/particles/kick_flare.png");
    NEWTEXASSET(kickFlareInnerTex, "gameplay/track/particles/kick_flare_inner.png");

    NEWLEGACYMODELASSET(kickFlareModel, "gameplay/track/particles/kick_flare.obj", [this](Model* model) {model->materials[0].shader = trackCurveShader;});

    NEWSHADERASSET_POSTFINALIZE(overdriveShader,
                                "gameplay/track/meters/overdrive.fsh",
                                "gameplay/track/trackCurve.vsh",
                                {"FillColor",
                                "BaseColor",
                                "FillTexture",
                                "FillPct"},

                                [this](Shader* asset) {
                                asset->locs[SHADER_LOC_MAP_EMISSION] =
                                overdriveShader.GetUniformLoc("FillTexture");
                                });

    NEWSHADERASSET(healthMeterShader,
                                "gameplay/track/meters/health.fsh",
                                "gameplay/track/trackCurve.vsh",
                                {"MainColor",
                                "ResidualColor",
                                "FillTexture",
                                "FillPct",
                                "FillResidualPct",
                                "SolidPct",
                                "GlowBottomPct",
                                "GlowIntensity",
                                "Fade"});

    NEWLEGACYMODELASSET(healthMeter,
                        "gameplay/track/meters/health_meter.obj",
                        [this](Model* model) {
                            model->materials[0].shader = healthMeterShader;
                        });

    NEWLEGACYMODELASSET(overdriveMeter,
                        "gameplay/track/meters/overdrive_meter.obj",
                        [this](Model* model) {
                        SetTextureWrap(overdriveMeterTex, TEXTURE_WRAP_CLAMP);
                        SetTextureWrap(overdriveMeterMask, TEXTURE_WRAP_CLAMP);
                        model->materials[0].maps[0].texture = overdriveMeterTex;
                        // const Texture2D mask = regularMaskTex.Fetch();

                        model->materials[0].shader = overdriveShader;
                        model->materials[0].maps[MATERIAL_MAP_EMISSION].texture =
                        overdriveMeterMask;
                        // SetShaderValueTexture(overdriveShader, overdriveShader.GetUniformLoc("FillTexture"), overdriveMeterMask);
                        });

    NEWSHADERASSET(multiplierFillShader,
                                "gameplay/track/multiplier/MultiplierFill.fsh",
                                "gameplay/track/trackCurve.vsh",
                                {
                                    "BaseColor",
                                    "MultiplierColor",
                                    "FillPercentage"
                                });
    NEWLEGACYMODELASSET(multiplierFill,
                        "gameplay/track/multiplier/multiplier_fill.obj",
                        [this](Model* model) {

                        model->materials[0].shader = multiplierFillShader;
                        });

    NEWTEXASSET(fcindtex1, "gameplay/track/multiplier/od-shine.png");
    NEWTEXASSET(fcindtex2, "gameplay/track/multiplier/od-shine2.png");
    NEWTEXASSET(fcindtex3, "gameplay/track/multiplier/od-shine3.png");
    NEWSHADERASSET_POSTFINALIZE(indicatorRingShader,
                                "gameplay/track/multiplier/fc_ind.fsh",
                                "gameplay/track/trackCurve.vsh",
                                {
                                    "BaseColor",
                                    "tex1",
                                    "tex2",
                                    "baseTex",
                                    "time",
                                    "FCColor",
                                    "isFC"
                                },
                                [](Shader* shader) {
                                });

    NEWLEGACYMODELASSET(indicatorRing, "gameplay/track/multiplier/indicator_ring.obj",
                        [this](Model* model) {
                            SetTextureWrap(fcindtex1, TEXTURE_WRAP_REPEAT);
                            SetTextureWrap(fcindtex2, TEXTURE_WRAP_REPEAT);
                            SetTextureWrap(fcindtex3, TEXTURE_WRAP_REPEAT);
                            // indicatorRingShader.SetUniform("tex1", fcindtex1);
                            // indicatorRingShader.SetUniform("tex2", fcindtex2);
                            // indicatorRingShader.SetUniform("baseTex", fcindtex3);
                            model->materials[0].shader = indicatorRingShader;
                            model->materials[0].maps[0].texture = fcindtex3;
                            model->materials[0].maps[MATERIAL_MAP_SPECULAR].texture = fcindtex1;
                            model->materials[0].maps[MATERIAL_MAP_NORMAL].texture = fcindtex2;
                        });

    NEWSHADERASSET(
        multiplierFrameShader,
        "",
        "gameplay/track/trackCurve.vsh",
        {}
    );

    NEWLEGACYMODELASSET(multiplierFrame, "gameplay/track/multiplier/multiplier_frame.obj",
                        [this](Model* model) {
                            model->materials[0].shader = multiplierFrameShader;
                        });

    NEWSHADERASSET_POSTFINALIZE(multNumShader,
                                "gameplay/track/multiplier/multnumber.fsh",
                                "gameplay/track/trackCurve.vsh",
                                {
                                    "uvOffset",
                                },
                                [](Shader* shader) {
                                });

    NEWTEXASSET(multNumTex, "gameplay/track/multiplier/mult_number.png");
    NEWLEGACYMODELASSET(multNumPlane, "gameplay/track/multiplier/mult_number_plane.obj",
                        [this](Model* model) {
                            SetTextureWrap(multNumTex, TEXTURE_WRAP_REPEAT);
                            model->materials[0].shader = multNumShader;
                            model->materials[0].maps[0].texture = multNumTex;
                        });

    NEWTEXASSET(beatlineTex, "gameplay/track/beatlines/beatline.png");
    NEWLEGACYMODELASSET(beatline, "gameplay/track/beatlines/beatline.obj",
                        [this](Model* model) {
                            SetTextureWrap(beatlineTex, TEXTURE_WRAP_CLAMP);
                            model->materials[0].shader = trackCurveShader;
                            model->materials[0].maps[0].texture = beatlineTex;
                        });

    NEWTEXASSET(mainLyricBar, "gameplay/ui/main_lyric_bar.png");
    NEWTEXASSET(secLyricBar, "gameplay/ui/secondary_lyric_bar.png");

    void DrawTextRHDI(const char *text, float x, float y, float fontSize, Color color) {
        DrawTextEx(redHatDisplayItalic, text, { x, y }, fontSize, 0, color);
        BeginShaderMode(sdfShader);
        EndShaderMode();
    }

    float MeasureTextRubik(const char *text, float fontSize) {
        return MeasureTextEx(rubik, text, fontSize, 1).x;
    }
};

#undef NEWTEXASSET
#undef NEWTEXASSET_NOFILTER
#undef NEWFONTASSET
#undef NEWFILEASSET

extern Assets TheAssets;

/// Used for easily loading groups of assets and polling their state as one.
class AssetSet {
    std::vector<Asset *> assets;

public:
    AssetSet(std::initializer_list<Asset *> l) {
        assets = std::vector<Asset *>(l);
    }

    void AddAsset(Asset *asset) {
        assets.push_back(asset);
    }

    void StartLoad() {
        ZoneScoped
        for (size_t i = 0; i < assets.size(); i++) {
            auto asset = assets[i];
            if (asset->state == UNLOADED) {
                asset->StartLoad();
            }
        }
    }

    bool PollLoaded(bool doFinalize = false) {
        ZoneScoped
        bool loaded = true;
        for (size_t i = 0; i < assets.size(); i++) {
            auto asset = assets[i];
            if (!asset->CanFetch()) {
                loaded = false;
            }
            if (doFinalize && asset->state == PREFINALIZED) {
                asset->CheckForFetch();
            }
        }
        return loaded;
    }

    int CountLoaded() {
        int loaded = 0;
        for (size_t i = 0; i < assets.size(); i++) {
            if (assets[i]->CanFetch()) {
                loaded++;
            }
        }
        return loaded;
    }

    int AssetCount() {
        return assets.size();
    }

    float GetProgress() {
        return static_cast<float>(CountLoaded()) / static_cast<float>(AssetCount());
    }

    void BlockUntilLoaded() {
        ZoneScoped
        while (!PollLoaded()) {
        }
        for (size_t i = 0; i < assets.size(); i++) {
            // This finalizes any assets that need it
            // We're blocking anyways so why not
            assets[i]->CheckForFetch();
        }
    }

    void LoadImmediate() {
        ZoneScoped
        for (size_t i = 0; i < assets.size(); i++) {
            assets[i]->LoadImmediate();
            if (assets[i]->state == PREFINALIZED) {
                assets[i]->CheckForFetch();
            }
        }
    }
};

extern AssetSet initialSet;
extern AssetSet mainMenuSet;
extern AssetSet gameplaySet;
extern bool devAssets;