#include "LightsLockDoorSystem.h"
#include "FileCache.h"
#include "WidgetUIGlobals.h"

#include "CleoFunctions.h"
#include "ModData.h"
#include "IniReaderWriter.hpp"
#include "TestWindow.h"
#include "DualPatrol.h"
#include "Vehicles.h"
#include "BottomMessage.h"

#include <filesystem>
#include <unordered_map>
#include <algorithm>

namespace
{
    // Defaults: o widget fica na mesma posicao inicial do widget de remap.
    constexpr float kDefaultLightsWidgetX = 1140.0f;
    constexpr float kDefaultLightsWidgetY = 50.0f;
    constexpr float kDefaultLightsWidgetSize = 160.0f;
    constexpr float kDefaultLightsStateX = 2060.0f;
    constexpr float kDefaultLightsStateY = 55.0f;
    constexpr float kDefaultLightsStateSize = 80.0f;
    constexpr float kDefaultLockWidgetX = 940.0f;
    constexpr float kDefaultLockWidgetY = 50.0f;
    constexpr float kDefaultLockWidgetSize = 150.0f;
    constexpr float kDefaultLockStateX = 1990.0f;
    constexpr float kDefaultLockStateY = 55.0f;
    constexpr float kDefaultLockStateSize = 80.0f;

    bool lightsEnabled = false;
    bool lockEnabled = false;
    bool lockAudioEnabled = false;
    bool lockAudio3d = false;
    int  lockAudioVolume = 100;   // 0-500 step 10
    int  lockAudioDistance = 50; // 1-1000 step 10
    bool lockAudioLoadedAs3d = false;
    bool lightsWidgetInvisible = false;
    bool lockWidgetInvisible = false;

    float lightsWidgetX = kDefaultLightsWidgetX;
    float lightsWidgetY = kDefaultLightsWidgetY;
    float lightsWidgetSize = kDefaultLightsWidgetSize;
    float lightsStateX = kDefaultLightsStateX;
    float lightsStateY = kDefaultLightsStateY;
    float lightsStateSize = kDefaultLightsStateSize;
    int lightsStep = 1;

    float lockWidgetX = kDefaultLockWidgetX;
    float lockWidgetY = kDefaultLockWidgetY;
    float lockWidgetSize = kDefaultLockWidgetSize;
    float lockStateX = kDefaultLockStateX;
    float lockStateY = kDefaultLockStateY;
    float lockStateSize = kDefaultLockStateSize;
    // Posicao do icone de trava FORA do veiculo (mesmo icone, posicao separada)
    float lockOutsideX = kDefaultLockStateX;
    float lockOutsideY = kDefaultLockStateY + 120.0f;
    float lockOutsideSize = kDefaultLockStateSize;
    int lockStep = 1;

    IContainer* lightsWidget = nullptr;
    IContainer* lightsStateOnWidget = nullptr;
    IContainer* lightsStateOffWidget = nullptr;
    IContainer* lockWidget = nullptr;
    IContainer* lockStateOnWidget = nullptr;
    IContainer* lockStateOffWidget = nullptr;
    
    IAudio* lockAudio = nullptr;
    IAudio* unlockAudio = nullptr;

    std::unordered_map<int, bool> lightsByCar;
    bool dualPatrolLightsCommanded = false;
    bool dualPatrolLightsState = false;
    // handle -> ultimo estado de farol (1/2) que ESTE mod mandou pra viatura do Dual Patrol.
    // So reenvia o opcode quando muda ou a viatura e nova: nada de opcode por frame, e nao briga com o LightsFuncs.
    std::unordered_map<int, int> dualPatrolApplied;
    std::unordered_map<int, bool> lockedByCar;

    std::string ExtraIniPath()
    {
        return modData->GetFile("settingsextra.ini");
    }

    int ClampStep(int v)
    {
        return (v == 1 || v == 5 || v == 10 || v == 20 || v == 50 || v == 100) ? v : 1;
    }

    void StepApply(int* value, int* last, int step)
    {
        step = ClampStep(step);
        const int cur = *value;
        if (cur == *last + 1) *value = *last + step;
        else if (cur == *last - 1) *value = *last - step;
        *last = *value;
    }

    // Farois: so veiculo atual / ultimo (so funciona dentro)
    int CurrentCar()
    {
        const int player = GetPlayerActor();
        if (ACTOR_DEFINED(player) && IS_CHAR_IN_ANY_CAR(player))
        {
            const int car = ACTOR_USED_CAR(player);
            if (car > 0 && CAR_DEFINED(car)) return car;
        }
        if (g_lastPlayerVehicle > 0 && CAR_DEFINED(g_lastPlayerVehicle))
            return g_lastPlayerVehicle;
        return -1;
    }

    // Trava: dentro = carro atual; a pe = veiculo MAIS PROXIMO (nao gruda no ultimo)
    constexpr float kLockNearRadius = 10.0f;

