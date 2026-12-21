#include "MotorSystem.h"
#include "FileCache.h"
#include "WidgetUIGlobals.h"
#include "GasolineSystem.h"
#include "Partners.h"
#include "BottomMessage.h"

#include "CleoFunctions.h"
#include "ModData.h"
#include "IniReaderWriter.hpp"
#include "TestWindow.h"
#include "Vehicles.h"

#include <filesystem>
#include <unordered_map>
#include <algorithm>

namespace
{
    constexpr float kDefaultWidgetX = 1360.0f;
    constexpr float kDefaultWidgetY = 50.0f;
    constexpr float kDefaultWidgetSize = 150.0f;
    constexpr float kDefaultStateX = 2130.0f;
    constexpr float kDefaultStateY = 55.0f;
    constexpr float kDefaultStateSize = 80.0f;

    bool enabled = false;
    bool widgetInvisible = false;
    float widgetX = kDefaultWidgetX;
    float widgetY = kDefaultWidgetY;
    float widgetSize = kDefaultWidgetSize;
    float stateX = kDefaultStateX;
    float stateY = kDefaultStateY;
    float stateSize = kDefaultStateSize;
    int menuStep = 5;

    IContainer* widget = nullptr;
    IContainer* stateOn = nullptr;
    IContainer* stateOff = nullptr;
    std::unordered_map<int, bool> engineByCar;

    std::string ExtraIniPath() { return modData->GetFile("settingsextra.ini"); }

    int ClampStep(int v)
    {
        return (v == 1 || v == 5 || v == 10 || v == 20 || v == 50) ? v : 1;
    }

    int CurrentCar()
    {
        const int player = GetPlayerActor();
        if (ACTOR_DEFINED(player) && IS_CHAR_IN_ANY_CAR(player))
        {
            const int car = ACTOR_USED_CAR(player);
            if (car > 0 && CAR_DEFINED(car)) return car;
        }
        if (g_lastPlayerVehicle > 0 && CAR_DEFINED(g_lastPlayerVehicle)) return g_lastPlayerVehicle;
        return -1;
    }

    bool PlayerInside()
    {
        const int player = GetPlayerActor();
        return ACTOR_DEFINED(player) && IS_CHAR_IN_ANY_CAR(player);
    }

    void DestroyContainer(IContainer*& c)
    {
        if (!c || !menuSZK) { c = nullptr; return; }
        auto* root = menuSZK->GetRootContainer();
        if (root) root->RemoveChild(c, true);
        c = nullptr;
    }

    void DestroyWidgets()
    {
        DestroyContainer(widget);
        DestroyContainer(stateOn);
        DestroyContainer(stateOff);
    }

    void MakeIconContainer(IContainer*& out, const char* tag, float x, float y, float sz,
                           const std::string& imagePath, bool invisible)
    {
        if (!menuSZK) return;
        auto* root = menuSZK->GetRootContainer();
        if (!root) return;
        out = menuSZK->CreateContainer(tag);
        out->localOffset = CVector2D(x, y);
        out->size = CVector2D(sz, sz);
        out->horizontalAlign = HorizontalAlign::Left;
        out->verticalAlign = VerticalAlign::Top;
        out->drawBackground = false;
        out->backgroundColor = CRGBA(0, 0, 0, 0);
        out->clickThroughMode = ClickThroughMode::CantClickThrough;
        out->canBeDragged = WidgetUIGlobals::dragMode;
        // Igual gasolina: some no mapa/radar e nao aceita toque
        out->hideWhenPauseGame = true;
        if (invisible)
        {
            const std::string inv = modData->GetFileFromAssets("extras/widget_invisible.png");
            if (SZKFileExists(inv)) out->SetBackgroundImage(inv);
            else out->backgroundColor = CRGBA(0, 0, 0, 0);
        }
        else if (SZKFileExists(imagePath))
            out->SetBackgroundImage(imagePath);
        root->AddChild(out);
    }

