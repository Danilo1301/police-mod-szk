#include "GiroflexPanelSystem.h"
#include "TestWindow.h"
#include "ModData.h"
#include "IniReaderWriter.hpp"
#include "CleoFunctions.h"
#include "Vehicles.h"
#include "Peds.h"
#include "Ped.h"
#include "IGiroflexVSL.h"
#include "Pullover.h"

#include <filesystem>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <chrono>

namespace
{
    // ---- Icon IDs ----
    enum IconId : int
    {
        ICON_EMERGENCY = 0,
        ICON_HORN,
        ICON_SIRENE,
        ICON_OFF,
        ICON_PE,
        ICON_COMBOIO,
        ICON_PATRULHA,
        ICON_PIAL,
        ICON_ABORDAGEM,
        ICON_LEFT,
        ICON_RIGHT,
        ICON_PATTERN1,
        ICON_PATTERN2,
        ICON_AUX1,
        ICON_AUX2,
        ICON_AUX3,
        ICON_AUX4,
        ICON_AUX5,
        ICON_AUX6,
        ICON_AUX7,
        ICON_SWITCH,
        ICON_SIREN_NUM,
        ICON_COUNT
    };

    struct IconDef
    {
        const char* file;
        const char* nameKey; // translation key or plain
        int page; // 0 main, 1 aux, 2 both
        float defRelX; // relative to controller top-left, 0-1 of controller size
        float defRelY;
        float nativeW;
        float nativeH;
        float size; // base height in px (width derived from aspect)
        float scaleX;
        float scaleY;
        float offX;
        float offY;
        bool activatable = false;
        int actR = 0, actG = 0, actB = 0, actA = 140;
        // Estrobo (so emergencia / PE / sirene): pisca on <-> on2
        bool strobe = false;
        int strobeMs = 100; // 10..100, padrao 100
        bool strobePhase = false; // runtime: false=on, true=on2
        int strobeAccum = 0; // ms
    };

    // Defaults roughly placed on controller; user edits in menu
    IconDef g_icons[ICON_COUNT] = {
        {"icongiroemergencia.png", "Emergencia", 0, 0.35f, 0.08f, 256, 255, 70, 1, 1, 0, 0},
        {"icongirohorn.png", "Horn", 0, 0.12f, 0.28f, 128, 79, 48, 1, 1, 0, 0},
        {"icongirosirene.png", "Sirene", 0, 0.55f, 0.28f, 128, 79, 48, 1, 1, 0, 0},
        {"icongirooff.png", "Off", 0, 0.35f, 0.42f, 128, 79, 48, 1, 1, 0, 0},
        {"icongirope.png", "P.E", 0, 0.12f, 0.52f, 128, 79, 48, 1, 1, 0, 0},
        {"icongirocomboio.png", "Comboio", 0, 0.55f, 0.52f, 128, 79, 48, 1, 1, 0, 0},
        {"icongiropatrulha.png", "Patrulha", 0, 0.12f, 0.62f, 128, 79, 48, 1, 1, 0, 0},
        {"icongiropial.png", "Pial", 0, 0.55f, 0.62f, 128, 79, 48, 1, 1, 0, 0},
        {"icongiroabordagem.png", "Abordagem", 0, 0.30f, 0.72f, 220, 67, 40, 1, 1, 0, 0},
        {"icongiroleft.png", "Left", 0, 0.15f, 0.82f, 128, 79, 40, 1, 1, 0, 0},
        {"icongiroright.png", "Right", 0, 0.55f, 0.82f, 128, 79, 40, 1, 1, 0, 0},
        {"icongiropattern1.png", "Pattern1", 2, 0.12f, 0.18f, 128, 79, 40, 1, 1, 0, 0},
        {"icongiropattern2.png", "Pattern2", 2, 0.55f, 0.18f, 128, 79, 40, 1, 1, 0, 0},
        {"icongiroaux1.png", "AUX1", 1, 0.12f, 0.22f, 128, 79, 48, 1, 1, 0, 0},
        {"icongiroaux2.png", "AUX2", 1, 0.55f, 0.22f, 128, 79, 48, 1, 1, 0, 0},
        {"icongiroaux3.png", "AUX3", 1, 0.12f, 0.34f, 128, 79, 48, 1, 1, 0, 0},
        {"icongiroaux4.png", "AUX4", 1, 0.55f, 0.34f, 128, 79, 48, 1, 1, 0, 0},
        {"icongiroaux5.png", "AUX5", 1, 0.12f, 0.46f, 128, 79, 48, 1, 1, 0, 0},
        {"icongiroaux6.png", "AUX6", 1, 0.55f, 0.46f, 128, 79, 48, 1, 1, 0, 0},
        {"icongiroaux7.png", "AUX7", 1, 0.30f, 0.58f, 220, 67, 40, 1, 1, 0, 0},
        {"icongiroswitch.png", "Trocar pagina", 2, 0.75f, 0.05f, 128, 79, 36, 1, 1, 0, 0},
        {"", "Sirene num", 0, 0.40f, 0.88f, 64, 40, 36, 1, 1, 0, 0},
    };

    // Controller
    float s_ctrlX = 400.0f; // similar radio default area bottom-ish
    float s_ctrlY = 350.0f;
    float s_ctrlSize = 280.0f; // height; width from aspect 600/1100
    float s_ctrlScaleX = 1.0f;
    float s_ctrlScaleY = 1.0f;
    const float kCtrlNativeW = 600.f;
    const float kCtrlNativeH = 1100.f;

    // Widget
    float s_widgetX = 150.0f;
    float s_widgetY = 450.0f;
    float s_widgetSize = 90.0f;
    bool s_widgetEnabled = true;
    bool s_panelSystemEnabled = true;

    int s_page = 0; // 0 main, 1 aux
    bool s_panelOpen = false;
    bool s_emergencyOn = false;
    bool s_sirenOn = false;
    bool s_lightsOn = false;
    bool s_auxOn[7] = {};
    bool s_lastHornHold = false;
    bool s_lastHorn2Hold = false;
    bool s_hornHeld = false;
    bool s_pialHeld = false;

    // Abordagem + flash giroflex
    bool s_abordFlashEnabled = true; // padrao ON
    int s_abordOnMs = 500;
    int s_abordOffMs = 500;
    int s_abordTimes = 2; // 1..3
    bool s_abordFlashRunning = false;
    int s_abordFlashStep = 0; // 0=ligado, 1=desligado
    int s_abordFlashLeft = 0;
    int s_abordFlashAccum = 0;
    bool s_abordPrevLights = false;
    int s_abordFlashCar = 0;
    bool s_pressOn[ICON_COUNT] = {}; // textura ON enquanto o dedo esta em cima
    int s_menuStep = 5;
    int s_clickMinMs = 500; // clique rapido: so som de press se soltar antes disso
    long long s_lastClickDownMs = 0;
    // Cores dos icones (padrao = desligado, active = ligado/pressionado)
    int s_colIdleR = 0, s_colIdleG = 0, s_colIdleB = 0, s_colIdleA = 0;
    int s_colActiveR = 40, s_colActiveG = 40, s_colActiveB = 40, s_colActiveA = 180;
    bool s_syncScale = true; // escala do controlador sincroniza icones
    bool s_dragEdit = false; // arrastar so o icone em edicao
    int s_editingIcon = -1;  // icone selecionado no menu
    int s_widgetMenuReturn = 0; // 0=OpenWidgetsMenu 1=OpenMainConfigMenu
    bool s_groupSel[ICON_COUNT] = {};

    float s_lastCtrlSize = 280.f;
    float s_lastCtrlScaleX = 1.f;
    float s_lastCtrlScaleY = 1.f;
    IGiroflexVSL* s_giro = nullptr;

    IGiroflexVSL* GetGiro()
    {
        if (s_giro) return s_giro;
        void* iface = GetInterface("GiroflexVSL");
        if (iface) s_giro = (IGiroflexVSL*)iface;
        return s_giro;
    }

    IContainer* s_ctrl = nullptr;
    IContainer* s_iconNodes[ICON_COUNT] = {};
    IContainer* s_widget = nullptr;

    std::string SettingsPath()
    {
        return modData->GetFile("settingsgiroflex.ini");
    }

    std::string Tex(const char* file)
    {
        if (!file || !modData) return std::string();
        return modData->GetFileFromAssets(std::string("giroflex/") + file);
    }
    std::string Tex(const std::string& file)
    {
        return Tex(file.c_str());
    }

    // icongiroxxx.png -> icongiroxxxon.png (igual engineon / engineoff)
    std::string FileOn(const std::string& file)
    {
        if (file.empty()) return file;
        auto pos = file.rfind('.');
        if (pos == std::string::npos) return file + "on";
        return file.substr(0, pos) + "on" + file.substr(pos);
    }
    // icongiroxxx.png -> icongiroxxxon2.png (estrobo)
    std::string FileOn2(const std::string& file)
    {
        if (file.empty()) return file;
        auto pos = file.rfind('.');
        if (pos == std::string::npos) return file + "on2";
        return file.substr(0, pos) + "on2" + file.substr(pos);
    }

    bool IsStrobeIcon(int id)
    {
        return id == ICON_EMERGENCY || id == ICON_PE || id == ICON_SIRENE;
    }

    int ClampStep(int v)
    {
        const int vals[] = {1, 5, 10, 20, 50, 100};
        for (int x : vals) if (x == v) return v;
        return 5;
    }