    int CurrentCarForLock()
    {
        const int player = GetPlayerActor();
        if (ACTOR_DEFINED(player) && IS_CHAR_IN_ANY_CAR(player))
        {
            const int car = ACTOR_USED_CAR(player);
            if (car > 0 && CAR_DEFINED(car)) return car;
        }

        // A pe: status e controle do veiculo mais perto do jogador
        CVector playerPos = GetPlayerPosition();
        auto nearList = Vehicles::GetAllCarsInSphere(playerPos, kLockNearRadius);
        float bestDist = 1e9f;
        int bestRef = -1;
        for (auto* veh : nearList)
        {
            if (!veh || !Vehicles::IsValid(veh) || veh->ref <= 0 || !CAR_DEFINED(veh->ref))
                continue;
            CVector cpos = veh->GetPosition();
            float d = distanceBetweenPoints(playerPos, cpos);
            if (d < bestDist)
            {
                bestDist = d;
                bestRef = veh->ref;
            }
        }
        return bestRef;
    }

    bool PlayerInside()
    {
        const int player = GetPlayerActor();
        return ACTOR_DEFINED(player) && IS_CHAR_IN_ANY_CAR(player);
    }

    void DestroyOne(IContainer*& c)
    {
        if (!c || !menuSZK) { c = nullptr; return; }
        auto* root = menuSZK->GetRootContainer();
        if (root) root->RemoveChild(c, true);
        c = nullptr;
    }

    void DestroyWidgets()
    {
        DestroyOne(lightsWidget);
        DestroyOne(lightsStateOnWidget);
        DestroyOne(lightsStateOffWidget);
        DestroyOne(lockWidget);
        DestroyOne(lockStateOnWidget);
        DestroyOne(lockStateOffWidget);
    }

    IContainer* MakeDragIcon(const char* tag, float x, float y, float sz, const std::string& img, bool inv)
    {
        if (!menuSZK) return nullptr;
        auto* root = menuSZK->GetRootContainer();
        if (!root) return nullptr;
        auto* c = menuSZK->CreateContainer(tag);
        c->localOffset = CVector2D(x, y);
        c->size = CVector2D(sz, sz);
        c->horizontalAlign = HorizontalAlign::Left;
        c->verticalAlign = VerticalAlign::Top;
        c->drawBackground = false;
        c->backgroundColor = CRGBA(0, 0, 0, 0);
        c->clickThroughMode = ClickThroughMode::CantClickThrough;
        c->canBeDragged = WidgetUIGlobals::dragMode;
        // Igual gasolina: some no mapa/radar e nao aceita toque
        c->hideWhenPauseGame = true;
        if (inv)
        {
            auto invisible = modData->GetFileFromAssets("extras/widget_invisible.png");
            if (SZKFileExists(invisible)) c->SetBackgroundImage(invisible);
            else c->backgroundColor = CRGBA(0,0,0,0);
        }
        else if (SZKFileExists(img))
            c->SetBackgroundImage(img);
        root->AddChild(c);
        return c;
    }

    bool PullDrag(IContainer* c, float& x, float& y)
    {
        if (!c || !WidgetUIGlobals::dragMode) return false;
        float nx = c->localOffset.x, ny = c->localOffset.y;
        if ((int)nx != (int)x || (int)ny != (int)y) { x = nx; y = ny; return true; }
        return false;
    }


    void DestroyAudios()
    {
        if (!menuSZK) return;
        if (lockAudio) { menuSZK->UnloadAudio(lockAudio); lockAudio = nullptr; }
        if (unlockAudio) { menuSZK->UnloadAudio(unlockAudio); unlockAudio = nullptr; }
    }

    void LoadAudios()
    {
        if (!menuSZK || !lockAudioEnabled) return;
        // Se mudou 2D/3D, recarrega
        if ((lockAudio || unlockAudio) && lockAudioLoadedAs3d != lockAudio3d)
            DestroyAudios();
        const auto lockPath = modData->GetFileFromAssets("audios/extras/lockdoor_lock.wav");
        const auto unlockPath = modData->GetFileFromAssets("audios/extras/lockdoor_unlock.wav");
        if (!lockAudio && SZKFileExists(lockPath))
            lockAudio = lockAudio3d ? menuSZK->Load3DAudio(lockPath) : menuSZK->LoadAudio(lockPath);
        if (!unlockAudio && SZKFileExists(unlockPath))
            unlockAudio = lockAudio3d ? menuSZK->Load3DAudio(unlockPath) : menuSZK->LoadAudio(unlockPath);
        lockAudioLoadedAs3d = lockAudio3d;
    }

    void PlayLockSound(bool locking)
    {
        // Som fora do veiculo; trava e destrava (locking true/false)
        if (!lockAudioEnabled || PlayerInside() || !menuSZK) return;
        LoadAudios();
        IAudio* audio = locking ? lockAudio : unlockAudio;
        if (!audio) return; // arquivo ausente nao crasha
        float vol = (float)lockAudioVolume / 100.0f;
        if (vol < 0.f) vol = 0.f;
        audio->SetVolume(vol);
        if (lockAudio3d && audio->Is3D())
        {
            int car = CurrentCarForLock();
            if (car > 0 && CAR_DEFINED(car))
            {
                void* cv = menuSZK->GetCVehicleFromRef(car);
                if (cv)
                    audio->AttachToCPlaceable(cv);
            }
        }
        audio->Play();
    }