    bool SyncDragFromContainer(IContainer* c, float& x, float& y)
    {
        if (!c || !WidgetUIGlobals::dragMode) return false;
        float nx = c->localOffset.x;
        float ny = c->localOffset.y;
        if ((int)nx != (int)x || (int)ny != (int)y)
        {
            x = nx;
            y = ny;
            return true;
        }
        return false;
    }

    void Recreate()
    {
        if (!menuSZK) return;
        DestroyWidgets();
        if (!enabled) return;

        const std::string normalBg = modData->GetFileFromMenuSZK("assets/widget_background1.png");
        const std::string invisible = modData->GetFileFromAssets("extras/widget_invisible.png");
        const std::string normal = modData->GetFileFromAssets("widgets/widget_engine.png");
        const std::string onPath = modData->GetFileFromAssets("extras/engineon.png");
        const std::string offPath = modData->GetFileFromAssets("extras/engineoff.png");

        // Só o widget da pasta "widgets" fica invisível (alpha 0).
        // Os de "extras" (estado on/off) continuam sempre visíveis.
        const bool useInv = widgetInvisible && SZKFileExists(invisible);
        const std::string bgMain = useInv ? invisible : normalBg;
        const std::string mainImage = useInv ? invisible : normal;
        if (!SZKFileExists(normal)) return;

        // Igual gasolina: so 0918. NAO usa 02D4 (CAR_TURN_OFF_ENGINE),
        // que trava o veiculo e impede de voltar a andar ao religar.
        auto applyEngine = [](int car, bool on) {
            // Ligar so se tiver gasolina (quando sistema de gasolina estiver ativo)
            if (on && !MotorSystem::CanStartEngine(car))
            {
                BottomMessage::SetMessage(GetTranslatedText("t_out_of_fuel"), 2000);
                engineByCar[car] = false;
                SET_CAR_ENGINE_OPERATION(car, false);
                return;
            }
            engineByCar[car] = on;
            SET_CAR_ENGINE_OPERATION(car, on);
        };

        MakeIconContainer(widget, "motor_widget", widgetX, widgetY, widgetSize, mainImage, widgetInvisible);
        if (widget) widget->onClick->Add([applyEngine](){
            if (WidgetUIGlobals::dragMode) return; // arraste: nao liga motor
            const int car = CurrentCar();
            if (!enabled || car <= 0 || !CAR_DEFINED(car) || !PlayerInside()) return;
            const bool next = !engineByCar[car];
            applyEngine(car, next);
        });

        if (SZKFileExists(onPath))
        {
            MakeIconContainer(stateOn, "motor_state_on", stateX, stateY, stateSize, onPath, false);
            if (stateOn) stateOn->onClick->Add([applyEngine](){
                if (WidgetUIGlobals::dragMode) return;
                const int car = CurrentCar();
                if (!enabled || car <= 0 || !CAR_DEFINED(car) || !PlayerInside()) return;
                applyEngine(car, !engineByCar[car]);
            });
        }
        if (SZKFileExists(offPath))
        {
            MakeIconContainer(stateOff, "motor_state_off", stateX, stateY, stateSize, offPath, false);
            if (stateOff) stateOff->onClick->Add([applyEngine](){
                if (WidgetUIGlobals::dragMode) return;
                const int car = CurrentCar();
                if (!enabled || car <= 0 || !CAR_DEFINED(car) || !PlayerInside()) return;
                applyEngine(car, !engineByCar[car]);
            });
        }
    }

    void UpdatePositions()
    {
        // Durante o arraste o menuSZK controla localOffset — nao sobrescrever
        if (widget)
        {
            if (!WidgetUIGlobals::dragMode)
                widget->localOffset = CVector2D(widgetX, widgetY);
            widget->size = CVector2D(widgetSize, widgetSize);
            widget->canBeDragged = WidgetUIGlobals::dragMode;
        }
        if (stateOn)
        {
            if (!WidgetUIGlobals::dragMode)
                stateOn->localOffset = CVector2D(stateX, stateY);
            stateOn->size = CVector2D(stateSize, stateSize);
            stateOn->canBeDragged = WidgetUIGlobals::dragMode;
        }
        if (stateOff)
        {
            if (!WidgetUIGlobals::dragMode)
                stateOff->localOffset = CVector2D(stateX, stateY);
            stateOff->size = CVector2D(stateSize, stateSize);
            stateOff->canBeDragged = WidgetUIGlobals::dragMode;
        }
    }

