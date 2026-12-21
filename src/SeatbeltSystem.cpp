#include "SeatbeltSystem.h"
#include "FileCache.h"
#include "WidgetUIGlobals.h"
#include "TestWindow.h"

#include "CleoFunctions.h"
#include "ModData.h"
#include "Vehicles.h"
#include "BottomMessage.h"
#include "IniReaderWriter.hpp"

#include <filesystem>
#include <sstream>
#include <vector>
#include <algorithm>

// ---- Config (settingsextra.ini) ----
static bool  s_enabled = false;
static bool  s_autoBelt = false;
static bool  s_autoUnlockExit = false;
static bool  s_widgetInvisible = false;
static bool  s_audio3d = false;
static int   s_autoDelayMs = 3000;
static int   s_menuStep = 1;
static int   s_audioVolume = 100;   // 0-500
static int   s_audioDistance = 50;  // 1-1000 metros

static float s_iconX = 16.0f;
static float s_iconY = 210.0f;
static float s_iconSize = 100.0f;
static float s_widgetOffX = 0.0f;
static float s_widgetOffY = 0.0f;
static float s_widgetSize = 150.0f;

static bool s_allVehicles = true;
static std::vector<int> s_vehicleIds;
static std::vector<int> s_exceptionIds;

// ---- Estado runtime ----
static bool s_beltOn = false;
static int  s_lastVehicleRef = 0;
static float s_autoTimer = -1.0f;
static bool s_autoPlayedThisVehicle = false;
static bool s_wasInVehicle = false;

static IContainer* s_iconLock = nullptr;
static IContainer* s_iconUnlock = nullptr;
static IContainer* s_btnWidget = nullptr;

static IAudio* s_audioLock = nullptr;
static IAudio* s_audioUnlock = nullptr;
static bool s_audioIs3d = false; // tracks how audios were loaded

static float s_createdIconSize = -1.0f;
static float s_createdWidgetSize = -1.0f;

static std::string ExtraIniPath()
{
    return modData->GetFile("settingsextra.ini");
}

static void ParseIds(const std::string& raw)
{
    s_vehicleIds.clear();
    s_allVehicles = false;

    std::string s = raw;
    if (!s.empty() && s.front() == '"') s.erase(s.begin());
    if (!s.empty() && s.back() == '"') s.pop_back();
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();

    if (s.empty() || s == "0")
    {
        s_allVehicles = true;
        return;
    }

    std::stringstream ss(s);
    std::string part;
    while (std::getline(ss, part, ','))
    {
        while (!part.empty() && (part.front() == ' ' || part.front() == '\t')) part.erase(part.begin());
        while (!part.empty() && (part.back() == ' ' || part.back() == '\t')) part.pop_back();
        if (part.empty()) continue;
        try {
            int id = std::stoi(part);
            if (id > 0) s_vehicleIds.push_back(id);
        } catch (...) {}
    }
    if (s_vehicleIds.empty())
        s_allVehicles = true;
}

static std::string IdsToString()
{
    if (s_allVehicles || s_vehicleIds.empty())
        return "0";
    std::ostringstream oss;
    for (size_t i = 0; i < s_vehicleIds.size(); i++)
    {
        if (i) oss << ",";
        oss << s_vehicleIds[i];
    }
    return oss.str();
}