    void ToggleLights()
    {
        if (!lightsEnabled || !PlayerInside()) return;
        const int car = CurrentCar();
        if (car <= 0 || !CAR_DEFINED(car)) return;
        const bool next = !lightsByCar[car];
        lightsByCar[car] = next;
        // A implementação desta base que já funcionava usa exclusivamente
        // 067F/FORCE_CAR_LIGHTS.
        FORCE_CAR_LIGHTS(car, next ? 2 : 1);

        // Guarda o comando para que novas viaturas do Dual Patrol recebam
        // automaticamente o mesmo estado no Update.
        dualPatrolLightsCommanded = true;
        dualPatrolLightsState = next;

        // Clique do jogador: aplica na hora em todas (so no clique, custo irrelevante).
        dualPatrolApplied.clear();
        for (auto* escort : DualPatrol::escortVehicles)
        {
            if (!escort || !Vehicles::IsValid(escort)) continue;
            if (escort->ref <= 0 || !CAR_DEFINED(escort->ref)) continue;
            FORCE_CAR_LIGHTS(escort->ref, next ? 2 : 1);
            dualPatrolApplied[escort->ref] = next ? 2 : 1;
        }
    }

    void ToggleLockDoor()
    {
        if (!lockEnabled) return;
        const int car = CurrentCarForLock();
        if (car <= 0 || !CAR_DEFINED(car)) return;
        const bool next = !lockedByCar[car];
        lockedByCar[car] = next;
        // Mode 2: locked. O jogador continua podendo sair do proprio veiculo.
        LOCK_CAR_DOORS(car, next ? 2 : 1);
        PlayLockSound(next);
    }

    void CreateWidgets()
    {
        if (!menuSZK) return;
        DestroyWidgets();
        const std::string normalBg = modData->GetFileFromMenuSZK("assets/widget_background1.png");
        const std::string invisible = modData->GetFileFromAssets("extras/widget_invisible.png");
        const bool invExists = SZKFileExists(invisible);

        if (lightsEnabled)
        {
            const auto base = modData->GetFile("assets/widgets/widget_lights.png");
            const auto onPath = modData->GetFileFromAssets("extras/lightsextraon.png");
            const auto offPath = modData->GetFileFromAssets("extras/lightsextraoff.png");
            // Só o widget da pasta "widgets" fica invisível. Os de "extras" (estado) ficam visíveis.
            const bool useInv = lightsWidgetInvisible && invExists;
            const std::string bgMain = useInv ? invisible : normalBg;
            const auto baseImage = useInv ? invisible : base;
            if (SZKFileExists(base))
            {
                lightsWidget = MakeDragIcon("lights_widget", lightsWidgetX, lightsWidgetY, lightsWidgetSize, baseImage, useInv);
                if (lightsWidget) lightsWidget->onClick->Add([](){ if (WidgetUIGlobals::dragMode) return; ToggleLights(); });
            }
            if (SZKFileExists(onPath))
            {
                lightsStateOnWidget = MakeDragIcon("lights_state_on", lightsStateX, lightsStateY, lightsStateSize, onPath, false);
                if (lightsStateOnWidget) lightsStateOnWidget->onClick->Add([](){ if (WidgetUIGlobals::dragMode) return; ToggleLights(); });
            }
            if (SZKFileExists(offPath))
            {
                lightsStateOffWidget = MakeDragIcon("lights_state_off", lightsStateX, lightsStateY, lightsStateSize, offPath, false);
                if (lightsStateOffWidget) lightsStateOffWidget->onClick->Add([](){ if (WidgetUIGlobals::dragMode) return; ToggleLights(); });
            }
        }

        if (lockEnabled)
        {
            const auto base = modData->GetFile("assets/widgets/widget_lockdoor.png");
            const auto lockPath = modData->GetFileFromAssets("extras/lockdoorlock.png");
            const auto unlockPath = modData->GetFileFromAssets("extras/lockdoorunlock.png");
            const bool useInv = lockWidgetInvisible && invExists;
            const std::string bgMain = useInv ? invisible : normalBg;
            const auto baseImage = useInv ? invisible : base;
            if (SZKFileExists(base))
            {
                lockWidget = MakeDragIcon("lock_widget", lockWidgetX, lockWidgetY, lockWidgetSize, baseImage, useInv);
                if (lockWidget) lockWidget->onClick->Add([](){ if (WidgetUIGlobals::dragMode) return; ToggleLockDoor(); });
            }
            if (SZKFileExists(lockPath))
            {
                lockStateOnWidget = MakeDragIcon("lock_state_on", lockStateX, lockStateY, lockStateSize, lockPath, false);
                if (lockStateOnWidget) lockStateOnWidget->onClick->Add([](){ if (WidgetUIGlobals::dragMode) return; ToggleLockDoor(); });
            }
            if (SZKFileExists(unlockPath))
            {
                lockStateOffWidget = MakeDragIcon("lock_state_off", lockStateX, lockStateY, lockStateSize, unlockPath, false);
                if (lockStateOffWidget) lockStateOffWidget->onClick->Add([](){ if (WidgetUIGlobals::dragMode) return; ToggleLockDoor(); });
            }
        }
    }

