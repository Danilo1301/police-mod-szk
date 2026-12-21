#include "ExtraFunc1System.h"
#include "FileCache.h"
#include "WidgetUIGlobals.h"
#include "TestWindow.h"
#include "ModData.h"
#include "CleoFunctions.h"
#include "Vehicles.h"
#include "Peds.h"
#include "IMultiRemap.h"
#include "IniReaderWriter.hpp"
#include "Logger.h"
#include "BottomMessage.h"
#include <filesystem>
#include <sstream>
#include <vector>
#include <algorithm>
#include <unordered_map>

// Interface do mod MultiRemap (carregada em main.cpp)
extern IMultiRemap* multiRemap;

static bool s_enabled = false;
static bool s_widgetInvisible = false;
static const char* kInvisibleWidgetAsset = "extras/widget_invisible.png";
static float s_widgetX = 790.0f;
static float s_widgetY = 50.0f;
static float s_widgetSize = 150.0f;
static int s_menuStep = 1;
static std::vector<int> s_vehicleIds;
static IContainer* s_widget = nullptr;
static float s_createdSize = -1.0f;
static std::unordered_map<int, int> s_paintByCar;

static std::string ExtraIniPath()
{
    return modData->GetFile("settingsextra.ini");
}

static void ParseIds(const std::string& s)
{
    s_vehicleIds.clear();
    std::string cur;
    for (char c : s)
    {
        if (c == ',' || c == ' ' || c == ';')
        {
            if (!cur.empty())
            {
                try { s_vehicleIds.push_back(std::stoi(cur)); } catch (...) {}
                cur.clear();
            }
        }
        else cur.push_back(c);
    }
    if (!cur.empty())
    {
        try { s_vehicleIds.push_back(std::stoi(cur)); } catch (...) {}
    }
    // Qualquer 0 significa "todos". O filtro de IDs pertence somente ao ExtraF1.
    if (std::find(s_vehicleIds.begin(), s_vehicleIds.end(), 0) != s_vehicleIds.end())
        s_vehicleIds.clear();
}

static std::string IdsToString()
{
    if (s_vehicleIds.empty()) return "0";
    std::ostringstream oss;
    for (size_t i = 0; i < s_vehicleIds.size(); i++)
    {
        if (i) oss << ", ";
        oss << s_vehicleIds[i];
    }
    return oss.str();
}

static bool VehicleAllowed(int modelId)
{
    if (s_vehicleIds.empty()) return true;
    return std::find(s_vehicleIds.begin(), s_vehicleIds.end(), modelId) != s_vehicleIds.end();
}

static int ResolveTargetCar()
{
    int player = GetPlayerActor();
    if (ACTOR_DEFINED(player) && IS_CHAR_IN_ANY_CAR(player))
    {
        int car = ACTOR_USED_CAR(player);
        if (car > 0 && CAR_DEFINED(car))
            return car;
    }
    if (g_lastPlayerVehicle > 0 && CAR_DEFINED(g_lastPlayerVehicle))
        return g_lastPlayerVehicle;
    return -1;
}