void SeatbeltSystem::LoadSettings()
{
    auto path = ExtraIniPath();
    IniReaderWriter ini;
    if (std::filesystem::exists(path) && ini.LoadFromFile(path))
    {
        s_enabled = ini.GetInt("seatbelt", "Seatbelt", 0) != 0;
        s_autoBelt = ini.GetInt("seatbelt", "automatic seatbelt", 0) != 0;
        s_autoUnlockExit = ini.GetInt("seatbelt", "automatic unlock seatbelt", 0) != 0;
        s_widgetInvisible = ini.GetInt("seatbelt", "widget invisible", 0) != 0;
        s_audio3d = ini.GetInt("seatbelt", "audio 3d", 0) != 0;
        s_autoDelayMs = ini.GetInt("seatbelt", "time automatic seatbelt", 3000);
        if (s_autoDelayMs < 0) s_autoDelayMs = 0;
        if (s_autoDelayMs > 30000) s_autoDelayMs = 30000;

        s_audioVolume = ini.GetInt("seatbelt", "audio volume", 100);
        if (s_audioVolume < 0) s_audioVolume = 0;
        if (s_audioVolume > 500) s_audioVolume = 500;
        s_audioDistance = ini.GetInt("seatbelt", "audio distance", 50);
        if (s_audioDistance < 1) s_audioDistance = 1;
        if (s_audioDistance > 1000) s_audioDistance = 1000;

        s_iconX = (float)ini.GetDouble("seatbelt", "icon_x", 16.0);
        s_iconY = (float)ini.GetDouble("seatbelt", "icon_y", 210.0);
        s_iconSize = (float)ini.GetDouble("seatbelt", "icon_size", 100.0);
        if (s_iconSize < 20.0f) s_iconSize = 20.0f;
        if (s_iconSize > 400.0f) s_iconSize = 400.0f;

        s_widgetOffX = (float)ini.GetDouble("seatbelt", "widget_x", 0.0);
        s_widgetOffY = (float)ini.GetDouble("seatbelt", "widget_y", 0.0);
        s_widgetSize = (float)ini.GetDouble("seatbelt", "widget_size", 150.0);
        if (s_widgetSize < 40.0f) s_widgetSize = 40.0f;
        if (s_widgetSize > 400.0f) s_widgetSize = 400.0f;

        s_menuStep = WidgetUIGlobals::ClampStep(ini.GetInt("seatbelt", "menu_step", 1));
        WidgetUIGlobals::menuStep = s_menuStep;

        ParseIds(ini.Get("seatbelt", "IDs", "0"));
        s_exceptionIds.clear();
        {
            std::string ex = ini.Get("seatbelt", "Exception IDs", "0");
            std::string cur;
            for (char ch : ex)
            {
                if (ch == ',' || ch == ' ' || ch == ';')
                {
                    if (!cur.empty()) { try { s_exceptionIds.push_back(std::stoi(cur)); } catch (...) {} cur.clear(); }
                }
                else cur.push_back(ch);
            }
            if (!cur.empty()) { try { s_exceptionIds.push_back(std::stoi(cur)); } catch (...) {} }
            if (s_exceptionIds.size() == 1 && s_exceptionIds[0] == 0)
                s_exceptionIds.clear();
        }
    }
    else
    {
        s_enabled = false;
        s_autoBelt = false;
        s_autoUnlockExit = false;
        s_widgetInvisible = false;
        s_audio3d = false;
        s_autoDelayMs = 3000;
        s_audioVolume = 100;
        s_audioDistance = 50;
        s_iconX = 16.0f;
        s_iconY = 210.0f;
        s_iconSize = 100.0f;
        s_widgetOffX = 0.0f;
        s_widgetOffY = 0.0f;
        s_widgetSize = 150.0f;
        s_menuStep = 1;
        s_allVehicles = true;
        s_vehicleIds.clear();
        SaveSettings();
    }
}

void SeatbeltSystem::SaveSettings()
{
    auto path = ExtraIniPath();
    IniReaderWriter ini;
    if (std::filesystem::exists(path))
        ini.LoadFromFile(path);

    ini.SetInt("seatbelt", "Seatbelt", s_enabled ? 1 : 0);
    ini.Set("seatbelt", "IDs", IdsToString());
    {
        if (s_exceptionIds.empty())
            ini.Set("seatbelt", "Exception IDs", "0");
        else
        {
            std::ostringstream oss;
            for (size_t i = 0; i < s_exceptionIds.size(); i++)
            {
                if (i) oss << ", ";
                oss << s_exceptionIds[i];
            }
            ini.Set("seatbelt", "Exception IDs", oss.str());
        }
    }
    ini.SetInt("seatbelt", "automatic seatbelt", s_autoBelt ? 1 : 0);
    ini.SetInt("seatbelt", "time automatic seatbelt", s_autoDelayMs);
    ini.SetInt("seatbelt", "automatic unlock seatbelt", s_autoUnlockExit ? 1 : 0);
    ini.SetInt("seatbelt", "widget invisible", s_widgetInvisible ? 1 : 0);
    ini.SetInt("seatbelt", "audio 3d", s_audio3d ? 1 : 0);
    ini.SetInt("seatbelt", "audio volume", s_audioVolume);
    ini.SetInt("seatbelt", "audio distance", s_audioDistance);
    ini.Set("seatbelt", "icon_x", std::to_string((int)s_iconX));
    ini.Set("seatbelt", "icon_y", std::to_string((int)s_iconY));
    ini.Set("seatbelt", "icon_size", std::to_string((int)s_iconSize));
    ini.Set("seatbelt", "widget_x", std::to_string((int)s_widgetOffX));
    ini.Set("seatbelt", "widget_y", std::to_string((int)s_widgetOffY));
    ini.Set("seatbelt", "widget_size", std::to_string((int)s_widgetSize));
    ini.SetInt("seatbelt", "menu_step", s_menuStep);
    ini.SaveToFile(path);
}

static float ScaleVol()
{
    return (float)s_audioVolume / 100.0f;
}

static void DestroyAudios()
{
    if (!menuSZK) return;
    if (s_audioLock) { menuSZK->UnloadAudio(s_audioLock); s_audioLock = nullptr; }
    if (s_audioUnlock) { menuSZK->UnloadAudio(s_audioUnlock); s_audioUnlock = nullptr; }
}