    void UpdatePositions()
    {
        auto place = [](IContainer* c, float x, float y, float sz) {
            if (!c) return;
            // Durante arraste o menuSZK controla localOffset
            if (!WidgetUIGlobals::dragMode)
                c->localOffset = CVector2D(x, y);
            c->size = CVector2D(sz, sz);
            c->canBeDragged = WidgetUIGlobals::dragMode;
        };
        place(lightsWidget, lightsWidgetX, lightsWidgetY, lightsWidgetSize);
        place(lightsStateOnWidget, lightsStateX, lightsStateY, lightsStateSize);
        place(lightsStateOffWidget, lightsStateX, lightsStateY, lightsStateSize);
        place(lockWidget, lockWidgetX, lockWidgetY, lockWidgetSize);

        // Dentro = posicao padrao; fora = posicao separada do icone de trava
        const bool inside = PlayerInside();
        const float lx = inside ? lockStateX : lockOutsideX;
        const float ly = inside ? lockStateY : lockOutsideY;
        const float lsz = inside ? lockStateSize : lockOutsideSize;
        place(lockStateOnWidget, lx, ly, lsz);
        place(lockStateOffWidget, lx, ly, lsz);
    }

    void UpdateVisibility()
    {
        const bool inside = PlayerInside();
        const int carLights = CurrentCar();
        const int carLock = CurrentCarForLock();
        const bool validLights = carLights > 0 && CAR_DEFINED(carLights);
        const bool validLock = carLock > 0 && CAR_DEFINED(carLock);
        const bool showLights = lightsEnabled && inside && validLights;
        // Widget de trava: dentro do carro OU a pe perto de um veiculo
        const bool showLock = lockEnabled && validLock;

        const bool lightsOn = validLights && lightsByCar[carLights];
        // lockedByCar: se nunca registrou, assume destrancado (false)
        const bool lockOn = validLock && lockedByCar[carLock];
        if (lightsWidget) lightsWidget->isVisible = showLights;
        if (lightsStateOnWidget) lightsStateOnWidget->isVisible = showLights && lightsOn;
        if (lightsStateOffWidget) lightsStateOffWidget->isVisible = showLights && !lightsOn;

        if (lockWidget) lockWidget->isVisible = showLock;
        if (lockStateOnWidget) lockStateOnWidget->isVisible = showLock && lockOn;
        if (lockStateOffWidget) lockStateOffWidget->isVisible = showLock && !lockOn;
    }

    void SaveCommon(IniReaderWriter& ini)
    {
        ini.SetInt("lights", "enabled", lightsEnabled ? 1 : 0);
        ini.SetInt("lights", "widget invisible", lightsWidgetInvisible ? 1 : 0);
        ini.SetInt("lights", "widget_x", (int)lightsWidgetX);
        ini.SetInt("lights", "widget_y", (int)lightsWidgetY);
        ini.SetInt("lights", "widget_size", (int)lightsWidgetSize);
        ini.SetInt("lights", "state_x", (int)lightsStateX);
        ini.SetInt("lights", "state_y", (int)lightsStateY);
        ini.SetInt("lights", "state_size", (int)lightsStateSize);
        ini.SetInt("lights", "menu_step", lightsStep);

        ini.SetInt("lockdoor", "enabled", lockEnabled ? 1 : 0);
        ini.SetInt("lockdoor", "widget invisible", lockWidgetInvisible ? 1 : 0);
        ini.SetInt("lockdoor", "audio", lockAudioEnabled ? 1 : 0);
        ini.SetInt("lockdoor", "audio_3d", lockAudio3d ? 1 : 0);
        ini.SetInt("lockdoor", "audio_volume", lockAudioVolume);
        ini.SetInt("lockdoor", "audio_distance", lockAudioDistance);
        ini.SetInt("lockdoor", "widget_x", (int)lockWidgetX);
        ini.SetInt("lockdoor", "widget_y", (int)lockWidgetY);
        ini.SetInt("lockdoor", "widget_size", (int)lockWidgetSize);
        ini.SetInt("lockdoor", "state_x", (int)lockStateX);
        ini.SetInt("lockdoor", "state_y", (int)lockStateY);
        ini.SetInt("lockdoor", "state_size", (int)lockStateSize);
        ini.SetInt("lockdoor", "outside_x", (int)lockOutsideX);
        ini.SetInt("lockdoor", "outside_y", (int)lockOutsideY);
        ini.SetInt("lockdoor", "outside_size", (int)lockOutsideSize);
        ini.SetInt("lockdoor", "menu_step", lockStep);
    }

    void Recreate()
    {
        CreateWidgets();
        UpdatePositions();
        UpdateVisibility();
    }

    void AddStepOptions(IWindow* window, int& step)
    {
        static int stepIdx = 0;
        const int vals[6] = {1,5,10,20,50,100};
        step = ClampStep(step);
        stepIdx = 0;
        for (int i=0;i<6;i++) if (vals[i] == step) stepIdx = i;
        auto opt = window->AddOptions(GetTranslatedText("t_vehicle_widgets_step"));
        opt->AddOption("1",0); opt->AddOption("5",1); opt->AddOption("10",2); opt->AddOption("20",3); opt->AddOption("50",4); opt->AddOption("100",5);
        opt->SetOptionIndex(stepIdx);
        opt->onOptionChange->Add([opt, &step]() {
            const int vals2[6] = {1,5,10,20,50,100};
            const int v = opt->GetCurrentOptionValue();
            if (v >= 0 && v < 6) step = vals2[v];
        });
    }
}