void ExtraFunc1System::LoadSettings()
{
    auto path = ExtraIniPath();
    IniReaderWriter ini;
    if (std::filesystem::exists(path) && ini.LoadFromFile(path))
    {
        s_enabled = ini.GetInt("extrafuncoes1", "enabled", 0) != 0;
        s_widgetInvisible = ini.GetInt("extrafuncoes1", "widget invisible", 0) != 0;
        s_widgetX = (float)ini.GetDouble("extrafuncoes1", "widget_x", 790.0);
        s_widgetY = (float)ini.GetDouble("extrafuncoes1", "widget_y", 50.0);
        s_widgetSize = (float)ini.GetDouble("extrafuncoes1", "widget_size", 150.0);
        if (s_widgetSize < 40.0f) s_widgetSize = 40.0f;
        if (s_widgetSize > 400.0f) s_widgetSize = 400.0f;
        s_menuStep = ini.GetInt("extrafuncoes1", "menu_step", 1);
        EXTRAF1_VEHICLE_DISTANCE = (float)ini.GetDouble("extrafuncoes1", "vehicle_distance", 5.0);
        if (EXTRAF1_VEHICLE_DISTANCE < 0.0f) EXTRAF1_VEHICLE_DISTANCE = 0.0f;
        if (EXTRAF1_VEHICLE_DISTANCE > 1000.0f) EXTRAF1_VEHICLE_DISTANCE = 1000.0f;
        if (s_menuStep != 1 && s_menuStep != 5 && s_menuStep != 10 && s_menuStep != 20 && s_menuStep != 50)
            s_menuStep = 1;
        ParseIds(ini.Get("extrafuncoes1", "IDs", "0"));
    }
    else
    {
        s_enabled = false;
        s_widgetInvisible = false;
        s_widgetX = 790.0f;
        s_widgetY = 50.0f;
        s_widgetSize = 150.0f;
        s_menuStep = 1;
        EXTRAF1_VEHICLE_DISTANCE = 5.0f;
        s_vehicleIds.clear();
    }
}

void ExtraFunc1System::SaveSettings()
{
    auto path = ExtraIniPath();
    IniReaderWriter ini;
    if (std::filesystem::exists(path))
        ini.LoadFromFile(path);
    ini.SetInt("extrafuncoes1", "enabled", s_enabled ? 1 : 0);
    ini.SetInt("extrafuncoes1", "widget invisible", s_widgetInvisible ? 1 : 0);
    ini.Set("extrafuncoes1", "widget_x", std::to_string((int)s_widgetX));
    ini.Set("extrafuncoes1", "widget_y", std::to_string((int)s_widgetY));
    ini.Set("extrafuncoes1", "widget_size", std::to_string((int)s_widgetSize));
    ini.SetInt("extrafuncoes1", "menu_step", s_menuStep);
    ini.SetDouble("extrafuncoes1", "vehicle_distance", EXTRAF1_VEHICLE_DISTANCE);
    ini.Set("extrafuncoes1", "IDs", IdsToString());
    ini.SaveToFile(path);
}

static void CycleRemap()
{
    if (!s_enabled) return;

    if (!multiRemap)
        return;

    int carRef = ResolveTargetCar();
    if (carRef <= 0) return;

    auto* veh = Vehicles::GetVehicle(carRef);
    int modelId = veh ? veh->GetModelId() : GET_CAR_MODEL(carRef);
    if (!VehicleAllowed(modelId)) return;

    std::vector<std::string> remaps = multiRemap->GetModelInfoRemaps(modelId);
    if (remaps.empty())
    {
        return;
    }

    // indice atual pelo nome do remap no veiculo
    int cur = 0;
    std::string current = multiRemap->GetVehicleRemap(carRef);
    for (size_t i = 0; i < remaps.size(); i++)
    {
        if (remaps[i] == current)
        {
            cur = (int)i;
            break;
        }
    }

    // fallback: mapa interno se GetVehicleRemap vier vazio
    auto it = s_paintByCar.find(carRef);
    if (current.empty() && it != s_paintByCar.end())
        cur = it->second % (int)remaps.size();

    int next = (cur + 1) % (int)remaps.size();
    s_paintByCar[carRef] = next;

    multiRemap->SetVehicleRemap(carRef, remaps[next]);
}

static void DestroyWidget()
{
    if (s_widget && menuSZK)
    {
        auto* root = menuSZK->GetRootContainer();
        if (root) root->RemoveChild(s_widget, true);
        s_widget = nullptr;
    }
    s_createdSize = -1.0f;
}