static void LoadAudios()
{
    if (!menuSZK) return;

    // Recarrega se mudou 2D/3D
    if ((s_audioLock || s_audioUnlock) && s_audioIs3d != s_audio3d)
        DestroyAudios();

    auto pathLock = modData->GetFileFromAssets("audios/extras/seatbeltlock.wav");
    auto pathUnlock = modData->GetFileFromAssets("audios/extras/seatbeltunlock.wav");

    if (!s_audioLock && SZKFileExists(pathLock))
    {
        s_audioLock = s_audio3d ? menuSZK->Load3DAudio(pathLock) : menuSZK->LoadAudio(pathLock);
    }
    if (!s_audioUnlock && SZKFileExists(pathUnlock))
    {
        s_audioUnlock = s_audio3d ? menuSZK->Load3DAudio(pathUnlock) : menuSZK->LoadAudio(pathUnlock);
    }
    s_audioIs3d = s_audio3d;
}

static void PlayBeltSound(bool locking)
{
    if (!menuSZK) return;
    LoadAudios();
    IAudio* a = locking ? s_audioLock : s_audioUnlock;
    if (!a) return;

    a->SetVolume(ScaleVol());

    if (s_audio3d && a->Is3D())
    {
        int player = GetPlayerActor();
        int car = 0;
        if (ACTOR_DEFINED(player) && IS_CHAR_IN_ANY_CAR(player))
            car = ACTOR_USED_CAR(player);
        else if (s_lastVehicleRef > 0 && CAR_DEFINED(s_lastVehicleRef))
            car = s_lastVehicleRef;
        if (car > 0 && CAR_DEFINED(car))
        {
            void* cv = menuSZK->GetCVehicleFromRef(car);
            if (cv)
                a->AttachToCPlaceable(cv);
        }
    }

    a->Play();
}

static void ShowBeltUI(bool show)
{
    if (!s_enabled || !show)
    {
        if (s_iconLock) s_iconLock->isVisible = false;
        if (s_iconUnlock) s_iconUnlock->isVisible = false;
        if (s_btnWidget) s_btnWidget->isVisible = false;
        return;
    }

    // Em modo arraste mostra o icone de estado para poder mover
    if (WidgetUIGlobals::dragMode)
    {
        if (s_iconLock) s_iconLock->isVisible = true;
        if (s_iconUnlock) s_iconUnlock->isVisible = false;
        if (s_btnWidget) s_btnWidget->isVisible = true;
        return;
    }

    // Icone de estado: so o ativo
    if (s_iconLock) s_iconLock->isVisible = s_beltOn;
    if (s_iconUnlock) s_iconUnlock->isVisible = !s_beltOn;

    // O widget invisivel continua existindo e recebendo toque:
    // usamos uma textura transparente na criacao, em vez de visible=false.
    if (s_btnWidget)
        s_btnWidget->isVisible = true;
}

static void ToggleBelt()
{
    s_beltOn = !s_beltOn;
    PlayBeltSound(s_beltOn);
    ShowBeltUI(true);
}

static void SetBeltOn(bool on, bool playSound)
{
    if (s_beltOn == on)
    {
        ShowBeltUI(true);
        return;
    }
    s_beltOn = on;
    if (playSound) PlayBeltSound(s_beltOn);
    ShowBeltUI(true);
}

static void UpdateWidgetPositions()
{
    // Icones de estado (containers) — sincroniza arraste
    if (WidgetUIGlobals::dragMode)
    {
        IContainer* activeIcon = s_iconLock ? s_iconLock : s_iconUnlock;
        if (activeIcon)
        {
            float nx = activeIcon->localOffset.x;
            float ny = activeIcon->localOffset.y;
            if ((int)nx != (int)s_iconX || (int)ny != (int)s_iconY)
            {
                s_iconX = nx;
                s_iconY = ny;
            }
        }
        if (s_iconLock)
        {
            s_iconLock->size = CVector2D(s_iconSize, s_iconSize);
            s_iconLock->canBeDragged = true;
        }
        if (s_iconUnlock)
        {
            s_iconUnlock->size = CVector2D(s_iconSize, s_iconSize);
            s_iconUnlock->canBeDragged = true;
        }
    }
    else
    {
        if (s_iconLock)
        {
            s_iconLock->localOffset = CVector2D(s_iconX, s_iconY);
            s_iconLock->size = CVector2D(s_iconSize, s_iconSize);
            s_iconLock->canBeDragged = false;
        }
        if (s_iconUnlock)
        {
            s_iconUnlock->localOffset = CVector2D(s_iconX, s_iconY);
            s_iconUnlock->size = CVector2D(s_iconSize, s_iconSize);
            s_iconUnlock->canBeDragged = false;
        }
    }

    if (s_btnWidget)
    {
        auto base = g_widgetsStartPosition;
        // Se arrastando, le offset de volta (nao sobrescreve localOffset)
        if (WidgetUIGlobals::dragMode)
        {
            float absX = s_btnWidget->localOffset.x;
            float absY = s_btnWidget->localOffset.y;
            s_widgetOffX = absX - (base.x + 340.0f);
            s_widgetOffY = absY - base.y;
            s_btnWidget->size = CVector2D(s_widgetSize, s_widgetSize);
            s_btnWidget->canBeDragged = true;
        }
        else
        {
            s_btnWidget->localOffset = CVector2D(base.x + 340.0f + s_widgetOffX, base.y + s_widgetOffY);
            s_btnWidget->size = CVector2D(s_widgetSize, s_widgetSize);
            s_btnWidget->canBeDragged = false;
        }
    }
}