    void StepApply(int* value, int* last)
    {
        int step = ClampStep(s_menuStep);
        int cur = *value;
        if (cur == *last + 1) *value = *last + step;
        else if (cur == *last - 1) *value = *last - step;
        *last = *value;
    }

    CVector2D AspectSize(float nativeW, float nativeH, float baseSize, float scaleX, float scaleY)
    {
        // baseSize = target size of the LONGER side; keep aspect ratio (no square squash)
        if (nativeW < 1.f) nativeW = 1.f;
        if (nativeH < 1.f) nativeH = 1.f;
        float maxSide = (nativeW > nativeH) ? nativeW : nativeH;
        float w = baseSize * (nativeW / maxSide) * scaleX;
        float h = baseSize * (nativeH / maxSide) * scaleY;
        if (w < 8.f) w = 8.f;
        if (h < 8.f) h = 8.f;
        return CVector2D(w, h);
    }

    CVector2D ControllerSize()
    {
        return AspectSize(kCtrlNativeW, kCtrlNativeH, s_ctrlSize, s_ctrlScaleX, s_ctrlScaleY);
    }

    void DestroyNode(IContainer*& c)
    {
        if (!c || !menuSZK) { c = nullptr; return; }
        auto* root = menuSZK->GetRootContainer();
        if (root) root->RemoveChild(c, true);
        c = nullptr;
    }

    void DestroyPanel()
    {
        for (int i = 0; i < ICON_COUNT; i++)
            DestroyNode(s_iconNodes[i]);
        DestroyNode(s_ctrl);
        s_panelOpen = false;
    }

    void DestroyWidget()
    {
        DestroyNode(s_widget);
    }

    int CurrentCar()
    {
        int player = GetPlayerActor();
        if (ACTOR_DEFINED(player) && IS_CHAR_IN_ANY_CAR(player))
        {
            int car = ACTOR_USED_CAR(player);
            if (car > 0 && CAR_DEFINED(car)) return car;
        }
        return -1;
    }

    bool PlayerInVehicle()
    {
        return CurrentCar() > 0;
    }

    // Mesma regra do painel do Giroflex: so em veiculo com ModelInfo configurado
    bool CanShowGiroflexUI()
    {
        if (!s_panelSystemEnabled) return false;
        auto* giro = GetGiro();
        if (!giro) return false;

        float maxDist = 2.0f;
        // 3.6: mesma distancia do painel de luzes
        maxDist = giro->GetPanelNearDistance();
        if (maxDist < 0.5f) maxDist = 0.5f;

        int car = CurrentCar();
        if (car > 0)
        {
            int model = GET_CAR_MODEL(car);
            return giro->HasModelInfo(model);
        }

        // A pe: viatura proxima com ModelInfo (igual GetPanelTargetVehicle do Giroflex)
        if (!g_playerPosition) return false;
        CVector center = *g_playerPosition;
        auto* veh = Vehicles::GetClosestVehicleNotPlayer(center, center, maxDist);
        if (!veh) return false;
        int model = 0;
        if (veh->ref > 0) model = GET_CAR_MODEL(veh->ref);
        if (model <= 0) return false;
        return giro->HasModelInfo(model);
    }

    int TargetCarForGiro()
    {
        int car = CurrentCar();
        if (car > 0) return car;
        auto* giro = GetGiro();
        float maxDist = giro ? giro->GetPanelNearDistance() : 2.0f;
        if (maxDist < 0.5f) maxDist = 0.5f;
        if (!g_playerPosition) return -1;
        CVector center = *g_playerPosition;
        auto* veh = Vehicles::GetClosestVehicleNotPlayer(center, center, maxDist);
        if (!veh || veh->ref <= 0) return -1;
        int model = GET_CAR_MODEL(veh->ref);
        if (giro && model > 0 && !giro->HasModelInfo(model)) return -1;
        return veh->ref;
    }

    
    void SafeSetBg(IContainer* node, const std::string& path)
    {
        if (!node) return;
        if (path.empty()) return;
        if (path.back() == static_cast<char>(47) || path.back() == static_cast<char>(92)) return;
        try {
            if (!std::filesystem::exists(path)) return;
            auto pos = path.find_last_of('.');
            if (pos == std::string::npos) return;
            node->SetBackgroundImage(path);
        } catch (...) {}
    }

    CRGBA ColorIdle()
    {
        return CRGBA((unsigned char)s_colIdleR, (unsigned char)s_colIdleG,
                     (unsigned char)s_colIdleB, (unsigned char)s_colIdleA);
    }
    CRGBA ColorActive()
    {
        return CRGBA((unsigned char)s_colActiveR, (unsigned char)s_colActiveG,
                     (unsigned char)s_colActiveB, (unsigned char)s_colActiveA);
    }

    bool IsActivatableIcon(int id)
    {
        return id == ICON_EMERGENCY || id == ICON_PE || id == ICON_SIRENE
            || (id >= ICON_AUX1 && id <= ICON_AUX7);
    }

    bool IconLogicOn(int id)
    {
        if (id == ICON_EMERGENCY) return s_emergencyOn;
        if (id == ICON_PE) return s_lightsOn;
        if (id == ICON_SIRENE) return s_sirenOn;
        if (id >= ICON_AUX1 && id <= ICON_AUX7)
            return s_auxOn[id - ICON_AUX1];
        return false;
    }

    // Escurece o PNG inteiro (padrao)
    CRGBA DefaultPressColor()
    {
        return CRGBA(0, 0, 0, 140);
    }

    void UpdateIconVisual(int id)
    {
        if (id < 0 || id >= ICON_COUNT) return;
        IContainer* c = s_iconNodes[id];
        if (!c) return;
        if (id == ICON_SIREN_NUM) return;

        IconDef& d = g_icons[id];
        if (std::string(d.file).empty()) return;

        bool on = IconLogicOn(id);
        // Qualquer icone: textura ON enquanto o dedo esta em cima (patterns, setas, comboio, etc.)
        if (s_pressOn[id]) on = true;
        if (id == ICON_HORN && s_hornHeld) on = true;
        if (id == ICON_PIAL && s_pialHeld) on = true;

        // Igual motor/porta: troca PNG (normal escuro vs ...on / ...on2)
        std::string file = d.file;
        if (on)
        {
            std::string useFile = FileOn(file);
            if (IsStrobeIcon(id) && d.strobe)
            {
                // fase false = on, true = on2
                useFile = d.strobePhase ? FileOn2(file) : FileOn(file);
            }
            std::string onPath = Tex(useFile);
            if (!onPath.empty() && std::filesystem::exists(onPath))
                SafeSetBg(c, onPath);
            else
            {
                // fallback: on2 -> on -> normal
                std::string p2 = Tex(FileOn(file));
                if (!p2.empty() && std::filesystem::exists(p2))
                    SafeSetBg(c, p2);
                else
                    SafeSetBg(c, Tex(file));
            }
        }
        else
        {
            d.strobePhase = false;
            d.strobeAccum = 0;
            SafeSetBg(c, Tex(file));
        }
        c->backgroundColor = CRGBA(255, 255, 255, 255);
        // sem escurecer o retangulo inteiro — so a troca de textura
        c->highlightColor = CRGBA(0, 0, 0, 0);
    }

    void ApplyIconActiveVisual(int id, bool /*active*/)
    {
        UpdateIconVisual(id);
    }

    // controlgirobase.png vs controlgirobaseon.png
    void UpdateControllerBaseTexture()
    {
        if (!s_ctrl) return;
        bool anyAux = false;
        for (int i = 0; i < 7; i++)
            if (s_auxOn[i]) { anyAux = true; break; }
        bool on = s_emergencyOn || s_lightsOn || s_sirenOn || s_hornHeld || s_pialHeld || anyAux;
        std::string path;
        if (on)
        {
            std::string onPath = Tex("controlgirobaseon.png");
            if (onPath.empty() || !std::filesystem::exists(onPath))
                path = Tex("controlgirobase.png");
            else
                path = onPath;
        }
        else
            path = Tex("controlgirobase.png");
        SafeSetBg(s_ctrl, path);
        s_ctrl->backgroundColor = CRGBA(255, 255, 255, 255);
    }

    void RefreshAllToggleVisuals()
    {
        for (int i = 0; i < ICON_COUNT; i++)
            UpdateIconVisual(i);
        UpdateControllerBaseTexture();
    }

    void SyncStateFromGiro()
    {
        int car = TargetCarForGiro();
        auto* giro = GetGiro();
        if (!giro || car <= 0) return;
        s_lightsOn = giro->GetVehiclePrevLightsState(car);
        // sirene: se interface 3.5 tem GetSirenIndex mas nao IsOn — mantemos flag local
        for (int i = 0; i < 7; i++)
        {
            if (giro->HasLightSlot(car, i))
                s_auxOn[i] = giro->IsLightSlotOn(car, i);
            else
                s_auxOn[i] = false;
        }
        // emergencia so muda pelo botao emergencia / PE off — nao sincroniza por luz+sirene
    }

    IAudio* s_hornAudio = nullptr;
    bool s_hornPlaying = false;

    void EnsureHornAudio()
    {
        if (s_hornAudio || !menuSZK) return;
        // Copia do horn.wav do Giroflex para assets/giroflex/horn.wav no policeMod
        std::string p = Tex("horn.wav");
        if (!std::filesystem::exists(p)) return;
        s_hornAudio = menuSZK->LoadAudio(p);
        if (s_hornAudio)
        {
            s_hornAudio->SetLoop(true);
            s_hornAudio->SetVolume(1.0f);
        }
    }