void LightsLockDoorSystem::LoadSettings()
{
    IniReaderWriter ini;
    const auto path=ExtraIniPath();
    if (std::filesystem::exists(path)) ini.LoadFromFile(path);

    lightsEnabled=ini.GetInt("lights","enabled",0)!=0;
    lightsWidgetInvisible=ini.GetInt("lights","widget invisible",0)!=0;
    lightsWidgetX=(float)ini.GetDouble("lights","widget_x",kDefaultLightsWidgetX);
    lightsWidgetY=(float)ini.GetDouble("lights","widget_y",kDefaultLightsWidgetY);
    lightsWidgetSize=(float)ini.GetDouble("lights","widget_size",kDefaultLightsWidgetSize);
    lightsStateX=(float)ini.GetDouble("lights","state_x",kDefaultLightsStateX);
    lightsStateY=(float)ini.GetDouble("lights","state_y",kDefaultLightsStateY);
    lightsStateSize=(float)ini.GetDouble("lights","state_size",kDefaultLightsStateSize);
    lightsStep=ClampStep(ini.GetInt("lights","menu_step",5));

    lockEnabled=ini.GetInt("lockdoor","enabled",0)!=0;
    lockWidgetInvisible=ini.GetInt("lockdoor","widget invisible",0)!=0;
    lockAudioEnabled=ini.GetInt("lockdoor","audio",0)!=0;
    lockAudio3d=ini.GetInt("lockdoor","audio_3d",0)!=0;
    lockAudioVolume=ini.GetInt("lockdoor","audio_volume",100);
    if (lockAudioVolume < 0) lockAudioVolume = 0;
    if (lockAudioVolume > 500) lockAudioVolume = 500;
    lockAudioDistance=ini.GetInt("lockdoor","audio_distance",50);
    if (lockAudioDistance < 1) lockAudioDistance = 1;
    if (lockAudioDistance > 1000) lockAudioDistance = 1000;
    lockWidgetX=(float)ini.GetDouble("lockdoor","widget_x",kDefaultLockWidgetX);
    lockWidgetY=(float)ini.GetDouble("lockdoor","widget_y",kDefaultLockWidgetY);
    lockWidgetSize=(float)ini.GetDouble("lockdoor","widget_size",kDefaultLockWidgetSize);
    lockStateX=(float)ini.GetDouble("lockdoor","state_x",kDefaultLockStateX);
    lockStateY=(float)ini.GetDouble("lockdoor","state_y",kDefaultLockStateY);
    lockStateSize=(float)ini.GetDouble("lockdoor","state_size",kDefaultLockStateSize);
    lockOutsideX=(float)ini.GetDouble("lockdoor","outside_x",kDefaultLockStateX);
    lockOutsideY=(float)ini.GetDouble("lockdoor","outside_y",kDefaultLockStateY + 120.0);
    lockOutsideSize=(float)ini.GetDouble("lockdoor","outside_size",kDefaultLockStateSize);
    lockStep=ClampStep(ini.GetInt("lockdoor","menu_step",5));

    if (lightsWidgetSize<40) lightsWidgetSize=40; if(lightsWidgetSize>400)lightsWidgetSize=400;
    if (lightsStateSize<20) lightsStateSize=20; if(lightsStateSize>400)lightsStateSize=400;
    if (lockWidgetSize<40) lockWidgetSize=40; if(lockWidgetSize>400)lockWidgetSize=400;
    if (lockStateSize<20) lockStateSize=20; if(lockStateSize>400)lockStateSize=400;
    if (lockOutsideSize<20) lockOutsideSize=20; if(lockOutsideSize>400)lockOutsideSize=400;
}

void LightsLockDoorSystem::SaveSettings()
{
    IniReaderWriter ini;
    const auto path=ExtraIniPath();
    if (std::filesystem::exists(path)) ini.LoadFromFile(path);
    SaveCommon(ini);
    ini.SaveToFile(path);
}

void LightsLockDoorSystem::Initialize() { LoadSettings(); }

void LightsLockDoorSystem::OnPlayerReady()
{
    LoadSettings();
    SaveSettings();
    DestroyAudios();
    LoadAudios();
    Recreate();
}