// Motos / bicicletas / quad (padrao bloqueadas no cinto)
// Inclui todos IDs padrao do SA: bikes, BMXs, freecycler, quad
static const int kDefaultBikeIds[] = {
    448, 461, 462, 463, 468, 471, 481, 509, 510, 521, 522, 523, 581, 586
};
static bool IsDefaultBike(int modelId)
{
    for (int id : kDefaultBikeIds)
        if (id == modelId) return true;
    return false;
}

static bool VehicleAllowed(int modelId)
{
    // Motos bloqueadas por padrao, salvo Exception IDs
    if (IsDefaultBike(modelId))
    {
        if (s_exceptionIds.empty()) return false;
        if (std::find(s_exceptionIds.begin(), s_exceptionIds.end(), modelId) == s_exceptionIds.end())
            return false;
    }
    if (s_vehicleIds.empty()) return true;
    return std::find(s_vehicleIds.begin(), s_vehicleIds.end(), modelId) != s_vehicleIds.end();
}

static void DestroyWidgets()
{
    if (s_iconLock && menuSZK) { auto* r=menuSZK->GetRootContainer(); if(r) r->RemoveChild(s_iconLock,true); s_iconLock=nullptr; }
    if (s_iconUnlock && menuSZK) { auto* r=menuSZK->GetRootContainer(); if(r) r->RemoveChild(s_iconUnlock,true); s_iconUnlock=nullptr; }
    if (s_btnWidget && menuSZK) { auto* r=menuSZK->GetRootContainer(); if(r) r->RemoveChild(s_btnWidget,true); s_btnWidget=nullptr; }
    s_createdIconSize = -1.0f;
    s_createdWidgetSize = -1.0f;
}