void ExtraFunc1System::RecreateWidget()
{
    if (!menuSZK) return;
    DestroyWidget();
    if (!s_enabled) return;

    const std::string normalPath = modData->GetFile("assets/widgets/widget_extraf1.png");
    const std::string invisiblePath = modData->GetFileFromAssets(kInvisibleWidgetAsset);
    if (!SZKFileExists(normalPath))
        return;

    // Invisível = alpha 0 efetivo: textura transparente no fundo E no ícone.
    // Mantém tamanho/hitbox para o clique continuar funcionando.
    // Se o PNG invisível não existir, cai no widget normal (não some o clique).
    const bool useInv = s_widgetInvisible && SZKFileExists(invisiblePath);
    const std::string bg = useInv ? invisiblePath : modData->GetFileFromMenuSZK("assets/widget_background1.png");
    const std::string path = useInv ? invisiblePath : normalPath;
    {
        auto* root = menuSZK->GetRootContainer();
        s_widget = menuSZK->CreateContainer("extraf1_widget");
        s_widget->localOffset = CVector2D(s_widgetX, s_widgetY);
        s_widget->size = CVector2D(s_widgetSize, s_widgetSize);
        s_widget->horizontalAlign = HorizontalAlign::Left;
        s_widget->verticalAlign = VerticalAlign::Top;
        // Igual aos outros widgets (MakeDragIcon): sem fundo solido, so a imagem.
        // Antes: fundo branco 255,255,255 aparecia atras do PNG/transparencia.
        s_widget->drawBackground = false;
        s_widget->backgroundColor = CRGBA(0, 0, 0, 0);
        s_widget->canBeDragged = WidgetUIGlobals::dragMode;
        s_widget->hideWhenPauseGame = true;
        if (std::filesystem::exists(path)) s_widget->SetBackgroundImage(path);
        if (root) root->AddChild(s_widget);
    }
    if (s_widget)
    {
        s_widget->onClick->Add([]() {
            if (WidgetUIGlobals::dragMode) return;
            if (!s_enabled) return;
            CycleRemap();
        });
        s_widget->isVisible = true;
        s_createdSize = s_widgetSize;
    }
}

void ExtraFunc1System::Initialize()
{
    LoadSettings();
}

void ExtraFunc1System::OnPlayerReady()
{
    LoadSettings();
    SaveSettings();
    RecreateWidget();
}

void ExtraFunc1System::Update(float)
{
    if (s_widget && WidgetUIGlobals::dragMode) {
        float nx = s_widget->localOffset.x, ny = s_widget->localOffset.y;
        if ((int)nx != (int)s_widgetX || (int)ny != (int)s_widgetY) {
            s_widgetX = nx; s_widgetY = ny; SaveSettings();
        }
        s_widget->canBeDragged = true;
    } else if (s_widget) {
        s_widget->canBeDragged = false;
        s_widget->localOffset = CVector2D(s_widgetX, s_widgetY);
    }

    if (!s_enabled)
    {
        if (s_widget) DestroyWidget();
        return;
    }

    if (!s_widget)
    {
        static unsigned long long s_lastTry = 0;
        if (SZKThrottle(s_lastTry, 3000ULL)) RecreateWidget();
    }
    else if ((int)s_createdSize != (int)s_widgetSize)
        RecreateWidget();

    if (!s_widget) return;

    int target = ResolveTargetCar();
    bool nearVehicle = false;
    if (target > 0 && CAR_DEFINED(target))
        nearVehicle = DistanceFromVehicle(target, *g_playerPosition) <= EXTRAF1_VEHICLE_DISTANCE;
    int modelId = 0;
    if (target > 0 && CAR_DEFINED(target))
    {
        auto* veh = Vehicles::GetVehicle(target);
        modelId = veh ? veh->GetModelId() : GET_CAR_MODEL(target);
    }
    // IDs filtra exclusivamente o ExtraF1/Multi Remap.
    bool shouldShow = (target > 0) && nearVehicle && VehicleAllowed(modelId);
    s_widget->isVisible = shouldShow;
}