    void SetHornHold(bool on)
    {
        EnsureHornAudio();
        if (on)
        {
            if (s_hornAudio && !s_hornPlaying)
            {
                s_hornAudio->Play();
                s_hornPlaying = true;
            }
        }
        else
        {
            if (s_hornAudio && s_hornPlaying)
            {
                s_hornAudio->Stop();
                s_hornPlaying = false;
            }
        }
    }

    // giroflexclick.wav  = ao PRESSIONAR
    // giroflexclick2.wav = ao SOLTAR
    static IAudio* s_clickDown = nullptr;
    static IAudio* s_clickUp = nullptr;
    static bool s_clickTried = false;

    void EnsureClickAudios()
    {
        if (s_clickTried || !menuSZK) return;
        s_clickTried = true;
        if (!modData) return;
        std::string p1 = modData->GetFileFromAssets("audios/extras/giroflexclick.wav");
        std::string p2 = modData->GetFileFromAssets("audios/extras/giroflexclick2.wav");
        if (!p1.empty() && std::filesystem::exists(p1))
        {
            s_clickDown = menuSZK->LoadAudio(p1);
            if (s_clickDown) { s_clickDown->SetLoop(false); s_clickDown->SetVolume(0.7f); }
        }
        if (!p2.empty() && std::filesystem::exists(p2))
        {
            s_clickUp = menuSZK->LoadAudio(p2);
            if (s_clickUp) { s_clickUp->SetLoop(false); s_clickUp->SetVolume(0.7f); }
        }
        // se so existir o 1, usa no down; se so existir o 2, usa no up
        if (!s_clickDown && s_clickUp) s_clickDown = s_clickUp;
        if (!s_clickUp && s_clickDown) s_clickUp = s_clickDown;
    }