static void CreateWidgetsIfNeeded()
{
    if (!menuSZK) return;

    // Recria se tamanho mudou
    if ((s_iconLock || s_iconUnlock) && s_createdIconSize > 0 && (int)s_createdIconSize != (int)s_iconSize)
        DestroyWidgets();
    if (s_btnWidget && s_createdWidgetSize > 0 && (int)s_createdWidgetSize != (int)s_widgetSize)
    {
        if (s_btnWidget && menuSZK) { auto* r=menuSZK->GetRootContainer(); if(r) r->RemoveChild(s_btnWidget,true); s_btnWidget=nullptr; }
        s_createdWidgetSize = -1.0f;
    }

    auto clickToggle = []() {
        if (!s_enabled) return;
        if (!IS_CHAR_IN_ANY_CAR(GetPlayerActor())) return;
        ToggleBelt();
        s_autoTimer = -1.0f;
        s_autoPlayedThisVehicle = true;
    };

    const std::string pathLock = modData->GetFileFromAssets("extras/seatbeltlock.png");
    const std::string pathUnlock = modData->GetFileFromAssets("extras/seatbeltunlock.png");
    const std::string bgTransparent = modData->GetFileFromMenuSZK("assets/widget_background1.png");
    const std::string invisibleTex = modData->GetFileFromAssets("extras/widget_invisible.png");
    // Icone (assets/extras): SEMPRE visivel — so o widget da pasta widgets fica invisivel
    const std::string iconBg = bgTransparent;
    const std::string iconLockImg = pathLock;
    const std::string iconUnlockImg = pathUnlock;

    auto* root = menuSZK->GetRootContainer();
    if (!s_iconLock && SZKFileExists(pathLock) && root)
    {
        s_iconLock = menuSZK->CreateContainer("seatbelt_icon_lock");
        s_iconLock->localOffset = CVector2D(s_iconX, s_iconY);
        s_iconLock->size = CVector2D(s_iconSize, s_iconSize);
        s_iconLock->horizontalAlign = HorizontalAlign::Left;
        s_iconLock->verticalAlign = VerticalAlign::Top;
        s_iconLock->drawBackground = false;
        s_iconLock->backgroundColor = CRGBA(0, 0, 0, 0);
        s_iconLock->canBeDragged = WidgetUIGlobals::dragMode;
        s_iconLock->hideWhenPauseGame = true;
        s_iconLock->isVisible = false;
        if (SZKFileExists(iconLockImg)) s_iconLock->SetBackgroundImage(iconLockImg);
        s_iconLock->onClick->Add([clickToggle]() {
            if (WidgetUIGlobals::dragMode) return;
            clickToggle();
        });
        root->AddChild(s_iconLock);
        s_createdIconSize = s_iconSize;
    }
    if (!s_iconUnlock && SZKFileExists(pathUnlock) && root)
    {
        s_iconUnlock = menuSZK->CreateContainer("seatbelt_icon_unlock");
        s_iconUnlock->localOffset = CVector2D(s_iconX, s_iconY);
        s_iconUnlock->size = CVector2D(s_iconSize, s_iconSize);
        s_iconUnlock->horizontalAlign = HorizontalAlign::Left;
        s_iconUnlock->verticalAlign = VerticalAlign::Top;
        s_iconUnlock->drawBackground = false;
        s_iconUnlock->backgroundColor = CRGBA(0, 0, 0, 0);
        s_iconUnlock->canBeDragged = WidgetUIGlobals::dragMode;
        s_iconUnlock->hideWhenPauseGame = true;
        s_iconUnlock->isVisible = false;
        if (SZKFileExists(iconUnlockImg)) s_iconUnlock->SetBackgroundImage(iconUnlockImg);
        s_iconUnlock->onClick->Add([clickToggle]() {
            if (WidgetUIGlobals::dragMode) return;
            clickToggle();
        });
        root->AddChild(s_iconUnlock);
        s_createdIconSize = s_iconSize;
    }

    const std::string pathBtn = modData->GetFileFromAssets("widgets/widget_seatbelt.png");
    const std::string invisibleBtn = modData->GetFileFromAssets("extras/widget_invisible.png");
    if (!s_btnWidget && SZKFileExists(pathBtn))
    {
        auto base = g_widgetsStartPosition;
        // Invisível = alpha 0 efetivo: textura transparente no fundo E no ícone.
        // Mantém tamanho/hitbox para o clique continuar funcionando.
        const bool useInv = s_widgetInvisible && SZKFileExists(invisibleBtn);
        const std::string bgToUse = useInv ? invisibleBtn : bgTransparent;
        const std::string buttonImage = useInv ? invisibleBtn : pathBtn;
        {
            auto* root = menuSZK->GetRootContainer();
            s_btnWidget = menuSZK->CreateContainer("seatbelt_widget");
            s_btnWidget->localOffset = CVector2D(base.x + 340.0f + s_widgetOffX, base.y + s_widgetOffY);
            s_btnWidget->size = CVector2D(s_widgetSize, s_widgetSize);
            s_btnWidget->horizontalAlign = HorizontalAlign::Left;
            s_btnWidget->verticalAlign = VerticalAlign::Top;
            s_btnWidget->drawBackground = false;
            s_btnWidget->backgroundColor = CRGBA(0,0,0,0);
            s_btnWidget->canBeDragged = WidgetUIGlobals::dragMode;
            s_btnWidget->hideWhenPauseGame = true;
            if (SZKFileExists(buttonImage)) s_btnWidget->SetBackgroundImage(buttonImage);
            if (root) root->AddChild(s_btnWidget);
        }
        if (s_btnWidget)
        {
            s_btnWidget->isVisible = false;
            s_btnWidget->onClick->Add([clickToggle]() {
                if (WidgetUIGlobals::dragMode) return;
                clickToggle();
            });
            s_createdWidgetSize = s_widgetSize;
        }
    }

    UpdateWidgetPositions();
}

void SeatbeltSystem::Initialize()
{
    LoadSettings();
}

void SeatbeltSystem::OnPlayerReady()
{
    LoadSettings();
    LoadAudios();
    CreateWidgetsIfNeeded();
    UpdateWidgetPositions();
    ShowBeltUI(false);
}


static bool IsPlayerGettingOutOfCar(int player)
{
    if (!ACTOR_DEFINED(player)) return false;
    // Anims de descer — dispara no momento do botao de saida, ainda "dentro" do carro
    static const char* kAnims[] = {
        "CAR_getout_LHS", "CAR_getout_RHS",
        "CAR_getout_low_LHS", "CAR_getout_low_RHS",
        "CAR_getout_LHS_0", "CAR_getout_RHS_0",
        "getout_left", "getout_right",
        "CAR_crawloutLHS", "CAR_crawloutRHS",
        "CAR_jackedLHS", "CAR_jackedRHS",
        nullptr
    };
    for (int i = 0; kAnims[i] != nullptr; ++i)
    {
        if (ACTOR_PERFORMING_ANIMATION(player, kAnims[i]))
            return true;
    }
    return false;
}