    void UpdateVisibility()
    {
        const int car = CurrentCar();
        // Em modo arraste mostra sempre (para poder mover o icone)
        const bool show = enabled && (WidgetUIGlobals::dragMode || (PlayerInside() && car > 0 && CAR_DEFINED(car)));
        const bool engineOn = (show && car > 0 && CAR_DEFINED(car)) ? engineByCar[car] : false;
        if (widget) widget->isVisible = show;
        // Em dragMode mostra o icone de estado ativo (ou ambos se quiser posicionar)
        if (WidgetUIGlobals::dragMode)
        {
            if (stateOn) stateOn->isVisible = show;
            if (stateOff) stateOff->isVisible = false; // evita dois no mesmo lugar
        }
        else
        {
            if (stateOn) stateOn->isVisible = show && engineOn;
            if (stateOff) stateOff->isVisible = show && !engineOn;
        }
    }

    void StepApply(int* value, int* last)
    {
        const int step = WidgetUIGlobals::ClampStep(WidgetUIGlobals::menuStep);
        const int cur = *value;
        if (cur == *last + 1) *value = *last + step;
        else if (cur == *last - 1) *value = *last - step;
        *last = *value;
    }
}

void MotorSystem::LoadSettings()
{
    IniReaderWriter ini;
    const auto path = ExtraIniPath();
    if (std::filesystem::exists(path)) ini.LoadFromFile(path);
    enabled = ini.GetInt("motor", "enabled", 0) != 0;
    widgetInvisible = ini.GetInt("motor", "widget invisible", 0) != 0;
    widgetX = (float)ini.GetDouble("motor", "widget_x", kDefaultWidgetX);
    widgetY = (float)ini.GetDouble("motor", "widget_y", kDefaultWidgetY);
    widgetSize = std::clamp((float)ini.GetDouble("motor", "widget_size", kDefaultWidgetSize), 40.0f, 400.0f);
    stateX = (float)ini.GetDouble("motor", "state_x", kDefaultStateX);
    stateY = (float)ini.GetDouble("motor", "state_y", kDefaultStateY);
    stateSize = std::clamp((float)ini.GetDouble("motor", "state_size", kDefaultStateSize), 20.0f, 400.0f);
    menuStep = ClampStep(ini.GetInt("motor", "menu_step", 5));
}

void MotorSystem::SaveSettings()
{
    IniReaderWriter ini;
    const auto path = ExtraIniPath();
    if (std::filesystem::exists(path)) ini.LoadFromFile(path);
    ini.SetInt("motor", "enabled", enabled ? 1 : 0);
    ini.SetInt("motor", "widget invisible", widgetInvisible ? 1 : 0);
    ini.SetInt("motor", "widget_x", (int)widgetX);
    ini.SetInt("motor", "widget_y", (int)widgetY);
    ini.SetInt("motor", "widget_size", (int)widgetSize);
    ini.SetInt("motor", "state_x", (int)stateX);
    ini.SetInt("motor", "state_y", (int)stateY);
    ini.SetInt("motor", "state_size", (int)stateSize);
    ini.SetInt("motor", "menu_step", WidgetUIGlobals::menuStep);
    ini.SetInt("widget_ui", "drag_mode", WidgetUIGlobals::dragMode ? 1 : 0);
    ini.SaveToFile(path);
}

void MotorSystem::Initialize() { LoadSettings(); }

void MotorSystem::OnPlayerReady()
{
    LoadSettings();
    SaveSettings();
    Recreate();
}

void MotorSystem::OnVehicleRemoved(int ref)
{
    // Nao apaga o estado do motor: se o carro voltar com o mesmo handle
    // (sair/entrar), continua desligado ate o jogador ligar de novo.
    (void)ref;
}