    static long long NowMs()
    {
        return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    void PlayClickDown()
    {
        EnsureClickAudios();
        s_lastClickDownMs = NowMs();
        if (s_clickDown) { s_clickDown->Stop(); s_clickDown->Play(); }
    }

    void PlayClickUp()
    {
        EnsureClickAudios();
        // Se soltou muito rapido (< s_clickMinMs), nao toca o som de soltar
        long long elapsed = NowMs() - s_lastClickDownMs;
        if (s_clickMinMs > 0 && elapsed < (long long)s_clickMinMs)
            return;
        if (s_clickUp) { s_clickUp->Stop(); s_clickUp->Play(); }
    }

    // legado: soltar
    void PlayClick() { PlayClickUp(); }

    void ApplyEmergency(bool on)
    {
        int car = TargetCarForGiro();
        if (car <= 0) return;
        auto* giro = GetGiro();
        if (giro)
        {
            giro->SetLights(car, on);
            giro->SetSiren(car, on);
        }
        else
        {
            FORCE_CAR_LIGHTS(car, on ? 2 : 1);
            ENABLE_CAR_SIREN(car, on);
        }
        s_emergencyOn = on;
        s_lightsOn = on;
        s_sirenOn = on;
        ApplyIconActiveVisual(ICON_EMERGENCY, on);
        ApplyIconActiveVisual(ICON_PE, s_lightsOn);
        ApplyIconActiveVisual(ICON_SIRENE, s_sirenOn);
        UpdateControllerBaseTexture();
    }

    void ApplyOff()
    {
        int car = TargetCarForGiro();
        if (car <= 0) return;
        auto* giro = GetGiro();
        if (giro)
        {
            // So desliga luzes "ativar com luzes" (SetLights) + sirene + horn
            // NAO desliga slots auxiliares
            giro->SetSiren(car, false);
            giro->SetHorn(car, false);
            giro->SetHorn2(car, false);
            giro->SetLights(car, false);
        }
        else
        {
            FORCE_CAR_LIGHTS(car, 1);
            ENABLE_CAR_SIREN(car, false);
        }
        s_emergencyOn = false;
        s_sirenOn = false;
        s_lightsOn = false;
        s_lastHornHold = false;
        s_lastHorn2Hold = false;
        SetHornHold(false);
        // aux mantem estado visual
        ApplyIconActiveVisual(ICON_EMERGENCY, false);
        ApplyIconActiveVisual(ICON_SIRENE, false);
        ApplyIconActiveVisual(ICON_PE, false);
        s_hornHeld = false;
        s_pialHeld = false;
        UpdateControllerBaseTexture();
    }

    void ApplyPE()
    {
        int car = TargetCarForGiro();
        if (car <= 0) return;
        auto* giro = GetGiro();
        s_lightsOn = !s_lightsOn;
        if (giro)
            giro->SetLights(car, s_lightsOn);
        else
            FORCE_CAR_LIGHTS(car, s_lightsOn ? 2 : 1);
        // PE sozinho NAO liga emergencia; desligar PE desliga emergencia
        if (!s_lightsOn)
            s_emergencyOn = false;
        ApplyIconActiveVisual(ICON_PE, s_lightsOn);
        ApplyIconActiveVisual(ICON_EMERGENCY, s_emergencyOn);
        UpdateControllerBaseTexture();
    }

    void ApplySirenToggle()
    {
        int car = TargetCarForGiro();
        if (car <= 0) return;
        auto* giro = GetGiro();
        s_sirenOn = !s_sirenOn;
        if (giro)
            giro->SetSiren(car, s_sirenOn);
        else
            ENABLE_CAR_SIREN(car, s_sirenOn);
        // desligar so a sirene NAO desliga emergencia (fica luz/estado emergencia)
        ApplyIconActiveVisual(ICON_SIRENE, s_sirenOn);
        ApplyIconActiveVisual(ICON_EMERGENCY, s_emergencyOn);
        ApplyIconActiveVisual(ICON_PE, s_lightsOn);
        UpdateControllerBaseTexture();
    }

    void ApplyPattern(int switchId)
    {
        int car = TargetCarForGiro();
        if (car <= 0) return;
        auto* giro = GetGiro();
        if (giro) giro->AdvancePattern(car, switchId);
    }

    void ApplySlot(int auxIndex)
    {
        int slot = auxIndex; // 0..6
        int car = TargetCarForGiro();
        if (car <= 0) return;
        auto* giro = GetGiro();
        if (!giro) return;
        if (!giro->HasLightSlot(car, slot)) return;
        giro->ToggleLightSlot(car, slot);
        s_auxOn[slot] = giro->IsLightSlotOn(car, slot);
        ApplyIconActiveVisual(ICON_AUX1 + slot, s_auxOn[slot]);
        UpdateControllerBaseTexture();
    }

    void ApplyComboio()
    {
        int car = TargetCarForGiro();
        if (car <= 0) return;
        auto* giro = GetGiro();
        if (giro) giro->SyncPatternsComboio(car);
    }

    void RefreshSirenNum()
    {
        if (!s_iconNodes[ICON_SIREN_NUM]) return;
        int car = TargetCarForGiro();
        auto* giro = GetGiro();
        int idx = 0;
        int count = 0;
        if (giro && car > 0)
        {
            idx = giro->GetSirenIndex(car);
            count = giro->GetSirenCount(car);
        }
        // so o numero (texto nativo do MenuSZK), sem quadrado/textura
        auto* n = s_iconNodes[ICON_SIREN_NUM];
        n->text = std::to_string(idx + 1);
        n->drawBackground = false;
        n->backgroundColor = CRGBA(0, 0, 0, 0);
        n->highlightColor = CRGBA(0, 0, 0, 0);
        // tamanho do numero acompanha size do icone
        float sz = g_icons[ICON_SIREN_NUM].size * g_icons[ICON_SIREN_NUM].scaleY;
        if (sz < 12.f) sz = 12.f;
        n->textFont.fontSize = sz / 28.0f;
        n->textFont.color = CRGBA(255, 255, 255, 255);
        n->textHorizontalAlign = HorizontalAlign::Middle;
        n->textVerticalAlign = VerticalAlign::Middle;
        (void)count;
    }

    void ApplyNextSiren()
    {
        int car = TargetCarForGiro();
        if (car <= 0) return;
        auto* giro = GetGiro();
        if (giro) giro->NextSiren(car);
        RefreshSirenNum();
    }

    void ApplyPrevSiren()
    {
        int car = TargetCarForGiro();
        if (car <= 0) return;
        auto* giro = GetGiro();
        if (giro) giro->PrevSiren(car);
        RefreshSirenNum();
    }

    bool HasAbordagemTarget(float maxDistance, bool requireInFront)
    {
        // Mesma regra do Pullover: frente ate 15m primeiro, senao lado
        return Pullover::HasClosestTarget(maxDistance, requireInFront);
    }

    void StartAbordagemFlash()
    {
        if (!s_abordFlashEnabled) return;
        auto* giro = GetGiro();
        int car = TargetCarForGiro();
        if (!giro || car <= 0) return; // sem giroflex / sem config: nao crasha
        if (!giro->HasModelInfo(GET_CAR_MODEL(car))) return;

        s_abordPrevLights = giro->GetVehiclePrevLightsState(car);
        s_abordFlashCar = car;
        s_abordFlashLeft = s_abordTimes;
        if (s_abordFlashLeft < 1) s_abordFlashLeft = 1;
        if (s_abordFlashLeft > 3) s_abordFlashLeft = 3;
        s_abordFlashStep = 0;
        s_abordFlashAccum = 0;
        s_abordFlashRunning = true;
        try { giro->SetLights(car, true); } catch (...) { s_abordFlashRunning = false; }
    }

    void TickAbordagemFlash(float dtMs)
    {
        if (!s_abordFlashRunning) return;
        auto* giro = GetGiro();
        int car = s_abordFlashCar;
        if (!giro || car <= 0 || !CAR_DEFINED(car))
        {
            s_abordFlashRunning = false;
            return;
        }
        int onMs = s_abordOnMs; if (onMs < 100) onMs = 100; if (onMs > 1000) onMs = 1000;
        int offMs = s_abordOffMs; if (offMs < 100) offMs = 100; if (offMs > 1000) offMs = 1000;
        int wait = (s_abordFlashStep == 0) ? onMs : offMs;
        s_abordFlashAccum += (int)dtMs;
        if (s_abordFlashAccum < wait) return;
        s_abordFlashAccum = 0;
        try {
            if (s_abordFlashStep == 0)
            {
                giro->SetLights(car, false);
                s_abordFlashStep = 1;
            }
            else
            {
                s_abordFlashLeft--;
                if (s_abordFlashLeft <= 0)
                {
                    s_abordFlashRunning = false;
                    giro->SetLights(car, s_abordPrevLights);
                }
                else
                {
                    giro->SetLights(car, true);
                    s_abordFlashStep = 0;
                }
            }
        } catch (...) {
            s_abordFlashRunning = false;
        }
    }

    void ApplyAbordagem()
    {
        int player = GetPlayerActor();
        if (!ACTOR_DEFINED(player)) return;

        // so age se houver alvo (ped ou veiculo); sem mensagem se nao houver
        bool inCar = IS_CHAR_IN_ANY_CAR(player);
        float dist = inCar ? 21.0f : 4.0f;
        bool front = inCar;
        if (!HasAbordagemTarget(dist, front)) return;

        // abordagem do painel: so ordem de parada, NAO abre menu
        // menu so na maozinha do veiculo/ped (Vehicle.cpp / Ped.cpp)
        if (inCar)
            Pullover::TryPulloverFromVehicle();
        else
            Pullover::TryPulloverClosestTarget(dist, front);

        StartAbordagemFlash();
    }

    void OnIconClick(int id)
    {
        if (s_dragEdit && s_editingIcon == id) return;

        PlayClickUp(); // som ao SOLTAR

        if (id == ICON_SWITCH)
        {
            s_page = (s_page == 0) ? 1 : 0;
            GiroflexPanelSystem::ClosePanel();
            GiroflexPanelSystem::TogglePanel();
            return;
        }
        if (id == ICON_EMERGENCY) { ApplyEmergency(!s_emergencyOn); return; }
        if (id == ICON_OFF) { ApplyOff(); return; }
        if (id == ICON_PE) { ApplyPE(); return; }
        if (id == ICON_SIRENE) { ApplySirenToggle(); return; }
        if (id == ICON_PATTERN1) { ApplyPattern(1); return; }
        if (id == ICON_PATTERN2) { ApplyPattern(2); return; }
        if (id == ICON_COMBOIO) { ApplyComboio(); return; }
        if (id == ICON_ABORDAGEM) { ApplyAbordagem(); return; }
        if (id == ICON_LEFT) { ApplyPrevSiren(); return; }
        if (id == ICON_RIGHT) { ApplyNextSiren(); return; }
        if (id >= ICON_AUX1 && id <= ICON_AUX7)
        {
            ApplySlot(id - ICON_AUX1);
            return;
        }
        // HORN handled by hold in Update; PIAL no function
        // ICON_SIREN_NUM no click
    }

    // Escala X/Y separada: posicao em X segue largura do controlador, Y a altura.
    // Assim os icones nao desalinham quando so escala X ou so Y muda (igual tamanho uniforme).
    void OnControllerScaleChanged(float oldSize, float oldSx, float oldSy)
    {
        CVector2D oldSz = AspectSize(kCtrlNativeW, kCtrlNativeH, oldSize, oldSx, oldSy);
        CVector2D newSz = ControllerSize();
        float ratioX = (oldSz.x > 1.f) ? (newSz.x / oldSz.x) : 1.f;
        float ratioY = (oldSz.y > 1.f) ? (newSz.y / oldSz.y) : 1.f;
        if (ratioX < 0.01f) ratioX = 0.01f;
        if (ratioY < 0.01f) ratioY = 0.01f;
        float ratioSize = (ratioX + ratioY) * 0.5f;
        if (ratioSize < 0.01f) ratioSize = 0.01f;

        for (int i = 0; i < ICON_COUNT; i++)
        {
            if (s_syncScale)
            {
                g_icons[i].size *= ratioSize;
                if (g_icons[i].size < 12.f) g_icons[i].size = 12.f;
                if (g_icons[i].size > 300.f) g_icons[i].size = 300.f;
            }
            // offset sempre acompanha eixo correspondente (mesmo sem sync de tamanho)
            g_icons[i].offX *= ratioX;
            g_icons[i].offY *= ratioY;
        }
    }

    void LayoutIcon(int i)
    {
        IContainer* c = s_iconNodes[i];
        if (!c || !s_ctrl) return;
        IconDef& d = g_icons[i];
        bool show = (d.page == 2) || (d.page == s_page);
        // AUX1-7 so se o veiculo tiver o light slot (0..6)
        if (i >= ICON_AUX1 && i <= ICON_AUX7)
        {
            int car = TargetCarForGiro();
            auto* giro = GetGiro();
            int slot = i - ICON_AUX1;
            if (!giro || car <= 0 || !giro->HasLightSlot(car, slot))
                show = false;
        }
        // Em edicao de arraste, mantem o icone visivel mesmo se pagina diferente
        if (s_dragEdit && s_editingIcon == i) show = true;
        c->isVisible = show;
        CVector2D csz = ControllerSize();
        CVector2D isz = AspectSize(d.nativeW, d.nativeH, d.size, d.scaleX, d.scaleY);
        c->size = isz;
        // Nao sobrescrever posicao enquanto arrasta este icone (senao o drag nao gruda)
        if (!(s_dragEdit && s_editingIcon == i))
        {
            c->localOffset = CVector2D(
                s_ctrlX + d.defRelX * csz.x + d.offX,
                s_ctrlY + d.defRelY * csz.y + d.offY
            );
        }
        c->canBeDragged = (s_dragEdit && s_editingIcon == i);
        // visuais ativos aplicados em RefreshAllToggleVisuals
    }

    void BuildPanel()
    {
        if (!menuSZK || !CanShowGiroflexUI()) return;
        DestroyPanel();
        auto* root = menuSZK->GetRootContainer();
        if (!root) return;

        CVector2D csz = ControllerSize();
        s_ctrl = menuSZK->CreateContainer("giroflex_ctrl");
        s_ctrl->localOffset = CVector2D(s_ctrlX, s_ctrlY);
        s_ctrl->size = csz;
        s_ctrl->horizontalAlign = HorizontalAlign::Left;
        s_ctrl->verticalAlign = VerticalAlign::Top;
        s_ctrl->drawBackground = true;
        s_ctrl->backgroundColor = CRGBA(255, 255, 255, 255);
        s_ctrl->clickThroughMode = ClickThroughMode::ClickThroughThisOnly;
        s_ctrl->hideWhenPauseGame = true;
        auto basePath = Tex("controlgirobase.png");
        SafeSetBg(s_ctrl, basePath);
        if (!std::filesystem::exists(basePath) || basePath.empty())
            s_ctrl->backgroundColor = CRGBA(30, 30, 35, 220);
        root->AddChild(s_ctrl);

        for (int i = 0; i < ICON_COUNT; i++)
        {
            IconDef& d = g_icons[i];
            auto path = Tex(d.file);
            auto* node = menuSZK->CreateContainer(std::string("giro_icon_") + d.file);
            node->drawBackground = true;
            node->backgroundColor = CRGBA(255, 255, 255, 255);
            node->clickThroughMode = ClickThroughMode::CantClickThrough;
            node->hideWhenPauseGame = true;
            // ICON_SIREN_NUM: so texto, sem textura
            if (i == ICON_SIREN_NUM)
            {
                node->drawBackground = false;
                node->backgroundColor = CRGBA(0, 0, 0, 0);
                node->highlightColor = CRGBA(0, 0, 0, 0);
            }
            else if (!std::string(d.file).empty())
            {
                SafeSetBg(node, path);
            }
            int id = i;
            // Highlight de pressionado ja configurado (1o clique mostra)
            {
                CRGBA press = ColorActive();
                if (press.a < 40) press.a = 160;
                node->highlightColor = press;
            }
            node->onClick->Add([id]() {
                UpdateIconVisual(id);
                OnIconClick(id);
            });
            root->AddChild(node);
            s_iconNodes[i] = node;
            LayoutIcon(i);
        }
        s_panelOpen = true;
        SyncStateFromGiro();
        RefreshAllToggleVisuals();
        RefreshSirenNum();
    }

    void BuildWidget()
    {
        if (!menuSZK) return;
        DestroyWidget();
        if (!s_widgetEnabled) return;
        auto* root = menuSZK->GetRootContainer();
        if (!root) return;
        auto path = Tex("widget_giroflexpanel.png");
        if (!std::filesystem::exists(path))
            path = Tex("icongiroemergencia.png");
        s_widget = menuSZK->CreateContainer("giroflex_widget");
        s_widget->hideWhenPauseGame = true;
        s_widget->localOffset = CVector2D(s_widgetX, s_widgetY);
        // widget can be near-square but still aspect-correct from source
        s_widget->size = AspectSize(128, 128, s_widgetSize, 1.f, 1.f);
        s_widget->drawBackground = true;
        s_widget->backgroundColor = CRGBA(255, 255, 255, 255);
        s_widget->clickThroughMode = ClickThroughMode::CantClickThrough;
        SafeSetBg(s_widget, path);
        s_widget->onClick->Add([]() { GiroflexPanelSystem::TogglePanel(); });
        s_widget->isVisible = false;
        root->AddChild(s_widget);
    }
}

void GiroflexPanelSystem::LoadSettings()
{
    IniReaderWriter ini;
    auto path = SettingsPath();
    if (!std::filesystem::exists(path) || !ini.LoadFromFile(path))
        return;

    s_ctrlX = (float)ini.GetDouble("controller", "x", s_ctrlX);
    s_ctrlY = (float)ini.GetDouble("controller", "y", s_ctrlY);
    s_ctrlSize = (float)ini.GetDouble("controller", "size", s_ctrlSize);
    s_ctrlScaleX = (float)ini.GetDouble("controller", "scale_x", s_ctrlScaleX);
    s_ctrlScaleY = (float)ini.GetDouble("controller", "scale_y", s_ctrlScaleY);

    s_widgetX = (float)ini.GetDouble("widget", "x", s_widgetX);
    s_widgetY = (float)ini.GetDouble("widget", "y", s_widgetY);
    s_widgetSize = (float)ini.GetDouble("widget", "size", s_widgetSize);
    s_widgetEnabled = ini.GetInt("widget", "enabled", 1) != 0;
    s_menuStep = ClampStep(ini.GetInt("ui", "step", s_menuStep));
    s_syncScale = ini.GetInt("ui", "sync_scale", 1) != 0;
    s_dragEdit = ini.GetInt("ui", "drag_edit", 0) != 0;
    s_panelSystemEnabled = ini.GetInt("ui", "panel_enabled", 1) != 0;
    s_clickMinMs = ini.GetInt("ui", "click_min_ms", 500);
    if (s_clickMinMs < 100) s_clickMinMs = 100;
    if (s_clickMinMs > 2000) s_clickMinMs = 2000;
    s_clickMinMs = (s_clickMinMs / 100) * 100;
    if (s_clickMinMs < 100) s_clickMinMs = 100;
    s_abordFlashEnabled = ini.GetInt("abordagem", "giroflex", 1) != 0;
    s_abordOnMs = ini.GetInt("abordagem", "on_ms", 500);
    s_abordOffMs = ini.GetInt("abordagem", "off_ms", 500);
    s_abordTimes = ini.GetInt("abordagem", "times", 2);
    if (s_abordOnMs < 100) s_abordOnMs = 100; if (s_abordOnMs > 1000) s_abordOnMs = 1000;
    if (s_abordOffMs < 100) s_abordOffMs = 100; if (s_abordOffMs > 1000) s_abordOffMs = 1000;
    if (s_abordTimes < 1) s_abordTimes = 1; if (s_abordTimes > 3) s_abordTimes = 3;

    s_colIdleR = ini.GetInt("colors", "idle_r", s_colIdleR);
    s_colIdleG = ini.GetInt("colors", "idle_g", s_colIdleG);
    s_colIdleB = ini.GetInt("colors", "idle_b", s_colIdleB);
    s_colIdleA = ini.GetInt("colors", "idle_a", s_colIdleA);
    s_colActiveR = ini.GetInt("colors", "active_r", s_colActiveR);
    s_colActiveG = ini.GetInt("colors", "active_g", s_colActiveG);
    s_colActiveB = ini.GetInt("colors", "active_b", s_colActiveB);
    s_colActiveA = ini.GetInt("colors", "active_a", s_colActiveA);
    s_lastCtrlSize = s_ctrlSize;
    s_lastCtrlScaleX = s_ctrlScaleX;
    s_lastCtrlScaleY = s_ctrlScaleY;

    for (int i = 0; i < ICON_COUNT; i++)
    {
        std::string sec = std::string("icon_") + std::to_string(i);
        g_icons[i].offX = (float)ini.GetDouble(sec, "off_x", g_icons[i].offX);
        g_icons[i].offY = (float)ini.GetDouble(sec, "off_y", g_icons[i].offY);
        g_icons[i].size = (float)ini.GetDouble(sec, "size", g_icons[i].size);
        g_icons[i].scaleX = (float)ini.GetDouble(sec, "scale_x", g_icons[i].scaleX);
        g_icons[i].scaleY = (float)ini.GetDouble(sec, "scale_y", g_icons[i].scaleY);
        g_icons[i].defRelX = (float)ini.GetDouble(sec, "rel_x", g_icons[i].defRelX);
        g_icons[i].defRelY = (float)ini.GetDouble(sec, "rel_y", g_icons[i].defRelY);
        g_icons[i].activatable = ini.GetInt(sec, "activatable", 0) != 0;
        g_icons[i].actR = ini.GetInt(sec, "act_r", 0);
        g_icons[i].actG = ini.GetInt(sec, "act_g", 0);
        g_icons[i].actB = ini.GetInt(sec, "act_b", 0);
        g_icons[i].actA = ini.GetInt(sec, "act_a", 140);
        g_icons[i].strobe = ini.GetInt(sec, "strobe", 0) != 0;
        int sms = ini.GetInt(sec, "strobe_ms", 100);
        if (sms < 10) sms = 10;
        if (sms > 100) sms = 100;
        g_icons[i].strobeMs = sms;
        g_icons[i].strobePhase = false;
        g_icons[i].strobeAccum = 0;
    }
}

void GiroflexPanelSystem::SaveSettings()
{
    IniReaderWriter ini;
    auto path = SettingsPath();
    if (std::filesystem::exists(path))
        ini.LoadFromFile(path);

    ini.Set("controller", "x", std::to_string((int)s_ctrlX));
    ini.Set("controller", "y", std::to_string((int)s_ctrlY));
    ini.Set("controller", "size", std::to_string((int)s_ctrlSize));
    ini.Set("controller", "scale_x", std::to_string(s_ctrlScaleX));
    ini.Set("controller", "scale_y", std::to_string(s_ctrlScaleY));
    ini.Set("widget", "x", std::to_string((int)s_widgetX));
    ini.Set("widget", "y", std::to_string((int)s_widgetY));
    ini.Set("widget", "size", std::to_string((int)s_widgetSize));
    ini.SetInt("widget", "enabled", s_widgetEnabled ? 1 : 0);
    ini.SetInt("ui", "step", s_menuStep);
    ini.SetInt("ui", "sync_scale", s_syncScale ? 1 : 0);
    ini.SetInt("ui", "drag_edit", s_dragEdit ? 1 : 0);
    ini.SetInt("ui", "panel_enabled", s_panelSystemEnabled ? 1 : 0);
    ini.SetInt("ui", "click_min_ms", s_clickMinMs);
    ini.SetInt("abordagem", "giroflex", s_abordFlashEnabled ? 1 : 0);
    ini.SetInt("abordagem", "on_ms", s_abordOnMs);
    ini.SetInt("abordagem", "off_ms", s_abordOffMs);
    ini.SetInt("abordagem", "times", s_abordTimes);

    ini.SetInt("colors", "idle_r", s_colIdleR);
    ini.SetInt("colors", "idle_g", s_colIdleG);
    ini.SetInt("colors", "idle_b", s_colIdleB);
    ini.SetInt("colors", "idle_a", s_colIdleA);
    ini.SetInt("colors", "active_r", s_colActiveR);
    ini.SetInt("colors", "active_g", s_colActiveG);
    ini.SetInt("colors", "active_b", s_colActiveB);
    ini.SetInt("colors", "active_a", s_colActiveA);

    for (int i = 0; i < ICON_COUNT; i++)
    {
        std::string sec = std::string("icon_") + std::to_string(i);
        ini.Set(sec, "off_x", std::to_string((int)g_icons[i].offX));
        ini.Set(sec, "off_y", std::to_string((int)g_icons[i].offY));
        ini.Set(sec, "size", std::to_string((int)g_icons[i].size));
        ini.Set(sec, "scale_x", std::to_string(g_icons[i].scaleX));
        ini.Set(sec, "scale_y", std::to_string(g_icons[i].scaleY));
        ini.Set(sec, "rel_x", std::to_string(g_icons[i].defRelX));
        ini.Set(sec, "rel_y", std::to_string(g_icons[i].defRelY));
        ini.SetInt(sec, "activatable", g_icons[i].activatable ? 1 : 0);
        ini.SetInt(sec, "act_r", g_icons[i].actR);
        ini.SetInt(sec, "act_g", g_icons[i].actG);
        ini.SetInt(sec, "act_b", g_icons[i].actB);
        ini.SetInt(sec, "act_a", g_icons[i].actA);
        ini.SetInt(sec, "strobe", g_icons[i].strobe ? 1 : 0);
        ini.SetInt(sec, "strobe_ms", g_icons[i].strobeMs);
    }
    ini.SaveToFile(path);
}

void GiroflexPanelSystem::SetWidgetMenuReturn(int v)
{
    s_widgetMenuReturn = v;
}

void GiroflexPanelSystem::Initialize()
{
    LoadSettings();
}

void GiroflexPanelSystem::OnPlayerReady()
{
    LoadSettings();
    SaveSettings();
    BuildWidget();
}

void GiroflexPanelSystem::ClosePanel()
{
    try {
        s_hornHeld = false;
        s_pialHeld = false;
        s_lastHornHold = false;
        s_lastHorn2Hold = false;
        for (int i = 0; i < ICON_COUNT; i++)
            s_pressOn[i] = false;
        SetHornHold(false);
        DestroyPanel();
    } catch (...) {
        s_ctrl = nullptr;
        s_panelOpen = false;
        for (int i = 0; i < ICON_COUNT; i++)
            s_iconNodes[i] = nullptr;
    }
}

void GiroflexPanelSystem::TogglePanel()
{
    if (s_panelOpen)
    {
        SetHornHold(false);
        ClosePanel();
        return;
    }
    if (!CanShowGiroflexUI()) return;
    BuildPanel();
}

void GiroflexPanelSystem::Update(float dtMs)
{
    if (!menuSZK) return;
    TickAbordagemFlash(dtMs);
    bool canShow = CanShowGiroflexUI();

    // Auto-abrir painel em modo arraste para conseguir mover
    if (s_dragEdit && s_editingIcon >= 0 && canShow && !s_panelOpen)
        BuildPanel();

    if (s_widget)
    {
        s_widget->isVisible = s_widgetEnabled && canShow;
        s_widget->localOffset = CVector2D(s_widgetX, s_widgetY);
        s_widget->size = AspectSize(128, 128, s_widgetSize, 1.f, 1.f);
    }
    else if (s_widgetEnabled)
    {
        BuildWidget();
    }

    if (s_panelOpen && !canShow)
    {
        SetHornHold(false);
        ClosePanel();
        return;
    }

    if (s_panelOpen && s_ctrl)
    {
        CVector2D csz = ControllerSize();
        s_ctrl->localOffset = CVector2D(s_ctrlX, s_ctrlY);
        s_ctrl->size = csz;
        for (int i = 0; i < ICON_COUNT; i++)
            LayoutIcon(i);

        // Estrobo: pisca on <-> on2 enquanto o icone esta ativo
        {
            static const int kStrobeIds[] = { ICON_EMERGENCY, ICON_PE, ICON_SIRENE };
            for (int k = 0; k < 3; k++)
            {
                int id = kStrobeIds[k];
                IconDef& d = g_icons[id];
                if (!d.strobe || !IconLogicOn(id))
                {
                    if (d.strobePhase || d.strobeAccum != 0)
                    {
                        d.strobePhase = false;
                        d.strobeAccum = 0;
                        UpdateIconVisual(id);
                    }
                    continue;
                }
                int period = d.strobeMs;
                if (period < 10) period = 10;
                if (period > 100) period = 100;
                d.strobeAccum += (int)dtMs;
                if (d.strobeAccum >= period)
                {
                    d.strobeAccum = 0;
                    d.strobePhase = !d.strobePhase;
                    UpdateIconVisual(id);
                }
            }
        }

        // Textura ON enquanto o dedo esta em cima + som de PRESSIONAR
        {
            static const int kPressIcons[] = {
                ICON_SWITCH, ICON_PATTERN1, ICON_PATTERN2,
                ICON_ABORDAGEM, ICON_COMBOIO, ICON_PATRULHA,
                ICON_LEFT, ICON_RIGHT, ICON_OFF,
                ICON_HORN, ICON_PIAL
            };
            for (int k = 0; k < (int)(sizeof(kPressIcons)/sizeof(kPressIcons[0])); k++)
            {
                int id = kPressIcons[k];
                bool over = false;
                if (s_iconNodes[id] && s_iconNodes[id]->isVisible)
                    over = s_iconNodes[id]->isAnyPointerOver;
                if (over != s_pressOn[id])
                {
                    if (over && !s_pressOn[id])
                        PlayClickDown(); // acabou de PRESSIONAR
                    s_pressOn[id] = over;
                    UpdateIconVisual(id);
                }
            }
        }

        // Demais botoes (emergencia, PE, sirene, aux...): som no pressionar
        {
            static bool s_wasOver[ICON_COUNT] = {};
            for (int id = 0; id < ICON_COUNT; id++)
            {
                // ja tratados acima (momentary)
                if (id == ICON_SWITCH || id == ICON_PATTERN1 || id == ICON_PATTERN2
                    || id == ICON_ABORDAGEM || id == ICON_COMBOIO || id == ICON_PATRULHA
                    || id == ICON_LEFT || id == ICON_RIGHT || id == ICON_OFF
                    || id == ICON_HORN || id == ICON_PIAL)
                {
                    s_wasOver[id] = s_pressOn[id];
                    continue;
                }
                bool over = false;
                if (s_iconNodes[id] && s_iconNodes[id]->isVisible)
                    over = s_iconNodes[id]->isAnyPointerOver;
                if (over && !s_wasOver[id])
                    PlayClickDown();
                s_wasOver[id] = over;
            }
        }

        // Horn: so chama SetHorn quando o estado muda (evita bug de som a cada frame)
        {
            bool hold = false;
            if (s_iconNodes[ICON_HORN] && s_iconNodes[ICON_HORN]->isVisible)
                hold = s_iconNodes[ICON_HORN]->isAnyPointerOver;
            if (hold != s_lastHornHold)
            {
                // press: PlayClickDown ja no bloco de press; soltar: click2
                if (!hold && s_lastHornHold)
                    PlayClickUp();
                s_lastHornHold = hold;
                s_hornHeld = hold;
                UpdateIconVisual(ICON_HORN);
                UpdateControllerBaseTexture();
                int car = TargetCarForGiro();
                auto* giro = GetGiro();
                if (giro && car > 0)
                    giro->SetHorn(car, hold);
                else
                    SetHornHold(hold);
            }
        }

        // Pial = Horn2 (segurar)
        {
            bool hold2 = false;
            if (s_iconNodes[ICON_PIAL] && s_iconNodes[ICON_PIAL]->isVisible)
                hold2 = s_iconNodes[ICON_PIAL]->isAnyPointerOver;
            if (hold2 != s_lastHorn2Hold)
            {
                if (!hold2 && s_lastHorn2Hold)
                    PlayClickUp();
                s_lastHorn2Hold = hold2;
                s_pialHeld = hold2;
                UpdateIconVisual(ICON_PIAL);
                UpdateControllerBaseTexture();
                int car = TargetCarForGiro();
                auto* giro = GetGiro();
                if (giro && car > 0)
                    giro->SetHorn2(car, hold2);
            }
        }
        RefreshSirenNum();

        // Arraste: le offset do icone em edicao
        if (s_dragEdit && s_editingIcon >= 0 && s_editingIcon < ICON_COUNT)
        {
            IContainer* c = s_iconNodes[s_editingIcon];
            if (c)
            {
                IconDef& d = g_icons[s_editingIcon];
                float absX = c->localOffset.x;
                float absY = c->localOffset.y;
                float expectX = s_ctrlX + d.defRelX * csz.x;
                float expectY = s_ctrlY + d.defRelY * csz.y;
                float nox = absX - expectX;
                float noy = absY - expectY;
                if ((int)nox != (int)d.offX || (int)noy != (int)d.offY)
                {
                    d.offX = nox;
                    d.offY = noy;
                    // nao spam save todo frame: a cada mudanca int ja ok
                    static int lastSaveX = 0x7fffffff, lastSaveY = 0x7fffffff;
                    if ((int)nox != lastSaveX || (int)noy != lastSaveY)
                    {
                        lastSaveX = (int)nox; lastSaveY = (int)noy;
                        GiroflexPanelSystem::SaveSettings();
                    }
                }
            }
        }
    }
    else
    {
        SetHornHold(false);
    }
}

// ---- Menus ----

void GiroflexPanelSystem::OpenWidgetConfigMenu()
{
    LoadSettings();
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_widget_giroflex"));
    auto save = []() { GiroflexPanelSystem::SaveSettings(); };

    {
        static int en = 1; en = s_widgetEnabled ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_on") + std::string(" / ") + GetTranslatedText("t_off"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(en);
        opt->onOptionChange->Add([opt, save]() {
            s_widgetEnabled = opt->GetCurrentOptionValue() == 1;
            save(); BuildWidget();
        });
    }
    static int wx, wy, wsz, lwx, lwy, lwsz;
    wx = (int)s_widgetX; wy = (int)s_widgetY; wsz = (int)s_widgetSize;
    lwx = wx; lwy = wy; lwsz = wsz;
    auto px = window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_x"), &wx, -500, 4000);
    px->addBy = 1;
    px->onOptionChange->Add([save]() { StepApply(&wx, &lwx); s_widgetX = (float)wx; save(); });
    auto py = window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_y"), &wy, -500, 4000);
    py->addBy = 1;
    py->onOptionChange->Add([save]() { StepApply(&wy, &lwy); s_widgetY = (float)wy; save(); });
    auto ps = window->AddIntRange(GetTranslatedText("t_giroflex_size"), &wsz, 30, 300);
    ps->addBy = 1;
    ps->onOptionChange->Add([save]() { StepApply(&wsz, &lwsz); s_widgetSize = (float)wsz; save(); });

    // Passo
    static int stepIdx = 0;
    int vals[6] = {1,5,10,20,50,100};
    stepIdx = 0;
    for (int i = 0; i < 6; i++) if (vals[i] == s_menuStep) stepIdx = i;
    auto step = window->AddOptions(GetTranslatedText("t_seatbelt_step"));
    step->AddOption("1",0); step->AddOption("5",1); step->AddOption("10",2);
    step->AddOption("20",3); step->AddOption("50",4); step->AddOption("100",5);
    step->SetOptionIndex(stepIdx);
    step->onOptionChange->Add([step, save]() {
        int vals2[6]={1,5,10,20,50,100};
        int v = step->GetCurrentOptionValue();
        if (v >= 0 && v < 6) s_menuStep = vals2[v];
        save();
    });

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        SaveSettings();
        window->Close();
        if (s_widgetMenuReturn == 1)
            GiroflexPanelSystem::OpenMainConfigMenu();
        else
            TestWindow::OpenWidgetsMenu(); // volta pra Testes > Widgets
    });
}