void ExtraFunc1System::OpenConfigMenu()
{
    LoadSettings();
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_widget_extraf1"));


    auto stepApply = [](int* value, int* last) {
        int step = s_menuStep;
        if (step != 1 && step != 5 && step != 10 && step != 20 && step != 50 && step != 100) step = WidgetUIGlobals::menuStep;
        int cur = *value;
        if (cur == *last + 1) *value = *last + step;
        else if (cur == *last - 1) *value = *last - step;
        *last = *value;
    };

    {
        static int en = 0;
        en = s_enabled ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_extraf1_enable"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(en);
        opt->onOptionChange->Add([opt]() {
            s_enabled = (opt->GetCurrentOptionValue() == 1);
            ExtraFunc1System::SaveSettings();
            ExtraFunc1System::RecreateWidget();
        });
    }

    {
        static int inv = 0;
        inv = s_widgetInvisible ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_extraf1_widget_invisible"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(inv);
        opt->onOptionChange->Add([opt]() {
            s_widgetInvisible = (opt->GetCurrentOptionValue() == 1);
            ExtraFunc1System::SaveSettings();
            ExtraFunc1System::RecreateWidget();
        });
    }

    {
        static int x, y, sz, lx, ly, lsz;
        x = (int)s_widgetX; y = (int)s_widgetY; sz = (int)s_widgetSize;
        lx = x; ly = y; lsz = sz;

        auto ix = window->AddIntRange("X", &x, -2000, 4000);
        ix->addBy = 1;
        ix->onOptionChange->Add([stepApply]() {
            stepApply(&x, &lx);
            s_widgetX = (float)x;
            ExtraFunc1System::RecreateWidget();
        });

        auto iy = window->AddIntRange("Y", &y, -2000, 4000);
        iy->addBy = 1;
        iy->onOptionChange->Add([stepApply]() {
            stepApply(&y, &ly);
            s_widgetY = (float)y;
            ExtraFunc1System::RecreateWidget();
        });

        auto isz = window->AddIntRange(GetTranslatedText("t_seatbelt_widget_size"), &sz, 40, 400);
        isz->addBy = 1;
        isz->onOptionChange->Add([stepApply]() {
            stepApply(&sz, &lsz);
            if (sz < 40) sz = 40;
            if (sz > 400) sz = 400;
            s_widgetSize = (float)sz;
            ExtraFunc1System::RecreateWidget();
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
        opt->onOptionChange->Add([opt]() {
            int v = opt->GetCurrentOptionValue();
            int vals2[6] = {1, 5, 10, 20, 50, 100};
            if (v >= 0 && v < 6) { s_menuStep = vals2[v]; WidgetUIGlobals::menuStep = vals2[v]; }
        });
    }

    {
        static int dist = 5, lastDist = 5;
        dist = (int)EXTRAF1_VEHICLE_DISTANCE; lastDist = dist;
        auto item = window->AddIntRange(GetTranslatedText("t_extraf1_vehicle_distance"), &dist, 0, 1000);
        item->addBy = 1;
        item->onOptionChange->Add([&]() {
            stepApply(&dist, &lastDist);
            if (dist < 0) dist = 0;
            if (dist > 1000) dist = 1000;
            EXTRAF1_VEHICLE_DISTANCE = (float)dist;
            ExtraFunc1System::SaveSettings();
        });
    }

    {
        auto back = window->AddButton("~y~" + GetTranslatedText("close"));
        back->onClick->Add([window]() {
            ExtraFunc1System::SaveSettings();
            ExtraFunc1System::RecreateWidget();
            window->Close();
            TestWindow::OpenWidgetsMenu();
        });
    }
}

void ExtraFunc1System::GroupGetPos(float& x, float& y) { x = s_widgetX; y = s_widgetY; }
void ExtraFunc1System::GroupSetPos(float x, float y) { s_widgetX = x; s_widgetY = y; ExtraFunc1System::RecreateWidget(); SaveSettings(); }
void ExtraFunc1System::GroupSetSize(float s) {
    s_widgetSize = s;
    if (s_widgetSize < 40.f) s_widgetSize = 40.f;
    if (s_widgetSize > 400.f) s_widgetSize = 400.f;
    ExtraFunc1System::RecreateWidget(); SaveSettings();
}