void MotorSystem::ForceEngineOff(int carRef)
{
    if (carRef <= 0) return;
    engineByCar[carRef] = false;
    if (CAR_DEFINED(carRef))
        SET_CAR_ENGINE_OPERATION(carRef, false);
}

bool MotorSystem::CanStartEngine(int carRef)
{
    if (carRef <= 0 || !CAR_DEFINED(carRef)) return false;
    // Gasolina terrestre desligada: sempre pode ligar
    if (!GasolineSystem::IsEnabled()) return true;
    // Precisa ter combustivel no tanque
    return GasolineSystem::GetFuelPercent(carRef) > 0.001f;
}

void MotorSystem::Update(float)
{
    bool changed = false;
    changed |= SyncDragFromContainer(widget, widgetX, widgetY);
    changed |= SyncDragFromContainer(stateOn, stateX, stateY);
    // stateOff shares state pos with stateOn
    if (stateOff && WidgetUIGlobals::dragMode)
    {
        float nx = stateOff->localOffset.x, ny = stateOff->localOffset.y;
        if ((int)nx != (int)stateX || (int)ny != (int)stateY) { stateX = nx; stateY = ny; changed = true; }
    }
    if (changed) MotorSystem::SaveSettings();
    if (widget) widget->canBeDragged = WidgetUIGlobals::dragMode;
    if (stateOn) stateOn->canBeDragged = WidgetUIGlobals::dragMode;
    if (stateOff) stateOff->canBeDragged = WidgetUIGlobals::dragMode;

    if (!menuSZK) return;
    if (!enabled) { if (widget || stateOn || stateOff) DestroyWidgets(); return; }
    const int car = CurrentCar();
    if (car > 0 && CAR_DEFINED(car))
    {
        // Sem combustivel: forca OFF (igual botao desligar motor) e nao deixa ligar
        if (!CanStartEngine(car))
            engineByCar[car] = false;
        else if (engineByCar.find(car) == engineByCar.end())
            engineByCar[car] = true; // primeira vez com combustivel: assume ligado

        // Dentro do carro: forca o estado todo frame.
        // O GTA tenta ligar o motor ao entrar; se o jogador desligou (ou sem gasolina), mantemos OFF.
        if (PlayerInside())
        {
            bool guardWant = false;
            if (Partners::EngineGuardHolding(car, guardWant)) engineByCar[car] = guardWant;   // V221: "motorista nao mexer no motor" segurando: nao briga com ele
            else SET_CAR_ENGINE_OPERATION(car, engineByCar[car]);
        }
    }
    if (!widget || !stateOn || !stateOff)
    {
        // Antes: recriava (destroi+cria containers e checa PNGs) TODO frame quando faltava
        // algum PNG (engineon/engineoff/widget_engine). Agora no maximo a cada 3s.
        static unsigned long long s_lastTry = 0;
        if (SZKThrottle(s_lastTry, 3000ULL)) Recreate();
    }
    UpdatePositions();
    UpdateVisibility();
}