void GiroflexPanelSystem::OpenControllerConfigMenu()
{
    LoadSettings();
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_giroflex_controller"));
    auto save = []() { GiroflexPanelSystem::SaveSettings(); };

    static int cx, cy, csz, lcx, lcy, lcsz;
    cx = (int)s_ctrlX; cy = (int)s_ctrlY; csz = (int)s_ctrlSize;
    lcx = cx; lcy = cy; lcsz = csz;
    auto px = window->AddIntRange("Controller X", &cx, -500, 4000);
    px->addBy = 1;
    px->onOptionChange->Add([save]() { StepApply(&cx, &lcx); s_ctrlX = (float)cx; save(); });
    auto py = window->AddIntRange("Controller Y", &cy, -500, 4000);
    py->addBy = 1;
    py->onOptionChange->Add([save]() { StepApply(&cy, &lcy); s_ctrlY = (float)cy; save(); });
    auto ps = window->AddIntRange(GetTranslatedText("t_giroflex_size"), &csz, 80, 2000);
    ps->addBy = 1;
    ps->onOptionChange->Add([save]() {
        StepApply(&csz, &lcsz);
        float oldS = s_ctrlSize, oldSx = s_ctrlScaleX, oldSy = s_ctrlScaleY;
        s_ctrlSize = (float)csz;
        OnControllerScaleChanged(oldS, oldSx, oldSy);
        s_lastCtrlSize = s_ctrlSize;
        save();
    });

    static int sx, sy, lsx, lsy;
    sx = (int)(s_ctrlScaleX * 100); sy = (int)(s_ctrlScaleY * 100);
    lsx = sx; lsy = sy;
    auto ox = window->AddIntRange(GetTranslatedText("t_giroflex_scale_x"), &sx, 20, 300);
    ox->addBy = 1;
    ox->onOptionChange->Add([save]() {
        StepApply(&sx, &lsx); if (sx < 20) sx = 20;
        float oldS = s_ctrlSize, oldSx = s_ctrlScaleX, oldSy = s_ctrlScaleY;
        s_ctrlScaleX = sx / 100.f;
        OnControllerScaleChanged(oldS, oldSx, oldSy);
        s_lastCtrlScaleX = s_ctrlScaleX;
        save();
    });
    auto oy = window->AddIntRange(GetTranslatedText("t_giroflex_scale_y"), &sy, 20, 300);
    oy->addBy = 1;
    oy->onOptionChange->Add([save]() {
        StepApply(&sy, &lsy); if (sy < 20) sy = 20;
        float oldS = s_ctrlSize, oldSx = s_ctrlScaleX, oldSy = s_ctrlScaleY;
        s_ctrlScaleY = sy / 100.f;
        OnControllerScaleChanged(oldS, oldSx, oldSy);
        s_lastCtrlScaleY = s_ctrlScaleY;
        save();
    });

    {
        static int sync = 1; sync = s_syncScale ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_giroflex_sync_scale"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(sync);
        opt->onOptionChange->Add([opt, save]() {
            s_syncScale = opt->GetCurrentOptionValue() == 1;
            save();
        });
    }

    static int stepIdx = 0;
    int vals[6] = {1,5,10,20,50,100};
    stepIdx = 0;
    for (int i = 0; i < 6; i++) if (vals[i] == s_menuStep) stepIdx = i;
    auto step = window->AddOptions(GetTranslatedText("t_seatbelt_step"));
    step->AddOption("1",0); step->AddOption("5",1); step->AddOption("10",2);
    step->AddOption("20",3); step->AddOption("50",4); step->AddOption("100",5);
    step->SetOptionIndex(stepIdx);
    step->onOptionChange->Add([step, save]() {
        int vals2[6]={1,5,10,20,50,100};
        int v = step->GetCurrentOptionValue();
        if (v >= 0 && v < 6) s_menuStep = vals2[v];
        save();
    });


    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        SaveSettings(); window->Close(); GiroflexPanelSystem::OpenMainConfigMenu();
    });
}