void LightsLockDoorSystem::Update(float)
{
    bool ch = false;
    ch |= PullDrag(lightsWidget, lightsWidgetX, lightsWidgetY);
    ch |= PullDrag(lightsStateOnWidget, lightsStateX, lightsStateY);
    ch |= PullDrag(lockWidget, lockWidgetX, lockWidgetY);
    // Arraste do icone de estado: dentro grava posicao interna; fora grava posicao externa
    const bool insideNow = PlayerInside();
    if (insideNow)
    {
        ch |= PullDrag(lockStateOnWidget, lockStateX, lockStateY);
        if (lockStateOffWidget && WidgetUIGlobals::dragMode) {
            float nx=lockStateOffWidget->localOffset.x, ny=lockStateOffWidget->localOffset.y;
            if ((int)nx!=(int)lockStateX||(int)ny!=(int)lockStateY){lockStateX=nx;lockStateY=ny;ch=true;}
        }
    }
    else
    {
        ch |= PullDrag(lockStateOnWidget, lockOutsideX, lockOutsideY);
        if (lockStateOffWidget && WidgetUIGlobals::dragMode) {
            float nx=lockStateOffWidget->localOffset.x, ny=lockStateOffWidget->localOffset.y;
            if ((int)nx!=(int)lockOutsideX||(int)ny!=(int)lockOutsideY){lockOutsideX=nx;lockOutsideY=ny;ch=true;}
        }
    }
    if (lightsStateOffWidget && WidgetUIGlobals::dragMode) {
        float nx=lightsStateOffWidget->localOffset.x, ny=lightsStateOffWidget->localOffset.y;
        if ((int)nx!=(int)lightsStateX||(int)ny!=(int)lightsStateY){lightsStateX=nx;lightsStateY=ny;ch=true;}
    }
    if (ch) LightsLockDoorSystem::SaveSettings();

    if (!menuSZK) return;
    if (!lightsEnabled && !lockEnabled)
    {
        if (lightsWidget||lockWidget) DestroyWidgets();
        return;
    }
    const bool lightsMissing = lightsEnabled && !lightsWidget;
    const bool lockMissing = lockEnabled && !lockWidget;
    if (lightsMissing || lockMissing)
    {
        // Antes: CreateWidgets() todo frame quando faltava algum PNG. Agora no maximo a cada 3s.
        static unsigned long long s_lastTry = 0;
        if (SZKThrottle(s_lastTry, 3000ULL)) CreateWidgets();
    }
    UpdatePositions();

    // Enquanto o comando de farol estiver ativo, mantenha todas as viaturas
    // atualmente no Dual Patrol sincronizadas. Isso tambem cobre viaturas
    // que forem criadas depois do clique.
    // v67: antes isso rodava TODO frame (varredura + 3 opcodes por viatura). Agora: a cada 250 ms, lendo a lista
    // pronta do DualPatrol, e so manda o opcode pra viatura nova ou com estado diferente. Se o LightsFuncs mudar o farol
    // da viatura depois, este mod nao reimpoe o estado antigo (quem clicou por ultimo vale).
    if (lightsEnabled && dualPatrolLightsCommanded)
    {
        static unsigned long long s_dpLightsMs = 0;
        if (SZKThrottle(s_dpLightsMs, 250ULL))
        {
            const int forcedState = dualPatrolLightsState ? 2 : 1;
            int handles[32];
            const int n = DualPatrol::GetHandleSnapshot(handles, 32);
            for (int i = 0; i < n; i++)
            {
                const int ref = handles[i];
                if (ref <= 0) continue;
                auto it = dualPatrolApplied.find(ref);
                if (it != dualPatrolApplied.end() && it->second == forcedState) continue;
                if (!CAR_DEFINED(ref)) continue;   // so checa quando vai aplicar de fato
                FORCE_CAR_LIGHTS(ref, forcedState);
                dualPatrolApplied[ref] = forcedState;
            }
            // esquece handles que nao estao mais no apoio (handle pode ser reaproveitado pelo jogo)
            if (dualPatrolApplied.size() > (size_t)n)
            {
                for (auto it = dualPatrolApplied.begin(); it != dualPatrolApplied.end();)
                {
                    bool found = false;
                    for (int i = 0; i < n; i++) if (handles[i] == it->first) { found = true; break; }
                    it = found ? std::next(it) : dualPatrolApplied.erase(it);
                }
            }
        }
    }

    UpdateVisibility();
}

void LightsLockDoorSystem::OpenLightsMenu()
{
    LoadSettings();
    auto window=menuSZK->CreateWindow(g_defaultMenuPosition.x,g_defaultMenuPosition.y,800,GetTranslatedText("t_lights_title"));
    auto opt=window->AddOptions(GetTranslatedText("t_lights_enable"));
    opt->AddOption(GetTranslatedText("t_off"),0); opt->AddOption(GetTranslatedText("t_on"),1); opt->SetOptionIndex(lightsEnabled?1:0);
    opt->onOptionChange->Add([opt](){ lightsEnabled=opt->GetCurrentOptionValue()==1; SaveSettings(); Recreate(); });
    auto inv=window->AddOptions(GetTranslatedText("t_lights_widget_invisible"));
    inv->AddOption(GetTranslatedText("t_off"),0); inv->AddOption(GetTranslatedText("t_on"),1); inv->SetOptionIndex(lightsWidgetInvisible?1:0);
    inv->onOptionChange->Add([inv](){ lightsWidgetInvisible=inv->GetCurrentOptionValue()==1; SaveSettings(); Recreate(); });

    static int wx,wy,ws,lx,ly,ls,sx,sy,ss,lsx,lsy,lss;
    wx=(int)lightsWidgetX; wy=(int)lightsWidgetY; ws=(int)lightsWidgetSize;
    lx=wx; ly=wy; ls=ws;
    sx=(int)lightsStateX; sy=(int)lightsStateY; ss=(int)lightsStateSize;
    lsx=sx; lsy=sy; lss=ss;
    auto ix=window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_x"),&wx,-2000,4000); ix->addBy=1; ix->onOptionChange->Add([&](){StepApply(&wx,&lx,lightsStep);lightsWidgetX=(float)wx;Recreate();});
    auto iy=window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_y"),&wy,-2000,4000); iy->addBy=1; iy->onOptionChange->Add([&](){StepApply(&wy,&ly,lightsStep);lightsWidgetY=(float)wy;Recreate();});
    auto is=window->AddIntRange(GetTranslatedText("t_vehicle_widgets_size"),&ws,40,400); is->addBy=1; is->onOptionChange->Add([&](){StepApply(&ws,&ls,lightsStep);lightsWidgetSize=(float)std::clamp(ws,40,400);Recreate();});
    auto six=window->AddIntRange(GetTranslatedText("t_lights_state_x"),&sx,-2000,4000); six->addBy=1; six->onOptionChange->Add([&](){StepApply(&sx,&lsx,lightsStep);lightsStateX=(float)sx;Recreate();});
    auto siy=window->AddIntRange(GetTranslatedText("t_lights_state_y"),&sy,-2000,4000); siy->addBy=1; siy->onOptionChange->Add([&](){StepApply(&sy,&lsy,lightsStep);lightsStateY=(float)sy;Recreate();});
    auto sis=window->AddIntRange(GetTranslatedText("t_lights_state_size"),&ss,20,400); sis->addBy=1; sis->onOptionChange->Add([&](){StepApply(&ss,&lss,lightsStep);lightsStateSize=(float)std::clamp(ss,20,400);Recreate();});

    AddStepOptions(window,lightsStep);
    {
        static int drag = 0; drag = WidgetUIGlobals::dragMode ? 1 : 0;
        auto dopt = window->AddOptions(GetTranslatedText("t_widget_drag_move"));
        dopt->AddOption(GetTranslatedText("t_off"), 0);
        dopt->AddOption(GetTranslatedText("t_on"), 1);
        dopt->SetOptionIndex(drag);
        dopt->onOptionChange->Add([dopt](){ WidgetUIGlobals::dragMode = dopt->GetCurrentOptionValue() == 1; SaveSettings(); });
    }
    auto back=window->AddButton("~y~"+GetTranslatedText("close")); back->onClick->Add([window](){SaveSettings();Recreate();window->Close();TestWindow::OpenWidgetsMenu();});
}