void SeatbeltSystem::Update(float dtMs)
{
    static float lastOffX = 1e9f, lastOffY = 1e9f;
    static float lastIconX = 1e9f, lastIconY = 1e9f;
    if (WidgetUIGlobals::dragMode)
    {
        UpdateWidgetPositions();
        bool changed = false;
        if (s_btnWidget && ((int)s_widgetOffX != (int)lastOffX || (int)s_widgetOffY != (int)lastOffY))
        {
            lastOffX = s_widgetOffX; lastOffY = s_widgetOffY;
            changed = true;
        }
        if ((int)s_iconX != (int)lastIconX || (int)s_iconY != (int)lastIconY)
        {
            lastIconX = s_iconX; lastIconY = s_iconY;
            changed = true;
        }
        if (changed) SaveSettings();
    }

    if (!menuSZK) return;

    if (!s_enabled)
    {
        ShowBeltUI(false);
        s_beltOn = false;
        s_lastVehicleRef = 0;
        s_autoTimer = -1.0f;
        s_autoPlayedThisVehicle = false;
        s_wasInVehicle = false;
        return;
    }

    {
        // Antes: montava ~8 caminhos + varios stat() de arquivo TODO frame.
        static unsigned long long s_lastCreate = 0;
        if (SZKThrottle(s_lastCreate, 250ULL)) CreateWidgetsIfNeeded();
    }
    UpdateWidgetPositions();

    int player = GetPlayerActor();
    if (!ACTOR_DEFINED(player))
    {
        ShowBeltUI(false);
        return;
    }

    bool inCar = IS_CHAR_IN_ANY_CAR(player);

    // Saiu do veiculo
    if (s_wasInVehicle && !inCar)
    {
        if (s_autoUnlockExit && s_beltOn)
            PlayBeltSound(false);

        s_beltOn = false;
        s_lastVehicleRef = 0;
        s_autoTimer = -1.0f;
        s_autoPlayedThisVehicle = false;
        ShowBeltUI(false);
        s_wasInVehicle = false;
        return;
    }

    if (!inCar)
    {
        ShowBeltUI(false);
        s_wasInVehicle = false;
        return;
    }

    s_wasInVehicle = true;

    // Destravar ao sair: no momento do botao/anim de descer (ainda no carro), nao so fora
    if (s_autoUnlockExit && s_beltOn && IsPlayerGettingOutOfCar(player))
    {
        s_beltOn = false;
        PlayBeltSound(false);
        ShowBeltUI(true);
    }

    int carRef = ACTOR_USED_CAR(player);
    if (carRef <= 0 || !CAR_DEFINED(carRef))
    {
        ShowBeltUI(false);
        return;
    }

    auto veh = Vehicles::GetVehicle(carRef);
    int modelId = veh ? veh->GetModelId() : GET_CAR_MODEL(carRef);

    if (!VehicleAllowed(modelId))
    {
        ShowBeltUI(false);
        s_beltOn = false;
        s_lastVehicleRef = 0;
        s_autoTimer = -1.0f;
        s_autoPlayedThisVehicle = false;
        return;
    }

    if (carRef != s_lastVehicleRef)
    {
        s_lastVehicleRef = carRef;
        s_beltOn = false;
        s_autoPlayedThisVehicle = false;
        if (s_autoBelt)
            s_autoTimer = (float)s_autoDelayMs;
        else
            s_autoTimer = -1.0f;
    }

    if (s_autoBelt && !s_autoPlayedThisVehicle && s_autoTimer >= 0.0f)
    {
        s_autoTimer -= dtMs;
        if (s_autoTimer <= 0.0f)
        {
            SetBeltOn(true, true);
            s_autoPlayedThisVehicle = true;
            s_autoTimer = -1.0f;
        }
    }

    ShowBeltUI(true);
}

// Hook no inicio do "saiu": precisamos reescrever o trecho de saida — feito via funcao auxiliar chamada do Update.
// Na versao acima o leave ja zera; vamos ajustar com patch no Update real:

// ---- Menus ----

static void StepApply(int* value, int* last)
{
    // Usa passo global (1/5/10/20/50/100) — volume, distancia, posicao, tamanho
    WidgetUIGlobals::StepApply(value, last);
}