void GiroflexPanelSystem::OpenIconConfigMenu(int iconIndex)
{
    if (iconIndex < 0 || iconIndex >= ICON_COUNT) return;
    LoadSettings();
    s_editingIcon = iconIndex;
    IconDef& d = g_icons[iconIndex];
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, d.nameKey);
    auto save = []() { GiroflexPanelSystem::SaveSettings(); };

    {
        static int drag = 0; drag = s_dragEdit ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_giroflex_drag_icon"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(drag);
        opt->onOptionChange->Add([opt, save]() {
            s_dragEdit = opt->GetCurrentOptionValue() == 1;
            save();
        });
    }

    static int ox, oy, sz, sx, sy;
    static int lox, loy, lsz, lsx, lsy;
    ox = (int)d.offX; oy = (int)d.offY; sz = (int)d.size;
    sx = (int)(d.scaleX * 100); sy = (int)(d.scaleY * 100);
    lox = ox; loy = oy; lsz = sz; lsx = sx; lsy = sy;

    auto px = window->AddIntRange("Offset X", &ox, -800, 800);
    px->addBy = 1;
    px->onOptionChange->Add([iconIndex, save]() {
        StepApply(&ox, &lox); g_icons[iconIndex].offX = (float)ox; save();
    });
    auto py = window->AddIntRange("Offset Y", &oy, -800, 800);
    py->addBy = 1;
    py->onOptionChange->Add([iconIndex, save]() {
        StepApply(&oy, &loy); g_icons[iconIndex].offY = (float)oy; save();
    });
    auto psz = window->AddIntRange(GetTranslatedText("t_giroflex_size"), &sz, 16, 200);
    psz->addBy = 1;
    psz->onOptionChange->Add([iconIndex, save]() {
        StepApply(&sz, &lsz); g_icons[iconIndex].size = (float)sz; save();
    });
    auto psx = window->AddIntRange(GetTranslatedText("t_giroflex_scale_x"), &sx, 20, 300);
    psx->addBy = 1;
    psx->onOptionChange->Add([iconIndex, save]() {
        StepApply(&sx, &lsx); g_icons[iconIndex].scaleX = sx / 100.f; save();
    });
    auto psy = window->AddIntRange(GetTranslatedText("t_giroflex_scale_y"), &sy, 20, 300);
    psy->addBy = 1;
    psy->onOptionChange->Add([iconIndex, save]() {
        StepApply(&sy, &lsy); g_icons[iconIndex].scaleY = sy / 100.f; save();
    });



    // Abordagem: giroflex flash + ordem de parada
    if (iconIndex == ICON_ABORDAGEM)
    {
        static int abGiro;
        abGiro = s_abordFlashEnabled ? 1 : 0;
        auto optG = window->AddOptions(GetTranslatedText("t_giroflex_pullover_spin"));
        optG->AddOption(GetTranslatedText("t_off"), 0);
        optG->AddOption(GetTranslatedText("t_on"), 1);
        optG->SetOptionIndex(abGiro);
        optG->onOptionChange->Add([optG, save]() {
            s_abordFlashEnabled = (optG->GetCurrentOptionValue() == 1);
            save();
        });

        static int onMs, offMs, times, lon, loff, ltim;
        onMs = s_abordOnMs; offMs = s_abordOffMs; times = s_abordTimes;
        lon = onMs; loff = offMs; ltim = times;
        auto pOn = window->AddIntRange(GetTranslatedText("t_giroflex_pullover_on_ms"), &onMs, 100, 1000);
        pOn->addBy = 1;
        pOn->onOptionChange->Add([save]() {
            StepApply(&onMs, &lon);
            if (onMs < 100) onMs = 100; if (onMs > 1000) onMs = 1000;
            s_abordOnMs = onMs; save();
        });
        auto pOff = window->AddIntRange(GetTranslatedText("t_giroflex_pullover_off_ms"), &offMs, 100, 1000);
        pOff->addBy = 1;
        pOff->onOptionChange->Add([save]() {
            StepApply(&offMs, &loff);
            if (offMs < 100) offMs = 100; if (offMs > 1000) offMs = 1000;
            s_abordOffMs = offMs; save();
        });
        auto pT = window->AddIntRange(GetTranslatedText("t_giroflex_pullover_times"), &times, 1, 3);
        pT->addBy = 1;
        pT->onOptionChange->Add([save]() {
            StepApply(&times, &ltim);
            if (times < 1) times = 1; if (times > 3) times = 3;
            s_abordTimes = times; save();
        });
    }

    // Estrobo: so emergencia, PE (luz geral), sirene
    if (iconIndex == ICON_EMERGENCY || iconIndex == ICON_PE || iconIndex == ICON_SIRENE)
    {
        static int strobIdx;
        strobIdx = g_icons[iconIndex].strobe ? 1 : 0;
        auto optSt = window->AddOptions(GetTranslatedText("t_giroflex_strobe"));
        optSt->AddOption(GetTranslatedText("t_off"), 0);
        optSt->AddOption(GetTranslatedText("t_on"), 1);
        optSt->SetOptionIndex(strobIdx);
        optSt->onOptionChange->Add([optSt, iconIndex, save]() {
            g_icons[iconIndex].strobe = (optSt->GetCurrentOptionValue() == 1);
            g_icons[iconIndex].strobePhase = false;
            g_icons[iconIndex].strobeAccum = 0;
            save();
            if (s_panelOpen) UpdateIconVisual(iconIndex);
        });

        static int stMs, lstMs;
        stMs = g_icons[iconIndex].strobeMs;
        if (stMs < 10) stMs = 10;
        if (stMs > 100) stMs = 100;
        lstMs = stMs;
        auto pMs = window->AddIntRange(GetTranslatedText("t_giroflex_strobe_ms"), &stMs, 10, 100);
        pMs->addBy = 1;
        pMs->onOptionChange->Add([iconIndex, save]() {
            StepApply(&stMs, &lstMs);
            if (stMs < 10) stMs = 10;
            if (stMs > 100) stMs = 100;
            g_icons[iconIndex].strobeMs = stMs;
            save();
        });
    }

    // Botao ativavel + cor do estado ativo (so emergencia/PE/sirene/aux)
    if (iconIndex == ICON_EMERGENCY || iconIndex == ICON_PE || iconIndex == ICON_SIRENE
        || (iconIndex >= ICON_AUX1 && iconIndex <= ICON_AUX7))
    {
        static int actvIdx;
        actvIdx = g_icons[iconIndex].activatable ? 1 : 0;
        auto optAct = window->AddOptions(GetTranslatedText("t_giroflex_activatable"));
        optAct->AddOption(GetTranslatedText("t_off"), 0);
        optAct->AddOption(GetTranslatedText("t_on"), 1);
        optAct->SetOptionIndex(actvIdx);
        optAct->onOptionChange->Add([optAct, iconIndex, save]() {
            g_icons[iconIndex].activatable = (optAct->GetCurrentOptionValue() == 1);
            save();
            if (s_panelOpen) UpdateIconVisual(iconIndex);
        });

    }

    static int stepIdx = 0;
    int vals[6] = {1,5,10,20,50,100};
    stepIdx = 0;
    for (int i = 0; i < 6; i++) if (vals[i] == s_menuStep) stepIdx = i;
    auto step = window->AddOptions(GetTranslatedText("t_seatbelt_step"));
    step->AddOption("1",0); step->AddOption("5",1); step->AddOption("10",2);
    step->AddOption("20",3); step->AddOption("50",4); step->AddOption("100",5);
    step->SetOptionIndex(stepIdx);
    step->onOptionChange->Add([step, save]() {
        int vals2[6]={1,5,10,20,50,100};
        int v = step->GetCurrentOptionValue();
        if (v >= 0 && v < 6) s_menuStep = vals2[v];
        save();
    });

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        s_editingIcon = -1;
        s_dragEdit = false;
        SaveSettings();
        window->Close();
        GiroflexPanelSystem::OpenIconListMenu();
    });
}