void MotorSystem::OpenMenu()
{
    LoadSettings();
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_motor_title"));

    auto en = window->AddOptions(GetTranslatedText("t_motor_enable"));
    en->AddOption(GetTranslatedText("t_off"), 0); en->AddOption(GetTranslatedText("t_on"), 1); en->SetOptionIndex(enabled ? 1 : 0);
    en->onOptionChange->Add([en](){ enabled = en->GetCurrentOptionValue() == 1; SaveSettings(); Recreate(); });

    auto inv = window->AddOptions(GetTranslatedText("t_motor_widget_invisible"));
    inv->AddOption(GetTranslatedText("t_off"), 0); inv->AddOption(GetTranslatedText("t_on"), 1); inv->SetOptionIndex(widgetInvisible ? 1 : 0);
    inv->onOptionChange->Add([inv](){ widgetInvisible = inv->GetCurrentOptionValue() == 1; SaveSettings(); Recreate(); });

    static int wx, wy, ws, swx, swy, sws;
    wx=(int)widgetX; wy=(int)widgetY; ws=(int)widgetSize; swx=wx; swy=wy; sws=ws;
    auto ix=window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_x"), &wx, -2000, 4000); ix->addBy=1; ix->onOptionChange->Add([](){ StepApply(&wx,&swx); widgetX=(float)wx; Recreate(); });
    auto iy=window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_y"), &wy, -2000, 4000); iy->addBy=1; iy->onOptionChange->Add([](){ StepApply(&wy,&swy); widgetY=(float)wy; Recreate(); });
    auto is=window->AddIntRange(GetTranslatedText("t_vehicle_widgets_size"), &ws, 40, 400); is->addBy=1; is->onOptionChange->Add([](){ StepApply(&ws,&sws); widgetSize=(float)std::clamp(ws,40,400); Recreate(); });

    static int sx, sy, ss, lsx, lsy, lss;
    sx=(int)stateX; sy=(int)stateY; ss=(int)stateSize; lsx=sx; lsy=sy; lss=ss;
    auto ix2=window->AddIntRange(GetTranslatedText("t_vehicle_widgets_state_x"), &sx, -2000, 4000); ix2->addBy=1; ix2->onOptionChange->Add([](){ StepApply(&sx,&lsx); stateX=(float)sx; Recreate(); });
    auto iy2=window->AddIntRange(GetTranslatedText("t_vehicle_widgets_state_y"), &sy, -2000, 4000); iy2->addBy=1; iy2->onOptionChange->Add([](){ StepApply(&sy,&lsy); stateY=(float)sy; Recreate(); });
    auto is2=window->AddIntRange(GetTranslatedText("t_vehicle_widgets_state_size"), &ss, 20, 400); is2->addBy=1; is2->onOptionChange->Add([](){ StepApply(&ss,&lss); stateSize=(float)std::clamp(ss,20,400); Recreate(); });

    {
        static int drag = 0; drag = WidgetUIGlobals::dragMode ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_widget_drag_move"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(drag);
        opt->onOptionChange->Add([opt](){
            WidgetUIGlobals::dragMode = opt->GetCurrentOptionValue() == 1;
            SaveSettings();
        });
    }
    static int stepIdx=0; const int vals[6]={1,5,10,20,50,100};
    WidgetUIGlobals::menuStep = WidgetUIGlobals::ClampStep(WidgetUIGlobals::menuStep);
    menuStep = WidgetUIGlobals::menuStep;
    stepIdx=0; for(int i=0;i<6;i++) if(vals[i]==WidgetUIGlobals::menuStep) stepIdx=i;
    auto step=window->AddOptions(GetTranslatedText("t_vehicle_widgets_step"));
    step->AddOption("1",0); step->AddOption("5",1); step->AddOption("10",2); step->AddOption("20",3); step->AddOption("50",4); step->AddOption("100",5);
    step->SetOptionIndex(stepIdx);
    step->onOptionChange->Add([step](){ const int vals2[6]={1,5,10,20,50,100}; int v=step->GetCurrentOptionValue(); if(v>=0&&v<6){ WidgetUIGlobals::menuStep=vals2[v]; menuStep=vals2[v]; } SaveSettings(); });

    auto back=window->AddButton("~y~"+GetTranslatedText("close")); back->onClick->Add([window](){ SaveSettings(); Recreate(); window->Close(); TestWindow::OpenWidgetsMenu(); });
}

// Mover ICONE de estado do motor, NAO o widget
void MotorSystem::GroupGetPos(float& x, float& y) { x = stateX; y = stateY; }
void MotorSystem::GroupSetPos(float x, float y) { stateX = x; stateY = y; Recreate(); SaveSettings(); }
void MotorSystem::GroupSetSize(float s) { stateSize = s; if (stateSize < 20) stateSize = 20; if (stateSize > 400) stateSize = 400; Recreate(); SaveSettings(); }
void MotorSystem::GroupRecreate() { Recreate(); }