void SeatbeltSystem::OpenSeatbeltMenu()
{
    LoadSettings();
    s_menuStep = WidgetUIGlobals::ClampStep(WidgetUIGlobals::menuStep);
    WidgetUIGlobals::menuStep = s_menuStep;
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_seatbelt_title"));

    auto save = []() {
        SeatbeltSystem::SaveSettings();
        DestroyWidgets();
        CreateWidgetsIfNeeded();
        UpdateWidgetPositions();
        LoadAudios();
        ShowBeltUI(IS_CHAR_IN_ANY_CAR(GetPlayerActor()));
    };

    {
        static int onOff = 0;
        onOff = s_enabled ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_seatbelt_enable"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(onOff);
        opt->onOptionChange->Add([opt, save]() {
            s_enabled = (opt->GetCurrentOptionValue() == 1);
            if (!s_enabled) { s_beltOn = false; ShowBeltUI(false); }
            save();
        });
    }

    // Icone/widget invisivel — logo apos "Ativar cinto"
    {
        static int inv = 0;
        inv = s_widgetInvisible ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_seatbelt_widget_invisible"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(inv);
        opt->onOptionChange->Add([opt, save]() {
            s_widgetInvisible = (opt->GetCurrentOptionValue() == 1);
            DestroyWidgets();
            CreateWidgetsIfNeeded();
            ShowBeltUI(s_enabled && IS_CHAR_IN_ANY_CAR(GetPlayerActor()));
            save();
        });
    }

    {
        static int autoInt = 0;
        autoInt = s_autoBelt ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_seatbelt_auto"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(autoInt);
        opt->onOptionChange->Add([opt, save]() {
            s_autoBelt = (opt->GetCurrentOptionValue() == 1);
            save();
        });
    }

    // Tempo automatico — passo 500 ms
    {
        static int delay = 3000;
        static int lastDelay = 3000;
        delay = s_autoDelayMs;
        lastDelay = delay;
        auto item = window->AddIntRange(GetTranslatedText("t_seatbelt_auto_time"), &delay, 0, 15000);
        item->addBy = 1;
        item->onOptionChange->Add([save]() {
            int step = 500;
            int cur = delay;
            if (cur == lastDelay + 1) delay = lastDelay + step;
            else if (cur == lastDelay - 1) delay = lastDelay - step;
            if (delay < 0) delay = 0;
            if (delay > 15000) delay = 15000;
            // alinha multiplo de 500
            delay = (delay / 500) * 500;
            lastDelay = delay;
            s_autoDelayMs = delay;
            save();
        });
    }

    {
        static int unlockExit = 0;
        unlockExit = s_autoUnlockExit ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_seatbelt_auto_unlock"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(unlockExit);
        opt->onOptionChange->Add([opt, save]() {
            s_autoUnlockExit = (opt->GetCurrentOptionValue() == 1);
            save();
        });
    }
{
        static int a3d = 0;
        a3d = s_audio3d ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_seatbelt_audio_3d"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(a3d);
        opt->onOptionChange->Add([opt, save]() {
            s_audio3d = (opt->GetCurrentOptionValue() == 1);
            DestroyAudios();
            LoadAudios();
            save();
        });
    }

    {
        static int vol = 100, lastVol = 100;
        vol = s_audioVolume; lastVol = vol;
        auto item = window->AddIntRange(GetTranslatedText("t_seatbelt_audio_volume"), &vol, 0, 500);
        item->addBy = 1;
        item->onOptionChange->Add([save]() {
            StepApply(&vol, &lastVol);
            if (vol < 0) vol = 0;
            if (vol > 500) vol = 500;
            s_audioVolume = vol;
            save();
        });
    }

    {
        static int dist = 50, lastDist = 50;
        dist = s_audioDistance; lastDist = dist;
        auto item = window->AddIntRange(GetTranslatedText("t_seatbelt_audio_distance"), &dist, 1, 1000);
        item->addBy = 1;
        item->onOptionChange->Add([save]() {
            StepApply(&dist, &lastDist);
            if (dist < 1) dist = 1;
            if (dist > 1000) dist = 1000;
            s_audioDistance = dist;
            save();
        });
    }

    {
        static int ix, iy, isz, lastIx, lastIy, lastIsz;
        ix = (int)s_iconX; iy = (int)s_iconY; isz = (int)s_iconSize;
        lastIx = ix; lastIy = iy; lastIsz = isz;
        auto px = window->AddIntRange(GetTranslatedText("t_seatbelt_icon_x"), &ix, -2000, 4000);
        px->addBy = 1;
        px->onOptionChange->Add([save]() { StepApply(&ix, &lastIx); s_iconX = (float)ix; save(); });
        auto py = window->AddIntRange(GetTranslatedText("t_seatbelt_icon_y"), &iy, -2000, 4000);
        py->addBy = 1;
        py->onOptionChange->Add([save]() { StepApply(&iy, &lastIy); s_iconY = (float)iy; save(); });
        auto psz = window->AddIntRange(GetTranslatedText("t_seatbelt_icon_size"), &isz, 20, 400);
        psz->addBy = 1;
        psz->onOptionChange->Add([save]() {
            StepApply(&isz, &lastIsz);
            if (isz < 20) isz = 20;
            if (isz > 400) isz = 400;
            s_iconSize = (float)isz;
            DestroyWidgets();
            CreateWidgetsIfNeeded();
            save();
        });
    }

    {
        static int wx, wy, wsz, lastWx, lastWy, lastWsz;
        wx = (int)s_widgetOffX; wy = (int)s_widgetOffY; wsz = (int)s_widgetSize;
        lastWx = wx; lastWy = wy; lastWsz = wsz;
        auto px = window->AddIntRange(GetTranslatedText("t_seatbelt_widget_x"), &wx, -2000, 4000);
        px->addBy = 1;
        px->onOptionChange->Add([save]() { StepApply(&wx, &lastWx); s_widgetOffX = (float)wx; save(); });
        auto py = window->AddIntRange(GetTranslatedText("t_seatbelt_widget_y"), &wy, -2000, 4000);
        py->addBy = 1;
        py->onOptionChange->Add([save]() { StepApply(&wy, &lastWy); s_widgetOffY = (float)wy; save(); });
        auto psz = window->AddIntRange(GetTranslatedText("t_seatbelt_widget_size"), &wsz, 40, 400);
        psz->addBy = 1;
        psz->onOptionChange->Add([save]() {
            StepApply(&wsz, &lastWsz);
            if (wsz < 40) wsz = 40;
            if (wsz > 400) wsz = 400;
            s_widgetSize = (float)wsz;
            if (s_btnWidget && menuSZK) { auto* r=menuSZK->GetRootContainer(); if(r) r->RemoveChild(s_btnWidget,true); s_btnWidget=nullptr; s_createdWidgetSize=-1; }
            CreateWidgetsIfNeeded();
            save();
        });
    }

    {
        static int drag = 0; drag = WidgetUIGlobals::dragMode ? 1 : 0;
        auto dopt = window->AddOptions(GetTranslatedText("t_widget_drag_move"));
        dopt->AddOption(GetTranslatedText("t_off"), 0);
        dopt->AddOption(GetTranslatedText("t_on"), 1);
        dopt->SetOptionIndex(drag);
        dopt->onOptionChange->Add([dopt](){ WidgetUIGlobals::dragMode = dopt->GetCurrentOptionValue() == 1; SaveSettings(); });
    }
    {
        static int stepIdx = 0;
        int vals[6] = {1, 5, 10, 20, 50, 100};
        stepIdx = 0;
        for (int i = 0; i < 6; i++) if (vals[i] == WidgetUIGlobals::menuStep) stepIdx = i;
        auto opt = window->AddOptions(GetTranslatedText("t_seatbelt_step"));
        opt->AddOption("1", 0);
        opt->AddOption("5", 1);
        opt->AddOption("10", 2);
        opt->AddOption("20", 3);
        opt->AddOption("50", 4);
        opt->AddOption("100", 5);
        opt->SetOptionIndex(stepIdx);
        opt->onOptionChange->Add([opt, save]() {
            int v = opt->GetCurrentOptionValue();
            int vals2[6] = {1, 5, 10, 20, 50, 100};
            if (v >= 0 && v < 6) { s_menuStep = vals2[v]; WidgetUIGlobals::menuStep = vals2[v]; }
            save();
        });
    }

    {
        auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
        back->onClick->Add([window]() {
            SeatbeltSystem::SaveSettings();
            window->Close();
            // Volta pro menu de widgets (de onde o cinto e aberto)
            TestWindow::OpenWidgetsMenu();
        });
    }
}