void GiroflexPanelSystem::OpenIconListMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_giroflex_icons"));
    for (int i = 0; i < ICON_COUNT; i++)
    {
        int idx = i;
        auto b = window->AddButton(g_icons[i].nameKey);
        b->onClick->Add([window, idx]() {
            window->Close();
            GiroflexPanelSystem::OpenIconConfigMenu(idx);
        });
    }
    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        window->Close(); GiroflexPanelSystem::OpenMainConfigMenu();
    });
}

void GiroflexPanelSystem::OpenMainConfigMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_giroflex_menu"));
    {
        auto b = window->AddButton(GetTranslatedText("t_giroflex_controller"));
        b->onClick->Add([window]() {
            window->Close(); GiroflexPanelSystem::OpenControllerConfigMenu();
        });
    }
    {
        auto b = window->AddButton(GetTranslatedText("t_giroflex_icons"));
        b->onClick->Add([window]() {
            window->Close(); GiroflexPanelSystem::OpenIconListMenu();
        });
    }
    {
        auto b = window->AddButton(GetTranslatedText("t_widget_giroflex"));
        b->onClick->Add([window]() {
            window->Close();
            s_widgetMenuReturn = 1;
            GiroflexPanelSystem::OpenWidgetConfigMenu();
        });
    }
    {
        auto b = window->AddButton(GetTranslatedText("t_giroflex_group_move"));
        b->onClick->Add([window]() {
            window->Close();
            GiroflexPanelSystem::OpenGroupIconsSelectMenu();
        });
    }

    // Tempo minimo entre pressionar e soltar para tocar os 2 sons (passo 100 ms)
    {
        static int clickMs = 500;
        static int lastClickMs = 500;
        clickMs = s_clickMinMs;
        lastClickMs = clickMs;
        auto r = window->AddIntRange(GetTranslatedText("t_giroflex_click_ms"), &clickMs, 100, 2000);
        r->addBy = 100;
        r->onOptionChange->Add([r]() {
            // passo fixo de 100
            int delta = clickMs - lastClickMs;
            if (delta != 0)
            {
                int step = 100;
                if (delta > 0) clickMs = lastClickMs + step;
                else clickMs = lastClickMs - step;
            }
            if (clickMs < 100) clickMs = 100;
            if (clickMs > 2000) clickMs = 2000;
            clickMs = (clickMs / 100) * 100;
            if (clickMs < 100) clickMs = 100;
            lastClickMs = clickMs;
            s_clickMinMs = clickMs;
            GiroflexPanelSystem::SaveSettings();
        });
    }

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        SaveSettings();
        window->Close(); TestWindow::OpenWindow();
    });
}