void LightsLockDoorSystem::OpenLockDoorMenu()
{
    LoadSettings();
    auto window=menuSZK->CreateWindow(g_defaultMenuPosition.x,g_defaultMenuPosition.y,800,GetTranslatedText("t_lockdoor_title"));
    auto opt=window->AddOptions(GetTranslatedText("t_lockdoor_enable"));
    opt->AddOption(GetTranslatedText("t_off"),0); opt->AddOption(GetTranslatedText("t_on"),1); opt->SetOptionIndex(lockEnabled?1:0);
    opt->onOptionChange->Add([opt](){ lockEnabled=opt->GetCurrentOptionValue()==1; SaveSettings(); Recreate(); });
    auto inv=window->AddOptions(GetTranslatedText("t_lockdoor_widget_invisible"));
    inv->AddOption(GetTranslatedText("t_off"),0); inv->AddOption(GetTranslatedText("t_on"),1); inv->SetOptionIndex(lockWidgetInvisible?1:0);
    inv->onOptionChange->Add([inv](){ lockWidgetInvisible=inv->GetCurrentOptionValue()==1; SaveSettings(); Recreate(); });
    auto audio=window->AddOptions(GetTranslatedText("t_lockdoor_audio"));
    audio->AddOption(GetTranslatedText("t_off"),0); audio->AddOption(GetTranslatedText("t_on"),1); audio->SetOptionIndex(lockAudioEnabled?1:0);
    audio->onOptionChange->Add([audio](){ lockAudioEnabled=audio->GetCurrentOptionValue()==1; if(!lockAudioEnabled) DestroyAudios(); else LoadAudios(); SaveSettings(); });
    {
        auto a3d=window->AddOptions(GetTranslatedText("t_lockdoor_audio_3d"));
        a3d->AddOption(GetTranslatedText("t_off"),0); a3d->AddOption(GetTranslatedText("t_on"),1); a3d->SetOptionIndex(lockAudio3d?1:0);
        a3d->onOptionChange->Add([a3d](){
            lockAudio3d = a3d->GetCurrentOptionValue()==1;
            DestroyAudios();
            if (lockAudioEnabled) LoadAudios();
            SaveSettings();
        });
    }
    {
        static int vol=100, lastVol=100;
        vol = lockAudioVolume; lastVol = vol;
        auto item = window->AddIntRange(GetTranslatedText("t_lockdoor_audio_volume"), &vol, 0, 500);
        item->addBy = 10.f;
        item->onOptionChange->Add([](){
            // passo 10
            if (vol > lastVol) vol = lastVol + 10;
            else if (vol < lastVol) vol = lastVol - 10;
            if (vol < 0) vol = 0;
            if (vol > 500) vol = 500;
            lastVol = vol;
            lockAudioVolume = vol;
            SaveSettings();
        });
    }
    {
        static int dist=50, lastDist=50;
        dist = lockAudioDistance; lastDist = dist;
        auto item = window->AddIntRange(GetTranslatedText("t_lockdoor_audio_distance"), &dist, 1, 1000);
        item->addBy = 10.f;
        item->onOptionChange->Add([](){
            if (dist > lastDist) dist = lastDist + 10;
            else if (dist < lastDist) dist = lastDist - 10;
            if (dist < 1) dist = 1;
            if (dist > 1000) dist = 1000;
            lastDist = dist;
            lockAudioDistance = dist;
            SaveSettings();
        });
    }

    static int wx,wy,ws,lx,ly,ls,sx,sy,ss,lsx,lsy,lss;
    static int ox,oy,osz,lox,loy,losz;
    wx=(int)lockWidgetX; wy=(int)lockWidgetY; ws=(int)lockWidgetSize;
    lx=wx; ly=wy; ls=ws;
    sx=(int)lockStateX; sy=(int)lockStateY; ss=(int)lockStateSize;
    lsx=sx; lsy=sy; lss=ss;
    ox=(int)lockOutsideX; oy=(int)lockOutsideY; osz=(int)lockOutsideSize;
    lox=ox; loy=oy; losz=osz;
    auto ix=window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_x"),&wx,-2000,4000); ix->addBy=1; ix->onOptionChange->Add([&](){StepApply(&wx,&lx,lockStep);lockWidgetX=(float)wx;Recreate();});
    auto iy=window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_y"),&wy,-2000,4000); iy->addBy=1; iy->onOptionChange->Add([&](){StepApply(&wy,&ly,lockStep);lockWidgetY=(float)wy;Recreate();});
    auto is=window->AddIntRange(GetTranslatedText("t_vehicle_widgets_size"),&ws,40,400); is->addBy=1; is->onOptionChange->Add([&](){StepApply(&ws,&ls,lockStep);lockWidgetSize=(float)std::clamp(ws,40,400);Recreate();});
    // Posicao do icone DENTRO do veiculo
    auto six=window->AddIntRange(GetTranslatedText("t_lockdoor_state_x"),&sx,-2000,4000); six->addBy=1; six->onOptionChange->Add([&](){StepApply(&sx,&lsx,lockStep);lockStateX=(float)sx;Recreate();});
    auto siy=window->AddIntRange(GetTranslatedText("t_lockdoor_state_y"),&sy,-2000,4000); siy->addBy=1; siy->onOptionChange->Add([&](){StepApply(&sy,&lsy,lockStep);lockStateY=(float)sy;Recreate();});
    auto sis=window->AddIntRange(GetTranslatedText("t_lockdoor_state_size"),&ss,20,400); sis->addBy=1; sis->onOptionChange->Add([&](){StepApply(&ss,&lss,lockStep);lockStateSize=(float)std::clamp(ss,20,400);Recreate();});
    // Posicao do icone FORA do veiculo (separada)
    auto oix=window->AddIntRange(GetTranslatedText("t_lockdoor_outside_x"),&ox,-2000,4000); oix->addBy=1; oix->onOptionChange->Add([&](){StepApply(&ox,&lox,lockStep);lockOutsideX=(float)ox;Recreate();});
    auto oiy=window->AddIntRange(GetTranslatedText("t_lockdoor_outside_y"),&oy,-2000,4000); oiy->addBy=1; oiy->onOptionChange->Add([&](){StepApply(&oy,&loy,lockStep);lockOutsideY=(float)oy;Recreate();});
    auto ois=window->AddIntRange(GetTranslatedText("t_lockdoor_outside_size"),&osz,20,400); ois->addBy=1; ois->onOptionChange->Add([&](){StepApply(&osz,&losz,lockStep);lockOutsideSize=(float)std::clamp(osz,20,400);Recreate();});

    AddStepOptions(window,lockStep);
    {
        static int drag = 0; drag = WidgetUIGlobals::dragMode ? 1 : 0;
        auto dopt = window->AddOptions(GetTranslatedText("t_widget_drag_move"));
        dopt->AddOption(GetTranslatedText("t_off"), 0);
        dopt->AddOption(GetTranslatedText("t_on"), 1);
        dopt->SetOptionIndex(drag);
        dopt->onOptionChange->Add([dopt](){ WidgetUIGlobals::dragMode = dopt->GetCurrentOptionValue() == 1; SaveSettings(); });
    }
    // No final: alinha icone de fora com a posicao do de dentro
    {
        auto alignBtn = window->AddButton(GetTranslatedText("t_lockdoor_align_outside_to_inside"));
        alignBtn->onClick->Add([]() {
            lockOutsideX = lockStateX;
            lockOutsideY = lockStateY;
            lockOutsideSize = lockStateSize;
            SaveSettings();
            Recreate();
            BottomMessage::SetMessage(GetTranslatedText("t_lockdoor_aligned"), 2500);
        });
    }
    auto back=window->AddButton("~y~"+GetTranslatedText("close")); back->onClick->Add([window](){SaveSettings();Recreate();window->Close();TestWindow::OpenWidgetsMenu();});
}

// Mover ICONES (state), NAO os widgets de clique
void LightsLockDoorSystem::GroupGetLightsPos(float& x, float& y) { x = lightsStateX; y = lightsStateY; }
void LightsLockDoorSystem::GroupSetLightsPos(float x, float y) { lightsStateX = x; lightsStateY = y; Recreate(); SaveSettings(); }
void LightsLockDoorSystem::GroupSetLightsSize(float s) { lightsStateSize = s; if (lightsStateSize < 20) lightsStateSize = 20; if (lightsStateSize > 400) lightsStateSize = 400; Recreate(); SaveSettings(); }
void LightsLockDoorSystem::GroupGetLockPos(float& x, float& y) { x = lockStateX; y = lockStateY; }
void LightsLockDoorSystem::GroupSetLockPos(float x, float y) { lockStateX = x; lockStateY = y; Recreate(); SaveSettings(); }
void LightsLockDoorSystem::GroupSetLockSize(float s) { lockStateSize = s; if (lockStateSize < 20) lockStateSize = 20; if (lockStateSize > 400) lockStateSize = 400; Recreate(); SaveSettings(); }