void SeatbeltSystem::OpenExtrasMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_extras_settings"));

    {
        auto btn = window->AddButton(GetTranslatedText("t_seatbelt_title"));
        btn->onClick->Add([window]() {
            window->Close();
            SeatbeltSystem::OpenSeatbeltMenu();
        });
    }

    {
        auto back = window->AddButton("~y~" + GetTranslatedText("close"));
        back->onClick->Add([window]() { window->Close(); });
    }
}

// Mover ICONE do cinto, NAO o widget
void SeatbeltSystem::GroupGetPos(float& x, float& y) { x = s_iconX; y = s_iconY; }
void SeatbeltSystem::GroupSetPos(float x, float y) {
    s_iconX = x; s_iconY = y;
    if (s_iconLock) s_iconLock->localOffset = CVector2D(s_iconX, s_iconY);
    if (s_iconUnlock) s_iconUnlock->localOffset = CVector2D(s_iconX, s_iconY);
    SaveSettings();
}
void SeatbeltSystem::GroupSetSize(float s) {
    s_iconSize = s;
    if (s_iconSize < 20.f) s_iconSize = 20.f;
    if (s_iconSize > 400.f) s_iconSize = 400.f;
    if (s_iconLock) s_iconLock->size = CVector2D(s_iconSize, s_iconSize);
    if (s_iconUnlock) s_iconUnlock->size = CVector2D(s_iconSize, s_iconSize);
    SaveSettings();
}