void GiroflexPanelSystem::OpenGroupIconsSelectMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_giroflex_group_move"));
    for (int i = 0; i < ICON_COUNT; i++)
    {
        int idx = i;
        auto opt = window->AddOptions(std::string(g_icons[i].nameKey));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(s_groupSel[i] ? 1 : 0);
        opt->onOptionChange->Add([opt, idx]() {
            s_groupSel[idx] = opt->GetCurrentOptionValue() == 1;
        });
    }
    auto go = window->AddButton(GetTranslatedText("t_giroflex_group_go"));
    go->onClick->Add([window]() {
        window->Close();
        GiroflexPanelSystem::OpenGroupIconsEditMenu();
    });
    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        window->Close();
        GiroflexPanelSystem::OpenMainConfigMenu();
    });
}

void GiroflexPanelSystem::OpenGroupIconsEditMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_giroflex_group_move"));

    // baselines
    static float baseOffX[ICON_COUNT];
    static float baseOffY[ICON_COUNT];
    static float baseSize[ICON_COUNT];
    for (int i = 0; i < ICON_COUNT; i++)
    {
        baseOffX[i] = g_icons[i].offX;
        baseOffY[i] = g_icons[i].offY;
        baseSize[i] = g_icons[i].size;
    }

    static int ox = 0, oy = 0, osz = 0;
    static int lox = 0, loy = 0, losz = 0;
    ox = 0; oy = 0; osz = 0; lox = 0; loy = 0; losz = 0;

    auto apply = []() {
        for (int i = 0; i < ICON_COUNT; i++)
        {
            if (!s_groupSel[i]) continue;
            g_icons[i].offX = baseOffX[i] + (float)ox;
            g_icons[i].offY = baseOffY[i] + (float)oy;
            g_icons[i].size = baseSize[i] + (float)osz;
            if (g_icons[i].size < 12.f) g_icons[i].size = 12.f;
            if (g_icons[i].size > 300.f) g_icons[i].size = 300.f;
        }
        GiroflexPanelSystem::SaveSettings();
    };

    auto px = window->AddIntRange("Offset X", &ox, -800, 800);
    px->addBy = 1;
    px->onOptionChange->Add([apply]() { StepApply(&ox, &lox); apply(); });
    auto py = window->AddIntRange("Offset Y", &oy, -800, 800);
    py->addBy = 1;
    py->onOptionChange->Add([apply]() { StepApply(&oy, &loy); apply(); });
    auto psz = window->AddIntRange(GetTranslatedText("t_giroflex_size"), &osz, -100, 100);
    psz->addBy = 1;
    psz->onOptionChange->Add([apply]() { StepApply(&osz, &losz); apply(); });

    static int stepIdx = 0;
    int vals[6] = {1,5,10,20,50,100};
    stepIdx = 0;
    for (int i = 0; i < 6; i++) if (vals[i] == s_menuStep) stepIdx = i;
    auto step = window->AddOptions(GetTranslatedText("t_seatbelt_step"));
    step->AddOption("1",0); step->AddOption("5",1); step->AddOption("10",2);
    step->AddOption("20",3); step->AddOption("50",4); step->AddOption("100",5);
    step->SetOptionIndex(stepIdx);
    step->onOptionChange->Add([step]() {
        int vals2[6]={1,5,10,20,50,100};
        int v = step->GetCurrentOptionValue();
        if (v >= 0 && v < 6) s_menuStep = vals2[v];
        GiroflexPanelSystem::SaveSettings();
    });

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        window->Close();
        GiroflexPanelSystem::OpenGroupIconsSelectMenu();
    });
}

