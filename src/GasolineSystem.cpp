#include "GasolineSystem.h"
#include "FuelAttendant.h"
#include "FileCache.h"
#include "MotorSystem.h"
#include "IniReaderWriter.hpp"
#include "CleoFunctions.h"
#include "Vehicles.h"
#include "BottomMessage.h"
#include "Checkpoint.h"
#include "ModData.h"
#include "AudioCollection.h"
#include "MapIcons.h"
#include <algorithm>
#include <filesystem>
#include <cmath>
#include <random>
#include <chrono>

bool GasolineSystem::s_enabled = false;
bool GasolineSystem::s_initialized = false;
bool GasolineSystem::s_uiCreated = false;

float GasolineSystem::s_barPosX = 16.0f;
float GasolineSystem::s_fillPosX = 16.0f;
float GasolineSystem::s_barPosY = 210.0f;
float GasolineSystem::s_fillPosY = 210.0f;
float GasolineSystem::s_barWidth = 220.0f;
float GasolineSystem::s_barHeight = 28.0f;
float GasolineSystem::s_iconPosX = 16.0f;
float GasolineSystem::s_iconPosY = 180.0f;
float GasolineSystem::s_iconSize = 32.0f;
float GasolineSystem::s_iconScaleX = 1.0f;
float GasolineSystem::s_iconScaleY = 1.0f;
float GasolineSystem::s_reservePosX = 16.0f;
float GasolineSystem::s_reservePosY = 145.0f;
float GasolineSystem::s_reserveScaleX = 1.0f;
float GasolineSystem::s_reserveScaleY = 1.0f;
float GasolineSystem::s_reserveHeliPosX = 16.0f;
float GasolineSystem::s_reserveHeliPosY = 145.0f;
float GasolineSystem::s_reserveHeliScaleX = 1.0f;
float GasolineSystem::s_reserveHeliScaleY = 1.0f;
float GasolineSystem::s_fillScaleX = 1.0f;
float GasolineSystem::s_fillScaleY = 1.0f;
float GasolineSystem::s_bgScaleX = 1.0f;
float GasolineSystem::s_bgScaleY = 1.0f;
bool  GasolineSystem::s_useCustomColor = false;
int   GasolineSystem::s_customR = 255;
int   GasolineSystem::s_customG = 220;
int   GasolineSystem::s_customB = 0;
int   GasolineSystem::s_menuStep = 1;
bool  GasolineSystem::s_creditosEnabled = false;
float GasolineSystem::s_creditosPosX = 100.0f;
float GasolineSystem::s_creditosPosY = 100.0f;
float GasolineSystem::s_creditosSize = 128.0f;
int   GasolineSystem::s_creditosMenuStep = 1;
void* GasolineSystem::s_creditosTexture = nullptr;
IContainer* GasolineSystem::s_creditosHud = nullptr;
float GasolineSystem::s_litersPer1000m = 8.0f;
float GasolineSystem::s_tankCapacity = 60.0f;
float GasolineSystem::s_secondsPer10Liters = 3.0f;
float GasolineSystem::s_idleLitersPerMin = 0.5f;
bool GasolineSystem::s_showRefuelMarker = true;
bool GasolineSystem::s_showBorder = true;
bool GasolineSystem::s_showIcon = true;
bool GasolineSystem::s_showWorldBlip = false;

void* GasolineSystem::s_barTexture = nullptr;
void* GasolineSystem::s_fillTexture = nullptr;
void* GasolineSystem::s_iconTexture = nullptr;
void* GasolineSystem::s_mapIconTexture = nullptr;
void* GasolineSystem::s_reserveIconTexture = nullptr;

IContainer* GasolineSystem::s_barBg = nullptr;
IContainer* GasolineSystem::s_barFill = nullptr;
IContainer* GasolineSystem::s_barMask = nullptr;
IContainer* GasolineSystem::s_iconHud = nullptr;
IContainer* GasolineSystem::s_reserveIconHud = nullptr;
bool GasolineSystem::s_reserveIconTestMode = false;
std::map<int, bool> GasolineSystem::s_lowFuelWarned;
std::map<int, bool> GasolineSystem::s_aircraftReserveSoundWarned;

std::vector<GasStation*> GasolineSystem::s_stations;
std::map<int, float> GasolineSystem::s_fuel;
std::map<int, float> GasolineSystem::s_aircraftFuel;
int GasolineSystem::s_refuelTargetVehicle = 0;
CVector GasolineSystem::s_lastPlayerPos = CVector(0,0,0);
bool GasolineSystem::s_hasLastPos = false;

bool GasolineSystem::s_refuelMenuOpen = false;
bool GasolineSystem::s_isRefueling = false;
bool GasolineSystem::s_refuelDismissed = false;
bool GasolineSystem::s_forceRefuel = false;
bool GasolineSystem::s_wasAtPump = false;
IWindow* GasolineSystem::s_refuelWindow = nullptr;
IWidget* GasolineSystem::s_refuelWidget = nullptr;
int GasolineSystem::s_refuelWidgetVehicle = 0;

float GasolineSystem::s_hudPct = 0.0f;
bool GasolineSystem::s_hudShow = false;
long long GasolineSystem::s_hudTickMs = 0;
long long GasolineSystem::s_extHudUntilMs = 0;

static long long GasNowMs()
{
    return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool GasolineSystem::IsExternalHud()
{
    return s_extHudUntilMs != 0 && GasNowMs() < s_extHudUntilMs;
}

void GasolineSystem::SetExternalHud(bool external)
{
    // batimento: o outro mod chama todo quadro; se ele parar (mod removido/desligado), o HUD do mod Policia volta sozinho
    s_extHudUntilMs = external ? (GasNowMs() + 2000) : 0;
}

bool GasolineSystem::GetHudFuelInfo(float& outPercent)
{
    outPercent = s_hudPct;
    if (!s_hudShow) return false;
    if (GasNowMs() - s_hudTickMs > 600) return false;   // UpdateBarUI parou de rodar (dado velho): nao mostra
    return true;
}

bool GasolineSystem::IsEnabled() { return s_enabled; }

void GasolineSystem::SyncConfigFromGlobals()
{
    s_enabled = GASOLINE_ENABLED;
    s_showRefuelMarker = GASOLINE_SHOW_REFUEL_MARKER;
    s_showBorder = true; // borda sempre ativa (sem toggle)
    s_showIcon = GASOLINE_SHOW_ICON;
    s_showWorldBlip = GASOLINE_SHOW_WORLD_BLIP;
    s_barPosX = GASOLINE_BAR_POS_X;
    s_barPosY = GASOLINE_BAR_POS_Y;
    s_fillPosX = GASOLINE_FILL_POS_X;
    s_fillPosY = GASOLINE_FILL_POS_Y;
    s_menuStep = GASOLINE_MENU_STEP;
    if (s_menuStep != 1 && s_menuStep != 5 && s_menuStep != 10 && s_menuStep != 20 && s_menuStep != 50) s_menuStep = 1;
    s_creditosEnabled = CREDITOS_ENABLED;
    s_creditosPosX = CREDITOS_POS_X;
    s_creditosPosY = CREDITOS_POS_Y;
    s_creditosSize = CREDITOS_SIZE;
    s_creditosMenuStep = CREDITOS_MENU_STEP;
    if (s_creditosMenuStep != 1 && s_creditosMenuStep != 5 && s_creditosMenuStep != 10 && s_creditosMenuStep != 20 && s_creditosMenuStep != 50) s_creditosMenuStep = 1;
    s_barWidth = GASOLINE_BAR_WIDTH;
    s_barHeight = GASOLINE_BAR_HEIGHT;
    s_fillScaleX = GASOLINE_FILL_SCALE_X;
    s_fillScaleY = GASOLINE_FILL_SCALE_Y;
    s_bgScaleX = GASOLINE_BG_SCALE_X;
    s_bgScaleY = GASOLINE_BG_SCALE_Y;
    s_iconPosX = GASOLINE_ICON_POS_X;
    s_iconPosY = GASOLINE_ICON_POS_Y;
    s_iconSize = GASOLINE_ICON_SIZE;
    s_iconScaleX = GASOLINE_ICON_SCALE_X;
    s_iconScaleY = GASOLINE_ICON_SCALE_Y;
    s_reservePosX = GASOLINE_RESERVE_ICON_POS_X;
    s_reservePosY = GASOLINE_RESERVE_ICON_POS_Y;
    s_reserveScaleX = GASOLINE_RESERVE_ICON_SCALE_X;
    s_reserveScaleY = GASOLINE_RESERVE_ICON_SCALE_Y;
    s_reserveHeliPosX = GASOLINE_HELI_RESERVE_ICON_POS_X;
    s_reserveHeliPosY = GASOLINE_HELI_RESERVE_ICON_POS_Y;
    s_reserveHeliScaleX = GASOLINE_HELI_RESERVE_ICON_SCALE_X;
    s_reserveHeliScaleY = GASOLINE_HELI_RESERVE_ICON_SCALE_Y;
    s_useCustomColor = GASOLINE_USE_CUSTOM_COLOR;
    s_customR = GASOLINE_CUSTOM_R;
    s_customG = GASOLINE_CUSTOM_G;
    s_customB = GASOLINE_CUSTOM_B;
    s_litersPer1000m = GASOLINE_LITERS_PER_1000M;
    s_tankCapacity = GASOLINE_TANK_CAPACITY;
    s_secondsPer10Liters = GASOLINE_SECONDS_PER_10_LITERS;
    s_idleLitersPerMin = GASOLINE_IDLE_LITERS_PER_MIN;
}

void GasolineSystem::LoadConfig()
{
    SyncConfigFromGlobals();
    fileLog->Log(s_enabled ? "GasolineSystem: ENABLED" : "GasolineSystem: DISABLED");
}

void GasolineSystem::RebuildPoints(GasStation* st)
{
    if (!st) return;

    for (auto& p : st->points)
        if (p.checkpoint) { Checkpoints::DestroyCheckpoint(p.checkpoint); p.checkpoint = nullptr; }
    st->points.clear();

    auto isZero = [](const CVector& v) { return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f; };

    for (int i = 0; i < 4; ++i)
    {
        if (isZero(st->refuelPos[i])) continue;
        RefuelPoint rp;
        rp.position = st->refuelPos[i];
        rp.baseRadius = 4.5f;
        st->points.push_back(rp);
    }

    // Sem ponto de abastecimento: usa o blip do posto (como antes)
    if (st->points.empty() && !isZero(st->basePosition))
    {
        RefuelPoint rp;
        rp.position = st->basePosition;
        rp.baseRadius = 5.0f;
        st->points.push_back(rp);
    }

    for (auto& p : st->points)
    {
        p.radius = ScaledCircleRadius(p.baseRadius, GAS_CIRCLE_SCALE);
        p.checkpoint = Checkpoints::CreateCheckpoint(p.position);
        if (p.checkpoint)
        {
            p.checkpoint->radius = p.radius;
            p.checkpoint->hidden = (GAS_HIDE_CIRCLE != 0) || !GASOLINE_SHOW_REFUEL_MARKER;
        }
    }
}

void GasolineSystem::ApplyCircleSettings()
{
    const bool hide = (GAS_HIDE_CIRCLE != 0) || !GASOLINE_SHOW_REFUEL_MARKER;
    for (auto st : s_stations)
    {
        if (!st) continue;
        for (auto& p : st->points)
        {
            p.radius = ScaledCircleRadius(p.baseRadius, GAS_CIRCLE_SCALE);
            if (p.checkpoint)
            {
                p.checkpoint->radius = p.radius;
                p.checkpoint->hidden = hide;
            }
        }
    }
}

void GasolineSystem::LoadStations()
{
    for (auto st : s_stations)
    {
        if (!st) continue;
        for (auto& p : st->points)
            if (p.checkpoint) { Checkpoints::DestroyCheckpoint(p.checkpoint); p.checkpoint = nullptr; }
        delete st;
    }
    s_stations.clear();

    std::string folder = modData->GetFile("data/gas_stations");
    ModData::CreateFolder(folder);
    if (!std::filesystem::exists(folder)) return;

    // Lista ordenada (posto 1, 2, 3...) para a numeracao do menu ser estavel
    std::vector<std::filesystem::path> files;
    for (auto& entry : std::filesystem::directory_iterator(folder))
    {
        if (!entry.is_regular_file() || entry.path().extension() != ".ini") continue;
        files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());

    for (auto& path : files)
    {
        IniReaderWriter ini;
        if (!ini.LoadFromFile(path.string())) continue;

        auto station = new GasStation();
        station->fileName = path.filename().string();
        station->displayName = ini.Get("Posto", "name", ini.Get("Posto", "nome", path.stem().string()));
        station->saved = true;
        station->iconFile = ini.Get("Posto", "icon", "");
        if (!MapIcons::IsSafeName(station->iconFile)) station->iconFile.clear();

        station->basePosition.x = (float)ini.GetDouble("Posto", "base_position_x", 0.0);
        station->basePosition.y = (float)ini.GetDouble("Posto", "base_position_y", 0.0);
        station->basePosition.z = (float)ini.GetDouble("Posto", "base_position_z", 0.0);

        for (int i = 1; i <= 4; ++i)
        {
            float x = (float)ini.GetDouble("Posto", "refuel" + std::to_string(i) + "_x", -99999.0);
            float y = (float)ini.GetDouble("Posto", "refuel" + std::to_string(i) + "_y", -99999.0);
            float z = (float)ini.GetDouble("Posto", "refuel" + std::to_string(i) + "_z", -99999.0);
            if (x < -90000.0f) continue; // nao definido
            station->refuelPos[i - 1] = CVector(x, y, z);
        }

        RebuildPoints(station);
        s_stations.push_back(station);
    }
    fileLog->Log(("GasolineSystem: loaded " + std::to_string(s_stations.size()) + " stations").c_str());
}

// ---------------------------------------------------------------------
// Editor (menu de testes > Definir posto de gasolina)
// ---------------------------------------------------------------------

int GasolineSystem::GetStationCount() { return (int)s_stations.size(); }

GasStation* GasolineSystem::GetStationByIndex(int index)
{
    if (index < 0 || index >= (int)s_stations.size()) return nullptr;
    return s_stations[index];
}

GasStation* GasolineSystem::GetOrCreatePendingStation()
{
    // Reaproveita o ultimo se ainda nao foi salvo
    if (!s_stations.empty() && !s_stations.back()->saved)
        return s_stations.back();

    std::string folder = modData->GetFile("data/gas_stations");
    int n = (int)s_stations.size() + 1;
    std::string name;
    while (true)
    {
        name = "gas_station_" + std::to_string(n) + ".ini";
        if (!std::filesystem::exists(folder + "/" + name)) break;
        n++;
    }

    auto st = new GasStation();
    st->fileName = name;
    st->displayName = GetTranslatedText("t_gas_station") + " " + std::to_string(n);
    st->saved = false;
    s_stations.push_back(st);
    return st;
}

void GasolineSystem::ApplyStationPositions(GasStation* st)
{
    RebuildPoints(st);
}

GasStation* GasolineSystem::FindNearestStation(CVector from, float radius)
{
    GasStation* best = nullptr;
    float bestDist = radius;
    for (auto st : s_stations)
    {
        if (!st || !st->saved) continue;
        if (st->basePosition.x == 0.0f && st->basePosition.y == 0.0f && st->basePosition.z == 0.0f) continue;
        float dx = st->basePosition.x - from.x;
        float dy = st->basePosition.y - from.y;
        float d = std::sqrt(dx * dx + dy * dy);
        if (d <= bestDist) { bestDist = d; best = st; }
    }
    return best;
}

void GasolineSystem::DeleteStation(GasStation* st)
{
    if (!st) return;

    auto it = std::find(s_stations.begin(), s_stations.end(), st);
    if (it != s_stations.end()) s_stations.erase(it);

    if (st->saved)
    {
        std::error_code ec;
        std::filesystem::remove(modData->GetFile("data/gas_stations") + "/" + st->fileName, ec);
    }

    for (auto& p : st->points)
        if (p.checkpoint) { Checkpoints::DestroyCheckpoint(p.checkpoint); p.checkpoint = nullptr; }
    delete st;
}

void GasolineSystem::SaveStation(GasStation* st)
{
    if (!st) return;

    auto isZero = [](const CVector& v) { return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f; };

    // Posto novo sem nenhuma posicao: nao gera arquivo vazio
    if (!st->saved && isZero(st->basePosition) &&
        isZero(st->refuelPos[0]) && isZero(st->refuelPos[1]) && isZero(st->refuelPos[2]) && isZero(st->refuelPos[3]))
        return;

    std::string parent = modData->GetFile("data/gas_stations");
    while (!parent.empty() && (parent.back() == '/' || parent.back() == '\\')) parent.pop_back();
    auto slash = parent.find_last_of('/');
    if (slash != std::string::npos) ModData::CreateFolder(parent.substr(0, slash));
    ModData::CreateFolder(parent);

    std::string path = parent + "/" + st->fileName;

    IniReaderWriter ini;
    ini.LoadFromFile(path); // mantem chaves extras
    if (ini.Get("Posto", "name", "").empty() && ini.Get("Posto", "nome", "").empty())
        ini.Set("Posto", "name", st->displayName);
    ini.SetCVector("Posto", "base_position", st->basePosition);
    for (int i = 0; i < 4; ++i)
    {
        std::string key = "refuel" + std::to_string(i + 1);
        // O loader le -99999 como "nao definido"; so escreve se ja existia ou se tem valor
        bool had = !ini.Get("Posto", key + "_x", "").empty();
        if (isZero(st->refuelPos[i]))
        {
            if (had)
            {
                ini.SetDouble("Posto", key + "_x", -99999.0);
                ini.SetDouble("Posto", key + "_y", -99999.0);
                ini.SetDouble("Posto", key + "_z", -99999.0);
            }
        }
        else
            ini.SetCVector("Posto", key, st->refuelPos[i]);
    }
    ini.Set("Posto", "icon", st->iconFile); // vazio = icone padrao

    if (ini.SaveToFile(path))
        st->saved = true;
}

void GasolineSystem::CreateBarUI()
{
    if (s_uiCreated || !menuSZK) return;
    auto root = menuSZK->GetRootContainer();
    if (!root) return;

    // Ícone (pode ativar/desativar no menu)
    s_iconHud = menuSZK->CreateContainer("gasoline_icon");
    if (s_iconHud)
    {
        s_iconHud->localOffset = CVector2D(s_iconPosX, s_iconPosY);
        s_iconHud->size = CVector2D(s_iconSize * s_iconScaleX, s_iconSize * s_iconScaleY);
        s_iconHud->drawBackground = false;
        s_iconHud->backgroundColor = CRGBA(0, 0, 0, 0);
        s_iconHud->clickThroughMode = ClickThroughMode::ClickThroughThisAndChildren;
        s_iconHud->hideWhenPauseGame = true;
        s_iconHud->isVisible = false;
        if (s_iconTexture) s_iconHud->SetBackgroundImage(s_iconTexture);
        root->AddChild(s_iconHud);
    }

    // Ícone de reserva (reservegas.png) — separado para carro/aeronave
    s_reserveIconHud = menuSZK->CreateContainer("gasoline_reserve_icon");
    if (s_reserveIconHud)
    {
        s_reserveIconHud->localOffset = CVector2D(s_reservePosX, s_reservePosY);
        s_reserveIconHud->size = CVector2D(32.0f * s_reserveScaleX, 32.0f * s_reserveScaleY);
        s_reserveIconHud->drawBackground = false;
        s_reserveIconHud->backgroundColor = CRGBA(0, 0, 0, 0);
        s_reserveIconHud->clickThroughMode = ClickThroughMode::ClickThroughThisAndChildren;
        s_reserveIconHud->hideWhenPauseGame = true;
        s_reserveIconHud->isVisible = false;
        if (s_reserveIconTexture) s_reserveIconHud->SetBackgroundImage(s_reserveIconTexture);
        root->AddChild(s_reserveIconHud);
    }

    // FUNDO (gasoline1) — escala própria (bgScale)
    s_barBg = menuSZK->CreateContainer("gasoline_bar_bg");
    if (!s_barBg) return;
    s_barBg->localOffset = CVector2D(s_barPosX, s_barPosY);
    s_barBg->size = CVector2D(s_barWidth, s_barHeight);
    s_barBg->drawBackground = true;
    s_barBg->backgroundColor = CRGBA(20, 20, 20, 220);
    s_barBg->clickThroughMode = ClickThroughMode::ClickThroughThisAndChildren;
    s_barBg->hideWhenPauseGame = true;
    s_barBg->horizontalAlign = HorizontalAlign::Left;
    s_barBg->verticalAlign = VerticalAlign::Top;
    s_barBg->isVisible = false;
    if (s_barTexture) s_barBg->SetBackgroundImage(s_barTexture);
    root->AddChild(s_barBg);

    // FILL colorido no ROOT — posição independente do fundo, esquerda fixa ao encolher
    s_barFill = menuSZK->CreateContainer("gasoline_bar_fill");
    if (s_barFill)
    {
        s_barFill->localOffset = CVector2D(s_fillPosX, s_fillPosY);
        s_barFill->size = CVector2D(s_barWidth, s_barHeight);
        s_barFill->drawBackground = true;
        s_barFill->backgroundColor = CRGBA(50, 200, 50, 255);
        s_barFill->clickThroughMode = ClickThroughMode::ClickThroughThisAndChildren;
        s_barFill->hideWhenPauseGame = true;
        s_barFill->horizontalAlign = HorizontalAlign::Left;
        s_barFill->verticalAlign = VerticalAlign::Top;
        s_barFill->isVisible = false;
        s_barFill->SetBackgroundImage(nullptr);
        root->AddChild(s_barFill);
    }

    // Créditos (creditos.png) — off por padrão, sem crash se PNG faltar
    s_creditosHud = menuSZK->CreateContainer("creditos_hud");
    if (s_creditosHud)
    {
        s_creditosHud->localOffset = CVector2D(s_creditosPosX, s_creditosPosY);
        s_creditosHud->size = CVector2D(s_creditosSize, s_creditosSize);
        s_creditosHud->drawBackground = false;
        s_creditosHud->backgroundColor = CRGBA(0, 0, 0, 0);
        s_creditosHud->clickThroughMode = ClickThroughMode::ClickThroughThisAndChildren;
        s_creditosHud->hideWhenPauseGame = true;
        s_creditosHud->isVisible = false;
        if (s_creditosTexture) s_creditosHud->SetBackgroundImage(s_creditosTexture);
        root->AddChild(s_creditosHud);
    }

    s_barMask = nullptr;
    s_uiCreated = true;
    fileLog->Log("GasolineSystem: bar UI CREATED (pos separada bg/fill, creditos, passo)");
}

void GasolineSystem::UpdateBarUI(float percent, bool inVehicle, int displayVehicleRef, bool aircraftRefuelingFromTruck)
{
    if (!s_uiCreated) return;

    int hudPlayer = GetPlayerActor();
    int hudVehicle = (displayVehicleRef > 0) ? displayVehicleRef : ((hudPlayer > 0) ? GetVehiclePedIsUsing(hudPlayer) : 0);
    bool hudAircraft = hudVehicle > 0 && IsAircraft(hudVehicle);
    bool hudFuelTruck = hudVehicle > 0 && CAR_DEFINED(hudVehicle) &&
                        GET_CAR_MODEL(hudVehicle) == GASOLINE_HELI_FUEL_TRUCK_ID;
    bool show = inVehicle && (s_enabled || (GASOLINE_HELI_ENABLED && hudAircraft) ||
                              (GASOLINE_HELI_ENABLED && hudFuelTruck) || aircraftRefuelingFromTruck);

    // Guarda o que o VitalsSurvivalTW precisa ler (so atribuicoes, sem custo)
    {
        float hp = percent;
        if (hp < 0.0f) hp = 0.0f;
        if (hp > 1.0f) hp = 1.0f;
        s_hudPct = hp;
        s_hudShow = show;
        s_hudTickMs = GasNowMs();
    }
    // Gasolina desenhada pelo VitalsSurvivalTW: esconde fundo, barra, icone e icone de reserva deste mod.
    // (o som/aviso de reserva e a logica de combustivel continuam normais)
    const bool extHud = IsExternalHud();

    // Ícone
    if (s_iconHud)
    {
        s_iconHud->isVisible = show && s_showIcon && !extHud;
        s_iconHud->localOffset = CVector2D(s_iconPosX, s_iconPosY);
        s_iconHud->size = CVector2D(s_iconSize * s_iconScaleX, s_iconSize * s_iconScaleY);
        s_iconHud->hideWhenPauseGame = true;
        if (s_iconTexture) s_iconHud->SetBackgroundImage(s_iconTexture);
    }

    // Reserva: aparece somente abaixo do limite configurado; no menu de teste fica forçado visível.
    if (s_reserveIconHud)
    {
        bool aircraft = false;
        int ref = hudVehicle;
        aircraft = ref > 0 && IsAircraft(ref);
        float reservePct = aircraft ? (GASOLINE_HELI_RESERVE_ICON_PERCENT / 100.0f) : (GASOLINE_RESERVE_ICON_PERCENT / 100.0f);
        bool enabled = aircraft ? GASOLINE_HELI_RESERVE_ICON_ENABLED : GASOLINE_RESERVE_ICON_ENABLED;
        float pct = percent;
        if (pct < 0.0f) pct = 0.0f;
        if (pct > 1.0f) pct = 1.0f;
        bool low = pct <= reservePct;
        s_reserveIconHud->isVisible = show && (s_reserveIconTestMode || (enabled && low && !extHud));
        if (aircraft)
        {
            s_reserveIconHud->localOffset = CVector2D(s_reserveHeliPosX, s_reserveHeliPosY);
            s_reserveIconHud->size = CVector2D(32.0f * s_reserveHeliScaleX, 32.0f * s_reserveHeliScaleY);
        }
        else
        {
            s_reserveIconHud->localOffset = CVector2D(s_reservePosX, s_reservePosY);
            s_reserveIconHud->size = CVector2D(32.0f * s_reserveScaleX, 32.0f * s_reserveScaleY);
        }
        if (s_reserveIconTexture) s_reserveIconHud->SetBackgroundImage(s_reserveIconTexture);
    }

    // Créditos — só mostra se enabled E textura carregou (sem crash)
    if (s_creditosHud)
    {
        bool showCred = s_creditosEnabled && (s_creditosTexture != nullptr);
        s_creditosHud->isVisible = showCred;
        s_creditosHud->localOffset = CVector2D(s_creditosPosX, s_creditosPosY);
        s_creditosHud->size = CVector2D(s_creditosSize, s_creditosSize);
        s_creditosHud->hideWhenPauseGame = true;
        if (s_creditosTexture) s_creditosHud->SetBackgroundImage(s_creditosTexture);
    }

    float pct = percent;
    if (pct < 0.0f) pct = 0.0f;
    if (pct > 1.0f) pct = 1.0f;

    float bgW = s_barWidth * s_bgScaleX;
    float bgH = s_barHeight * s_bgScaleY;
    float fillFullW = s_barWidth * s_fillScaleX;
    float fillFullH = s_barHeight * s_fillScaleY;
    if (bgW < 1.0f) bgW = 1.0f;
    if (bgH < 1.0f) bgH = 1.0f;
    if (fillFullW < 1.0f) fillFullW = 1.0f;
    if (fillFullH < 1.0f) fillFullH = 1.0f;

    // FUNDO (gasoline1) — posição própria
    if (s_barBg)
    {
        s_barBg->isVisible = show && !extHud;
        s_barBg->localOffset = CVector2D(s_barPosX, s_barPosY);
        s_barBg->size = CVector2D(bgW, bgH);
        s_barBg->horizontalAlign = HorizontalAlign::Left;
        s_barBg->verticalAlign = VerticalAlign::Top;
        s_barBg->hideWhenPauseGame = true;
        s_barBg->drawBackground = true;
        if (s_barTexture)
        {
            s_barBg->backgroundColor = CRGBA(0, 0, 0, 0);
            s_barBg->SetBackgroundImage(s_barTexture);
        }
        else
        {
            s_barBg->backgroundColor = CRGBA(20, 20, 20, 220);
            s_barBg->SetBackgroundImage(nullptr);
        }
    }

    // FILL colorido — posição própria, estilo vida (esquerda fixa, largura = %)
    if (s_barFill)
    {
        float fillW = fillFullW * pct;
        if (fillW < 0.0f) fillW = 0.0f;

        s_barFill->isVisible = show && !extHud && (pct > 0.001f);
        s_barFill->localOffset = CVector2D(s_fillPosX, s_fillPosY);
        s_barFill->size = CVector2D(fillW, fillFullH);
        s_barFill->horizontalAlign = HorizontalAlign::Left;
        s_barFill->verticalAlign = VerticalAlign::Top;
        s_barFill->hideWhenPauseGame = true;
        s_barFill->drawBackground = true;
        s_barFill->SetBackgroundImage(nullptr);

        if (aircraftRefuelingFromTruck)
        {
            s_barFill->backgroundColor = CRGBA(
                (unsigned char)GASOLINE_HELI_REFUEL_BAR_R,
                (unsigned char)GASOLINE_HELI_REFUEL_BAR_G,
                (unsigned char)GASOLINE_HELI_REFUEL_BAR_B,
                255);
        }
        else if (s_useCustomColor)
        {
            s_barFill->backgroundColor = CRGBA(
                (unsigned char)s_customR,
                (unsigned char)s_customG,
                (unsigned char)s_customB,
                255);
        }
        else
        {
            if (pct > 0.5f)
                s_barFill->backgroundColor = CRGBA(50, 200, 50, 255);
            else if (pct > 0.25f)
                s_barFill->backgroundColor = CRGBA(220, 180, 30, 255);
            else
                s_barFill->backgroundColor = CRGBA(220, 50, 50, 255);
        }
    }

    if (s_barMask)
        s_barMask->isVisible = false;
}

void GasolineSystem::Initialize()
{
    if (s_initialized) return;
    LoadConfig();

    auto loadTex = [](const char* rel, void*& out, const char* tag) {
        std::string path = modData->GetFileFromAssets(rel);
        if (menuSZK && std::filesystem::exists(path)) {
            out = menuSZK->LoadTexture(path);
            fileLog->Log((std::string("GasolineSystem: ") + tag + " LOADED").c_str());
        } else
            fileLog->Log((std::string("GasolineSystem: ") + tag + " NOT found").c_str());
    };

    loadTex("gasoline/gasoline1.png", s_barTexture, "gasoline1");
    s_fillTexture = nullptr; // fill usa cor sólida
    loadTex("gasoline/icongasoline.png", s_iconTexture, "Icongasoline");
    loadTex("gasoline/reservegas.png", s_reserveIconTexture, "reservegas");
    loadTex("map/gas_station.png", s_mapIconTexture, "gas_station map");
    // créditos — se não existir, fica nullptr e não crasha
    {
        std::string cpath = modData->GetFileFromAssets("creditos.png");
        if (menuSZK && SZKFileExists(cpath)) {
            s_creditosTexture = menuSZK->LoadTexture(cpath);
            fileLog->Log("GasolineSystem: creditos.png LOADED");
        } else {
            s_creditosTexture = nullptr;
            fileLog->Log("GasolineSystem: creditos.png NOT found (ok, disabled)");
        }
    }

    // NAO cria UI de widgets aqui: OnModLoad pode ocorrer antes de o
    // frontend/MenuSZK terminar a inicializacao. CreateWidget() nessa fase
    // pode acessar estruturas ainda nulas e causar SIGSEGV.
    // A UI que depende do frontend sera criada em OnPlayerReady().
    CreateBarUI();
    s_initialized = true;
    fileLog->Log("GasolineSystem initialized (stations deferred)");
}

void GasolineSystem::OnPlayerReady()
{
    // MenuSZK ja esta com o frontend pronto neste callback.
    // O widget nao deve ser criado durante PoliceMod::OnModLoad().
    if (!s_initialized || !menuSZK)
        return;

    if (!s_refuelWidget)
        CreateRefuelWidget();
}

void GasolineSystem::EnsureFuelForVehicle(int vehicleRef)
{
    if (s_fuel.count(vehicleRef)) return;
    static std::mt19937 rng{std::random_device{}()};
    std::uniform_real_distribution<float> dist(0.75f, 1.0f);
    s_fuel[vehicleRef] = s_tankCapacity * dist(rng);
}

void GasolineSystem::OnVehicleRemoved(int vehicleRef) { s_fuel.erase(vehicleRef); s_aircraftFuel.erase(vehicleRef); s_lowFuelWarned.erase(vehicleRef); s_aircraftReserveSoundWarned.erase(vehicleRef); if (s_refuelTargetVehicle == vehicleRef) s_refuelTargetVehicle = 0; }

bool GasolineSystem::IsAircraftModel(int modelId)
{
    // GTA SA: helicopteres e avioes pilotaveis.
    switch (modelId)
    {
        case 417: case 425: case 447: case 469: case 487: case 488: case 497: case 548: case 563:
        case 460: case 476: case 511: case 512: case 513: case 519: case 520: case 553: case 577: case 592: case 593:
            return true;
        default: return false;
    }
}

bool GasolineSystem::IsAircraft(int vehicleRef)
{
    if (vehicleRef <= 0 || !CAR_DEFINED(vehicleRef)) return false;
    return IsAircraftModel(GET_CAR_MODEL(vehicleRef));
}

void GasolineSystem::EnsureFuelForAircraft(int vehicleRef)
{
    if (s_aircraftFuel.count(vehicleRef)) return;
    static std::mt19937 rng{std::random_device{}()};
    std::uniform_real_distribution<float> dist(0.75f, 1.0f);
    s_aircraftFuel[vehicleRef] = GASOLINE_HELI_TANK_CAPACITY * dist(rng);
}

void GasolineSystem::ConsumeAircraftFuelMoving(int vehicleRef, float distanceMeters)
{
    if (distanceMeters <= 0.0f || GASOLINE_HELI_LITERS_PER_1000M <= 0.0f) return;
    EnsureFuelForAircraft(vehicleRef);
    s_aircraftFuel[vehicleRef] -= (distanceMeters / 1000.0f) * GASOLINE_HELI_LITERS_PER_1000M;
    if (s_aircraftFuel[vehicleRef] < 0.0f) s_aircraftFuel[vehicleRef] = 0.0f;
}

void GasolineSystem::ConsumeAircraftFuelIdle(int vehicleRef, float dtMs)
{
    if (GASOLINE_HELI_IDLE_LITERS_PER_MIN <= 0.0f) return;
    EnsureFuelForAircraft(vehicleRef);
    s_aircraftFuel[vehicleRef] -= GASOLINE_HELI_IDLE_LITERS_PER_MIN * (dtMs / 60000.0f);
    if (s_aircraftFuel[vehicleRef] < 0.0f) s_aircraftFuel[vehicleRef] = 0.0f;
}

float GasolineSystem::GetAircraftFuelPercent(int vehicleRef)
{
    EnsureFuelForAircraft(vehicleRef);
    float pct = s_aircraftFuel[vehicleRef] / GASOLINE_HELI_TANK_CAPACITY;
    if (pct < 0.0f) pct = 0.0f;
    if (pct > 1.0f) pct = 1.0f;
    return pct;
}

bool GasolineSystem::IsNearFuelTruck(int vehicleRef)
{
    if (GASOLINE_HELI_FUEL_TRUCK_ID <= 0) return false;
    auto vehicles = Vehicles::GetVehiclesMap();
    CVector pos = GetCarPosition(vehicleRef);
    for (auto& kv : vehicles)
    {
        int truckRef = kv.first;
        if (truckRef == vehicleRef || !CAR_DEFINED(truckRef)) continue;
        if (GET_CAR_MODEL(truckRef) != GASOLINE_HELI_FUEL_TRUCK_ID) continue;
        auto truck = Vehicles::GetVehicle(truckRef);
        if (!truck) continue;
        CVector point = GetCarPositionWithOffset(truckRef, truck->trunkOffset);
        float dx = pos.x - point.x, dy = pos.y - point.y, dz = pos.z - point.z;
        if ((dx*dx + dy*dy + dz*dz) <= 25.0f) return true;
    }
    return false;
}

int GasolineSystem::FindAircraftNearFuelTruck(int truckRef)
{
    if (truckRef <= 0 || !CAR_DEFINED(truckRef) || GET_CAR_MODEL(truckRef) != GASOLINE_HELI_FUEL_TRUCK_ID) return 0;
    auto truck = Vehicles::GetVehicle(truckRef);
    if (!truck) return 0;
    CVector point = GetCarPositionWithOffset(truckRef, truck->trunkOffset);
    int best = 0; float bestD2 = 25.0f;
    for (auto& kv : Vehicles::GetVehiclesMap())
    {
        int ref = kv.first;
        if (ref == truckRef || !CAR_DEFINED(ref) || !IsAircraft(ref)) continue;
        CVector p = GetCarPosition(ref);
        float dx=p.x-point.x, dy=p.y-point.y, dz=p.z-point.z;
        float d2=dx*dx+dy*dy+dz*dz;
        if (d2 <= bestD2) { bestD2=d2; best=ref; }
    }
    return best;
}

void GasolineSystem::UpdateAircraftRefuelLogic(int aircraftRef, float dtMs)
{
    if (!IsAircraft(aircraftRef)) return;
    int player = GetPlayerActor();
    int usingRef = (player > 0) ? GetVehiclePedIsUsing(player) : 0;
    int target = 0;
    if (usingRef > 0 && GET_CAR_MODEL(usingRef) == GASOLINE_HELI_FUEL_TRUCK_ID)
        target = FindAircraftNearFuelTruck(usingRef);
    else if (IsNearFuelTruck(aircraftRef))
        target = aircraftRef;

    if (target <= 0)
    {
        if (s_refuelTargetVehicle > 0 && (s_refuelMenuOpen || s_isRefueling)) CloseRefuelMenu(false);
        s_refuelTargetVehicle = 0;
        s_refuelDismissed = false;
        HideRefuelWidget();
        return;
    }

    if (s_refuelTargetVehicle != target)
    {
        if (s_refuelWindow) { s_refuelWindow->Close(); s_refuelWindow = nullptr; s_refuelMenuOpen = false; }
        s_isRefueling = false;
        s_refuelDismissed = false;
    }
    s_refuelTargetVehicle = target;
    UpdateRefuelWidget(target, true);

    if (s_isRefueling)
    {
        EnsureFuelForAircraft(target);
        float litersPerSecond = 10.0f / GASOLINE_HELI_SECONDS_PER_10_LITERS;
        s_aircraftFuel[target] += litersPerSecond * (dtMs / 1000.0f);
        static float msgCd = 0.0f; msgCd -= dtMs;
        if (msgCd <= 0.0f) { if (HELI_MESSAGES_ENABLED == 1) BottomMessage::SetMessage(GetTranslatedText("t_refueling_aircraft"), 1500); msgCd = 1200.0f; }
        if (s_aircraftFuel[target] >= GASOLINE_HELI_TANK_CAPACITY)
        {
            s_aircraftFuel[target] = GASOLINE_HELI_TANK_CAPACITY;
            s_isRefueling = false; s_forceRefuel = false; msgCd = 0.0f;
            if (HELI_MESSAGES_ENABLED == 1) BottomMessage::SetMessage(GetTranslatedText("t_aircraft_refueled"), 2500);
            CloseRefuelMenu(false);
        }
    }
}


void GasolineSystem::ConsumeFuelMoving(int vehicleRef, float distanceMeters)
{
    if (distanceMeters <= 0.0f || s_litersPer1000m <= 0.0f) return;
    EnsureFuelForVehicle(vehicleRef);
    s_fuel[vehicleRef] -= (distanceMeters / 1000.0f) * s_litersPer1000m;
    if (s_fuel[vehicleRef] < 0.0f) s_fuel[vehicleRef] = 0.0f;
}

void GasolineSystem::ConsumeFuelIdle(int vehicleRef, float dtMs)
{
    if (s_idleLitersPerMin <= 0.0f) return;
    EnsureFuelForVehicle(vehicleRef);
    s_fuel[vehicleRef] -= s_idleLitersPerMin * (dtMs / 60000.0f);
    if (s_fuel[vehicleRef] < 0.0f) s_fuel[vehicleRef] = 0.0f;
}

void GasolineSystem::UpdateLowFuelWarning(int vehicleRef, float percent, bool aircraft)
{
    if (vehicleRef <= 0) return;
    bool enabled = aircraft ? GASOLINE_HELI_LOW_FUEL_WARNING : GASOLINE_LOW_FUEL_WARNING;
    float threshold = (aircraft ? GASOLINE_HELI_LOW_FUEL_PERCENT : GASOLINE_LOW_FUEL_PERCENT) / 100.0f;
    int seconds = aircraft ? GASOLINE_HELI_LOW_FUEL_WARNING_TIME : GASOLINE_LOW_FUEL_WARNING_TIME;
    if (threshold < 0.0f) threshold = 0.0f;
    if (threshold > 1.0f) threshold = 1.0f;
    if (seconds < 1) seconds = 1;
    if (!enabled || percent > threshold) { s_lowFuelWarned[vehicleRef] = false; return; }
    if (!s_lowFuelWarned[vehicleRef])
    {
        s_lowFuelWarned[vehicleRef] = true;
        BottomMessage::SetMessage(GetTranslatedText("t_low_fuel"), seconds * 1000);
    }
}

void GasolineSystem::UpdateAircraftReserveSound(int vehicleRef, float percent)
{
    if (vehicleRef <= 0 || !CAR_DEFINED(vehicleRef)) return;

    // O som de reserva é exclusivo de helicópteros. Aviões continuam
    // usando a reserva visual normalmente, mas não tocam este aviso.
    const int model = GET_CAR_MODEL(vehicleRef);
    bool helicopter = false;
    switch (model)
    {
        case 417: case 425: case 447: case 469: case 487: case 488: case 497: case 548: case 563:
            helicopter = true;
            break;
        default:
            break;
    }
    if (!helicopter)
    {
        s_aircraftReserveSoundWarned[vehicleRef] = false;
        return;
    }

    float threshold = GASOLINE_HELI_RESERVE_ICON_PERCENT / 100.0f;
    if (threshold < 0.0f) threshold = 0.0f;
    if (threshold > 1.0f) threshold = 1.0f;

    if (!GASOLINE_HELI_RESERVE_SOUND_ENABLED || percent > threshold)
    {
        s_aircraftReserveSoundWarned[vehicleRef] = false;
        return;
    }

    if (!s_aircraftReserveSoundWarned[vehicleRef])
    {
        s_aircraftReserveSoundWarned[vehicleRef] = true;
        if (audioGasolineHeliReserve)
        {
            IAudio* audio = audioGasolineHeliReserve->GetRandomAudio();
            if (audio) audio->Play();
        }
    }
}

float GasolineSystem::GetFuelPercent(int vehicleRef)
{
    EnsureFuelForVehicle(vehicleRef);
    float pct = s_fuel[vehicleRef] / s_tankCapacity;
    if (pct < 0.0f) pct = 0.0f;
    if (pct > 1.0f) pct = 1.0f;
    return pct;
}

bool GasolineSystem::IsPlayerAtRefuelPoint(int vehicleRef)
{
    CVector pos = GetCarPosition(vehicleRef);
    for (auto station : s_stations)
        for (auto& point : station->points)
        {
            float dx = pos.x - point.position.x;
            float dy = pos.y - point.position.y;
            if (std::sqrt(dx*dx + dy*dy) <= point.radius)
                return true;
        }
    return false;
}

void GasolineSystem::CreateRefuelWidget()
{
    if (s_refuelWidget || !menuSZK) return;

    const std::string bg = modData->GetFileFromMenuSZK("assets/widget_background1.png");
    const std::string icon = modData->GetFileFromAssets("widgets/widget_gasoline.png");
    if (!SZKFileExists(icon))
    {
        fileLog->Log("GasolineSystem: widget_gasoline.png NOT found (widget disabled)");
        return;
    }

    s_refuelWidget = menuSZK->CreateWidget(0.0f, 0.0f, 120.0f, bg, icon);
    if (!s_refuelWidget) return;

    s_refuelWidget->visible = false;
    s_refuelWidget->onClick->Add([]() {
        if (s_refuelTargetVehicle <= 0) return;
        s_refuelDismissed = false;
        OpenRefuelMenu(false);
    });
}

void GasolineSystem::HideRefuelWidget()
{
    if (s_refuelWidget) s_refuelWidget->visible = false;
    s_refuelWidgetVehicle = 0;
}

void GasolineSystem::UpdateRefuelWidget(int targetVehicle, bool available)
{
    if (!s_refuelWidget || !menuSZK) return;

    if (!available || targetVehicle <= 0 || s_refuelMenuOpen || s_isRefueling)
    {
        HideRefuelWidget();
        return;
    }

    if (!CAR_DEFINED(targetVehicle))
    {
        HideRefuelWidget();
        return;
    }

    CVector worldPos = GetCarPosition(targetVehicle);
    CVector2D screenPos = menuSZK->ConvertWorldPositionToScreenPosition(worldPos);
    CVector2D size = s_refuelWidget->GetSize();
    s_refuelWidget->SetPosition(screenPos.x - size.x / 2.0f, screenPos.y - size.y / 2.0f);
    s_refuelWidgetVehicle = targetVehicle;
    s_refuelWidget->visible = true;
}

void GasolineSystem::CloseRefuelMenu(bool dismissedByUser)
{
    if (s_refuelWindow) { s_refuelWindow->Close(); s_refuelWindow = nullptr; }
    s_refuelMenuOpen = false;
    if (dismissedByUser)
    {
        s_isRefueling = false;
        s_forceRefuel = false;
        FuelAttendant::Remove();   // V235
        s_refuelDismissed = true;
    }
}

void GasolineSystem::StartRefueling()
{
    s_isRefueling = true;
    s_refuelDismissed = false;
    if (audioGasolineRefueling)
    {
        IAudio* audio = audioGasolineRefueling->GetRandomAudio();
        if (audio) audio->Play();
    }
    BottomMessage::SetMessage(s_refuelTargetVehicle > 0 && IsAircraft(s_refuelTargetVehicle) ? GetTranslatedText("t_refueling_aircraft_msg") : GetTranslatedText("t_refueling_msg"), 2000);
    if (s_refuelWindow) { s_refuelWindow->Close(); s_refuelWindow = nullptr; s_refuelMenuOpen = false; }
    HideRefuelWidget();
    if (!s_forceRefuel) OpenRefuelMenu(true);
}

void GasolineSystem::ForceRefuelFromTest()
{
    // abastece o veiculo atual pelo menu de teste (mesma velocidade do posto)
    ApplyCircleSettings();

    int player = GetPlayerActor();
    int vehicleRef = (player > 0) ? GetVehiclePedIsUsing(player) : 0;
    if (vehicleRef <= 0)
    {
        BottomMessage::SetMessage(GetTranslatedText("t_enter_a_vehicle_to_refuel"), 2500);
        return;
    }
    EnsureFuelForVehicle(vehicleRef);
    if (s_fuel[vehicleRef] >= s_tankCapacity - 0.05f)
    {
        BottomMessage::SetMessage(GetTranslatedText("t_tank_full"), 2500);
        return;
    }
    s_forceRefuel = true;
    s_isRefueling = true;
    if (audioGasolineRefueling)
    {
        IAudio* audio = audioGasolineRefueling->GetRandomAudio();
        if (audio) audio->Play();
    }
    BottomMessage::SetMessage(GetTranslatedText("t_refueling"), 2000);
}

void GasolineSystem::StopRefueling()
{
    bool wasForce = s_forceRefuel;
    s_isRefueling = false;
    s_forceRefuel = false;
    FuelAttendant::Remove();   // V235: parou de abastecer = pedestre some
    if (s_refuelWindow) { s_refuelWindow->Close(); s_refuelWindow = nullptr; s_refuelMenuOpen = false; }
    if (!wasForce && s_refuelTargetVehicle > 0)
        OpenRefuelMenu(false);
}

void GasolineSystem::OpenRefuelMenu(bool refueling)
{
    if (s_refuelMenuOpen || !menuSZK) return;
    HideRefuelWidget();

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 500, (s_refuelTargetVehicle > 0 && IsAircraft(s_refuelTargetVehicle)) ? GetTranslatedText("t_refuel_aircraft_title") : GetTranslatedText("t_refuel"));
    s_refuelWindow = window;
    s_refuelMenuOpen = true;

    if (refueling)
    {
        auto btn = window->AddButton(GetTranslatedText("t_stop_refueling"));
        btn->onClick->Add([]() { StopRefueling(); });
    }
    else
    {
        auto btn = window->AddButton(GetTranslatedText("t_refuel"));
        btn->onClick->Add([]() { StartRefueling(); });
    }

    {
        auto btn = window->AddButton(GetTranslatedText("t_close_2"));
        btn->onClick->Add([]() { CloseRefuelMenu(true); });
    }
}

void GasolineSystem::UpdateRefuelLogic(int vehicleRef, float dtMs)
{
    bool atPump = IsPlayerAtRefuelPoint(vehicleRef);

    // abastecimento forçado pelo menu de teste (sem precisar do posto)
    if (s_forceRefuel && s_isRefueling)
    {
        EnsureFuelForVehicle(vehicleRef);
        float litersPerSecond = 10.0f / s_secondsPer10Liters;
        s_fuel[vehicleRef] += litersPerSecond * (dtMs / 1000.0f);
        // mensagem amarela enquanto abastece
        static float msgCd = 0.0f;
        msgCd -= dtMs;
        if (msgCd <= 0.0f)
        {
            BottomMessage::SetMessage(GetTranslatedText("t_refueling"), 1500);
            msgCd = 1200.0f;
        }
        if (s_fuel[vehicleRef] >= s_tankCapacity)
        {
            s_fuel[vehicleRef] = s_tankCapacity;
            s_isRefueling = false;
            s_forceRefuel = false;
            FuelAttendant::Remove();   // V235
            msgCd = 0.0f;
            BottomMessage::SetMessage(GetTranslatedText("t_tank_full"), 2500);
        }
        return;
    }

    // saiu do circulo: reseta dismissed para poder abrir de novo ao voltar
    if (!atPump)
    {
        if (s_refuelMenuOpen || s_isRefueling)
            CloseRefuelMenu(false);
        s_isRefueling = false;
        s_refuelDismissed = false;
        s_wasAtPump = false;
        if (s_refuelTargetVehicle == vehicleRef)
            s_refuelTargetVehicle = 0;
        HideRefuelWidget();
        return;
    }

    // entrou no circulo (borda de entrada)
    if (!s_wasAtPump)
        s_refuelDismissed = false;
    s_wasAtPump = true;
    s_refuelTargetVehicle = vehicleRef;

    // Nao abre o menu automaticamente: mostra o widget no veiculo.
    if (!s_refuelMenuOpen && !s_isRefueling)
        UpdateRefuelWidget(vehicleRef, true);
    else if (s_refuelMenuOpen || s_isRefueling)
        HideRefuelWidget();

    if (s_isRefueling)
    {
        EnsureFuelForVehicle(vehicleRef);
        float litersPerSecond = 10.0f / s_secondsPer10Liters;
        s_fuel[vehicleRef] += litersPerSecond * (dtMs / 1000.0f);

        // mensagem amarela enquanto abastece no posto
        static float pumpMsgCd = 0.0f;
        pumpMsgCd -= dtMs;
        if (pumpMsgCd <= 0.0f)
        {
            BottomMessage::SetMessage(GetTranslatedText("t_refueling"), 1500);
            pumpMsgCd = 1200.0f;
        }

        if (s_fuel[vehicleRef] >= s_tankCapacity)
        {
            s_fuel[vehicleRef] = s_tankCapacity;
            s_isRefueling = false;   // V235: tanque cheio = para de abastecer (some o pedestre)
            s_forceRefuel = false;
            FuelAttendant::Remove();
            CloseRefuelMenu(false); // fecha ao encher
            pumpMsgCd = 0.0f;
            BottomMessage::SetMessage(GetTranslatedText("t_tank_full"), 2500);
        }
    }
}

void GasolineSystem::Update(float dt)
{
    SyncConfigFromGlobals();

    if (!s_enabled && !GASOLINE_HELI_ENABLED)
    {
        if (s_uiCreated) UpdateBarUI(0.0f, false);
        if (s_refuelMenuOpen) CloseRefuelMenu(false);
        s_refuelTargetVehicle = 0;
        HideRefuelWidget();
        return;
    }

    if (!s_initialized) return;
    if (!s_uiCreated) CreateBarUI();

    // Carrega postos so quando o jogo estiver rodando (evita crash no menu/save)
    static bool stationsLoaded = false;
    if (!stationsLoaded)
    {
        if (PLAYER_DEFINED(0))
        {
            LoadStations();
            stationsLoaded = true;
        }
        else
        {
            return;
        }
    }

    int player = GetPlayerActor();
    int vehicleRef = (player > 0) ? GetVehiclePedIsUsing(player) : 0;

    if (vehicleRef <= 0)
    {
        FuelAttendant::Remove();   // V233
        UpdateBarUI(0.0f, false);
        s_hasLastPos = false;
        if (s_refuelMenuOpen) CloseRefuelMenu(false);
        HideRefuelWidget();
        return;
    }

    // Aeronaves usam combustivel separado e a mesma barra visual.
    if (GASOLINE_HELI_ENABLED && IsAircraft(vehicleRef))
    {
        FuelAttendant::Remove();   // V233: aeronave nunca tem frentista
        EnsureFuelForAircraft(vehicleRef);
        CVector currentPos = GetCarPosition(vehicleRef);
        float speed = CAR_DEFINED(vehicleRef) ? CAR_SPEED(vehicleRef) : 0.0f;
        if (s_hasLastPos)
        {
            float dx=currentPos.x-s_lastPlayerPos.x, dy=currentPos.y-s_lastPlayerPos.y, dz=currentPos.z-s_lastPlayerPos.z;
            float dist=std::sqrt(dx*dx+dy*dy+dz*dz);
            if (dist > 0.05f && dist < 200.0f) ConsumeAircraftFuelMoving(vehicleRef, dist);
        }
        if (speed < 0.8f && !s_isRefueling) ConsumeAircraftFuelIdle(vehicleRef, dt);
        // Igual aos carros: apenas desativa a operacao do motor; nao remove/ejecta ninguem.
        if (s_aircraftFuel[vehicleRef] <= 0.05f)
        {
            s_aircraftFuel[vehicleRef] = 0.0f;
            if (CAR_DEFINED(vehicleRef)) SET_CAR_ENGINE_OPERATION(vehicleRef, false);
        }
        s_lastPlayerPos=currentPos; s_hasLastPos=true;
        UpdateAircraftRefuelLogic(vehicleRef, dt);
        float aircraftPct = GetAircraftFuelPercent(vehicleRef);
        UpdateLowFuelWarning(vehicleRef, aircraftPct, true);
        UpdateAircraftReserveSound(vehicleRef, aircraftPct);
        UpdateBarUI(aircraftPct, true, vehicleRef, false);
        return;
    }

    // Caminhao-tanque: nao consome nem altera a gasolina dele. So controla o abastecimento da aeronave.
    // Fora do abastecimento, a barra mostra o combustivel PROPRIO do caminhao.
    // Ao abrir o menu para uma aeronave, passa a mostrar imediatamente o combustivel da aeronave.
    bool isFuelTruck = GASOLINE_HELI_ENABLED && CAR_DEFINED(vehicleRef) && GET_CAR_MODEL(vehicleRef) == GASOLINE_HELI_FUEL_TRUCK_ID;
    if (isFuelTruck)
    {
        EnsureFuelForVehicle(vehicleRef);
        int target = FindAircraftNearFuelTruck(vehicleRef);
        if (target > 0) UpdateAircraftRefuelLogic(target, dt);
        else if (s_refuelTargetVehicle > 0)
        {
            CloseRefuelMenu(false);
            s_refuelTargetVehicle = 0;
        }

        if (target > 0)
        {
            UpdateRefuelWidget(target, !s_refuelMenuOpen && !s_isRefueling);
            // Menu aberto ou abastecimento em andamento: mostrar a aeronave, nunca o tanque do caminhao.
            if (s_refuelMenuOpen || s_isRefueling)
                UpdateBarUI(GetAircraftFuelPercent(target), true, target, (s_refuelMenuOpen || s_isRefueling));
            else
                UpdateBarUI(GetFuelPercent(vehicleRef), true, vehicleRef, false);
        }
        else
        {
            HideRefuelWidget();
            // Sem aeronave alvo: mostrar o combustivel proprio do caminhao.
            UpdateBarUI(GetFuelPercent(vehicleRef), true, vehicleRef, false);
        }
        s_hasLastPos = false;
        return;
    }

    // Gasolina terrestre pode ser desativada independentemente da aeronave.
    if (!s_enabled)
    {
        FuelAttendant::Remove();   // V233
        if (s_refuelMenuOpen) CloseRefuelMenu(false);
        UpdateBarUI(0.0f, false);
        s_hasLastPos = false;
        HideRefuelWidget();
        return;
    }

    // Se estiver no caminhao-tanque, a barra continua sendo a do caminhao normal;
    // o alvo de abastecimento da aeronave e tratado separadamente.
    EnsureFuelForVehicle(vehicleRef);
    CVector currentPos = GetCarPosition(vehicleRef);
    float speed = 0.0f;
    if (CAR_DEFINED(vehicleRef))
        speed = CAR_SPEED(vehicleRef);

    // Sem combustivel: desliga motor igual botao do MotorSystem (0918), NAO trava posicao.
    // Nao religa sozinho ate ter gasolina no tanque (MotorSystem::CanStartEngine).
    if (s_fuel[vehicleRef] <= 0.05f)
    {
        s_fuel[vehicleRef] = 0.0f;
        if (CAR_DEFINED(vehicleRef))
        {
            SET_CAR_ENGINE_OPERATION(vehicleRef, false);
            MotorSystem::ForceEngineOff(vehicleRef);
        }
    }
    else
    {
        if (s_hasLastPos)
        {
            float dx = currentPos.x - s_lastPlayerPos.x;
            float dy = currentPos.y - s_lastPlayerPos.y;
            float dist = std::sqrt(dx*dx + dy*dy);
            if (dist > 0.05f && dist < 50.0f)
                ConsumeFuelMoving(vehicleRef, dist);
        }
        if (speed < 0.8f && !s_isRefueling)
            ConsumeFuelIdle(vehicleRef, dt);
    }

    s_lastPlayerPos = currentPos;
    s_hasLastPos = true;

    UpdateRefuelLogic(vehicleRef, dt);
    // V233: pedestre abastecendo (so posto / teste, nunca aeronave)
    FuelAttendant::Tick(vehicleRef, s_isRefueling && (s_forceRefuel || IsPlayerAtRefuelPoint(vehicleRef)));
    UpdateLowFuelWarning(vehicleRef, GetFuelPercent(vehicleRef), false);
    UpdateBarUI(GetFuelPercent(vehicleRef), true);
}

void GasolineSystem::OnDraw()
{
    // Postos: so no radar (OnPostDrawRadar). Sem icone no meio da tela.
}

void GasolineSystem::OnPostDrawRadar()
{
    if (!s_enabled || !s_initialized || !menuSZK) return;

    for (auto station : s_stations)
    {
        if (!station) continue;
        const CVector& bp = station->basePosition;
        if (bp.x == 0.0f && bp.y == 0.0f && bp.z == 0.0f) continue;
        if (!ShouldDrawRadarIcon(bp, LOCATION_BLIP_MAX_DIST)) continue;
        void* tex = MapIcons::Get(station->iconFile, s_mapIconTexture);
        if (tex)
            menuSZK->DrawTextureOnRadar(tex, bp, CRGBA(255, 255, 255), ApplyBlipSize(50.0f));
        else if (textureCircle)
            menuSZK->DrawTextureOnRadar(textureCircle, bp, CRGBA(255, 180, 0, 255), ApplyBlipSize(18.0f));
    }
}

void GasolineSystem::OpenCreditosMenu()
{
    if (!menuSZK) return;

    static int cX, cY, cSize, cOn, cStepIdx;
    static int lastCX, lastCY, lastCSize;
    static int stepValues[5] = {1, 5, 10, 20, 50};

    cX = (int)CREDITOS_POS_X; lastCX = cX;
    cY = (int)CREDITOS_POS_Y; lastCY = cY;
    cSize = (int)CREDITOS_SIZE; lastCSize = cSize;
    cOn = CREDITOS_ENABLED ? 1 : 0;

    cStepIdx = 0;
    for (int i = 0; i < 5; ++i)
        if (stepValues[i] == CREDITOS_MENU_STEP) { cStepIdx = i; break; }

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 640, GetTranslatedText("t_credits_adjust"));

    auto applyAll = []() {
        CREDITOS_POS_X = (float)cX;
        CREDITOS_POS_Y = (float)cY;
        CREDITOS_SIZE = (float)cSize;
        if (CREDITOS_SIZE < 8.0f) CREDITOS_SIZE = 8.0f;
        CREDITOS_ENABLED = cOn != 0;
        int steps[4] = {1, 5, 10, 20};
        if (cStepIdx < 0) cStepIdx = 0;
        if (cStepIdx > 3) cStepIdx = 3;
        CREDITOS_MENU_STEP = steps[cStepIdx];
    };

    auto applyStep = [](int* val, int* last) {
        int step = CREDITOS_MENU_STEP;
        if (step != 1 && step != 5 && step != 10 && step != 20 && step != 50) step = 1;
        int cur = *val;
        if (cur == *last + 1) *val = *last + step;
        else if (cur == *last - 1) *val = *last - step;
        *last = *val;
    };

    {
        auto item = window->AddIntRange(GetTranslatedText("t_enable_credits"), &cOn, 0, 1);
        item->onOptionChange->Add([applyAll]() { applyAll(); });
    }
    {
        auto item = window->AddIntRange(GetTranslatedText("t_movement_step"), &cStepIdx, 0, 4);
        item->onOptionChange->Add([applyAll]() { applyAll(); });
    }
    {
        auto item = window->AddIntRange(GetTranslatedText("t_pos_x"), &cX, -2000, 4000);
        item->addBy = 1;
        item->onOptionChange->Add([applyStep, applyAll]() { applyStep(&cX, &lastCX); applyAll(); });
    }
    {
        auto item = window->AddIntRange(GetTranslatedText("t_pos_y"), &cY, -2000, 4000);
        item->addBy = 1;
        item->onOptionChange->Add([applyStep, applyAll]() { applyStep(&cY, &lastCY); applyAll(); });
    }
    {
        auto item = window->AddIntRange(GetTranslatedText("t_size"), &cSize, 8, 1024);
        item->addBy = 1;
        item->onOptionChange->Add([applyStep, applyAll]() { applyStep(&cSize, &lastCSize); applyAll(); });
    }
    {
        auto btn = window->AddButton(GetTranslatedText("t_close_2"));
        btn->onClick->Add([window, applyAll]() {
            applyAll();
            modData->SaveSettings();
            window->Close();
        });
    }
}

void GasolineSystem::OpenTestMenu()
{
    if (!menuSZK) return;
    s_reserveIconTestMode = true;

    auto save = [](){ modData->SaveSettings(); };
    auto closeTest = [](IWindow* w){ s_reserveIconTestMode = false; w->Close(); modData->SaveSettings(); };

    auto makeStep = [](){ int v = GASOLINE_MENU_STEP; if(v!=1&&v!=5&&v!=10&&v!=20&&v!=50)v=1; return v; };
    auto stepApply = [](int* value, int* last){ int step=GASOLINE_MENU_STEP; if(step!=1&&step!=5&&step!=10&&step!=20&&step!=50)step=1; int cur=*value; if(cur==*last+1)*value=*last+step; else if(cur==*last-1)*value=*last-step; *last=*value; };

    auto openBar = [save, stepApply]() {
        static int x,y,sx,sy,step,lastX,lastY,lastSX,lastSY;
        x=(int)GASOLINE_BAR_POS_X; y=(int)GASOLINE_BAR_POS_Y; sx=(int)(GASOLINE_BG_SCALE_X*100); sy=(int)(GASOLINE_BG_SCALE_Y*100);
        lastX=x;lastY=y;lastSX=sx;lastSY=sy; step=0;
        int vals[5]={1,5,10,20,50}; for(int i=0;i<5;i++)if(vals[i]==GASOLINE_MENU_STEP)step=i;
        auto w=menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y,720,GetTranslatedText("t_gasoline1_gas_bar"));
        auto a=[save](){modData->SaveSettings();};
        auto ix=w->AddIntRange(GetTranslatedText("t_position_x"),&x,-2000,4000); ix->addBy=1; ix->onOptionChange->Add([stepApply,a](){stepApply(&x,&lastX);GASOLINE_BAR_POS_X=(float)x;a();});
        auto iy=w->AddIntRange(GetTranslatedText("t_position_y"),&y,-2000,4000); iy->addBy=1; iy->onOptionChange->Add([stepApply,a](){stepApply(&y,&lastY);GASOLINE_BAR_POS_Y=(float)y;a();});
        auto isx=w->AddIntRange(GetTranslatedText("t_scale_x"),&sx,10,300); isx->addBy=1; isx->onOptionChange->Add([stepApply,a](){stepApply(&sx,&lastSX);GASOLINE_BG_SCALE_X=sx/100.0f;a();});
        auto isy=w->AddIntRange(GetTranslatedText("t_scale_y"),&sy,10,300); isy->addBy=1; isy->onOptionChange->Add([stepApply,a](){stepApply(&sy,&lastSY);GASOLINE_BG_SCALE_Y=sy/100.0f;a();});
        auto st=w->AddIntRange(GetTranslatedText("t_step"),&step,0,4); st->onOptionChange->Add([a](){int v[5]={1,5,10,20,50}; GASOLINE_MENU_STEP=v[step];a();});
        auto back=w->AddButton(GetTranslatedText("t_back_2")); back->onClick->Add([w](){w->Close();OpenTestMenu();});
    };

    auto openIcon = [save, stepApply]() {
        static int x,y,sx,sy,step,show,lastX,lastY,lastSX,lastSY;
        x=(int)GASOLINE_ICON_POS_X;y=(int)GASOLINE_ICON_POS_Y;sx=(int)(GASOLINE_ICON_SCALE_X*100);sy=(int)(GASOLINE_ICON_SCALE_Y*100);show=GASOLINE_SHOW_ICON?1:0;
        lastX=x;lastY=y;lastSX=sx;lastSY=sy;step=0;int vals[5]={1,5,10,20,50};for(int i=0;i<5;i++)if(vals[i]==GASOLINE_MENU_STEP)step=i;
        auto w=menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y,720,GetTranslatedText("t_icongasoline")); auto a=[save](){modData->SaveSettings();};
        auto en=w->AddIntRange("ON/OFF",&show,0,1);en->onOptionChange->Add([a](){GASOLINE_SHOW_ICON=show!=0;a();});
        auto ix=w->AddIntRange(GetTranslatedText("t_position_x"),&x,-2000,4000);ix->addBy=1;ix->onOptionChange->Add([stepApply,a](){stepApply(&x,&lastX);GASOLINE_ICON_POS_X=(float)x;a();});
        auto iy=w->AddIntRange(GetTranslatedText("t_position_y"),&y,-2000,4000);iy->addBy=1;iy->onOptionChange->Add([stepApply,a](){stepApply(&y,&lastY);GASOLINE_ICON_POS_Y=(float)y;a();});
        auto isx=w->AddIntRange(GetTranslatedText("t_scale_x"),&sx,10,300);isx->addBy=1;isx->onOptionChange->Add([stepApply,a](){stepApply(&sx,&lastSX);GASOLINE_ICON_SCALE_X=sx/100.0f;a();});
        auto isy=w->AddIntRange(GetTranslatedText("t_scale_y"),&sy,10,300);isy->addBy=1;isy->onOptionChange->Add([stepApply,a](){stepApply(&sy,&lastSY);GASOLINE_ICON_SCALE_Y=sy/100.0f;a();});
        auto st=w->AddIntRange(GetTranslatedText("t_step"),&step,0,4);st->onOptionChange->Add([a](){int v[5]={1,5,10,20,50};GASOLINE_MENU_STEP=v[step];a();});
        auto back=w->AddButton(GetTranslatedText("t_back_2"));back->onClick->Add([w](){w->Close();OpenTestMenu();});
    };

    auto openFill = [save, stepApply]() {
        static int x,y,sx,sy,lastX,lastY,lastSX,lastSY;
        x=(int)GASOLINE_FILL_POS_X;y=(int)GASOLINE_FILL_POS_Y;sx=(int)(GASOLINE_FILL_SCALE_X*100);sy=(int)(GASOLINE_FILL_SCALE_Y*100);lastX=x;lastY=y;lastSX=sx;lastSY=sy;
        auto w=menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y,720,GetTranslatedText("t_colored_bar"));auto a=[save](){modData->SaveSettings();};
        auto ix=w->AddIntRange(GetTranslatedText("t_position_x"),&x,-2000,4000);ix->addBy=1;ix->onOptionChange->Add([stepApply,a](){stepApply(&x,&lastX);GASOLINE_FILL_POS_X=(float)x;a();});
        auto iy=w->AddIntRange(GetTranslatedText("t_position_y"),&y,-2000,4000);iy->addBy=1;iy->onOptionChange->Add([stepApply,a](){stepApply(&y,&lastY);GASOLINE_FILL_POS_Y=(float)y;a();});
        auto isx=w->AddIntRange(GetTranslatedText("t_scale_x"),&sx,10,300);isx->addBy=1;isx->onOptionChange->Add([stepApply,a](){stepApply(&sx,&lastSX);GASOLINE_FILL_SCALE_X=sx/100.0f;a();});
        auto isy=w->AddIntRange(GetTranslatedText("t_scale_y"),&sy,10,300);isy->addBy=1;isy->onOptionChange->Add([stepApply,a](){stepApply(&sy,&lastSY);GASOLINE_FILL_SCALE_Y=sy/100.0f;a();});
        static int fillStep; fillStep=0; int stepVals[5]={1,5,10,20,50}; for(int i=0;i<5;i++)if(stepVals[i]==GASOLINE_MENU_STEP)fillStep=i;
        auto st=w->AddIntRange(GetTranslatedText("t_step"),&fillStep,0,4);st->onOptionChange->Add([a](){int v[5]={1,5,10,20,50};GASOLINE_MENU_STEP=v[fillStep];a();});
        auto back=w->AddButton(GetTranslatedText("t_back_2"));back->onClick->Add([w](){w->Close();OpenTestMenu();});
    };

    auto openReserve = [save, stepApply]() {
        static int on, pct, x, y, sx, sy, step, hon, hpct, hx, hy, hsx, hsy;
        static int lastPct, lastX, lastY, lastSX, lastSY, lastHPct, lastHX, lastHY, lastHSX, lastHSY;
        on = GASOLINE_RESERVE_ICON_ENABLED ? 1 : 0;
        pct = (int)GASOLINE_RESERVE_ICON_PERCENT;
        x = (int)GASOLINE_RESERVE_ICON_POS_X;
        y = (int)GASOLINE_RESERVE_ICON_POS_Y;
        sx = (int)(GASOLINE_RESERVE_ICON_SCALE_X * 100);
        sy = (int)(GASOLINE_RESERVE_ICON_SCALE_Y * 100);
        hon = GASOLINE_HELI_RESERVE_ICON_ENABLED ? 1 : 0;
        hpct = (int)GASOLINE_HELI_RESERVE_ICON_PERCENT;
        hx = (int)GASOLINE_HELI_RESERVE_ICON_POS_X;
        hy = (int)GASOLINE_HELI_RESERVE_ICON_POS_Y;
        hsx = (int)(GASOLINE_HELI_RESERVE_ICON_SCALE_X * 100);
        hsy = (int)(GASOLINE_HELI_RESERVE_ICON_SCALE_Y * 100);

        step = 0;
        int stepVals[5] = {1, 5, 10, 20, 50};
        for (int i = 0; i < 5; ++i)
            if (stepVals[i] == GASOLINE_MENU_STEP) step = i;

        lastPct=pct; lastX=x; lastY=y; lastSX=sx; lastSY=sy;
        lastHPct=hpct; lastHX=hx; lastHY=hy; lastHSX=hsx; lastHSY=hsy;

        auto w = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y,760,GetTranslatedText("t_reserve_gas"));
        auto a = [save](){ modData->SaveSettings(); };

        auto st = w->AddIntRange(GetTranslatedText("t_step"), &step, 0, 4);
        st->onOptionChange->Add([a](){
            int v[5] = {1,5,10,20,50};
            if (step < 0) step = 0;
            if (step > 4) step = 4;
            GASOLINE_MENU_STEP = v[step];
            a();
        });

        w->AddText(GetTranslatedText("t_car"));
        auto en=w->AddIntRange("ON/OFF",&on,0,1);
        en->onOptionChange->Add([a](){ GASOLINE_RESERVE_ICON_ENABLED=on!=0; a(); });
        auto ep=w->AddIntRange(GetTranslatedText("t_reserve_percent"),&pct,0,100);
        ep->addBy=1;
        ep->onOptionChange->Add([stepApply,a](){ stepApply(&pct,&lastPct); GASOLINE_RESERVE_ICON_PERCENT=(float)pct; a(); });
        auto ix=w->AddIntRange(GetTranslatedText("t_position_x"),&x,-2000,4000);
        ix->addBy=1;
        ix->onOptionChange->Add([stepApply,a](){ stepApply(&x,&lastX); GASOLINE_RESERVE_ICON_POS_X=(float)x; a(); });
        auto iy=w->AddIntRange(GetTranslatedText("t_position_y"),&y,-2000,4000);
        iy->addBy=1;
        iy->onOptionChange->Add([stepApply,a](){ stepApply(&y,&lastY); GASOLINE_RESERVE_ICON_POS_Y=(float)y; a(); });
        auto isx=w->AddIntRange(GetTranslatedText("t_scale_x"),&sx,10,300);
        isx->addBy=1;
        isx->onOptionChange->Add([stepApply,a](){ stepApply(&sx,&lastSX); GASOLINE_RESERVE_ICON_SCALE_X=sx/100.0f; a(); });
        auto isy=w->AddIntRange(GetTranslatedText("t_scale_y"),&sy,10,300);
        isy->addBy=1;
        isy->onOptionChange->Add([stepApply,a](){ stepApply(&sy,&lastSY); GASOLINE_RESERVE_ICON_SCALE_Y=sy/100.0f; a(); });

        w->AddText(GetTranslatedText("t_aircraft"));
        auto hen=w->AddIntRange(GetTranslatedText("t_aircraft_on_off"),&hon,0,1);
        hen->onOptionChange->Add([a](){ GASOLINE_HELI_RESERVE_ICON_ENABLED=hon!=0; a(); });
        auto hep=w->AddIntRange(GetTranslatedText("t_aircraft_reserve_percent"),&hpct,0,100);
        hep->addBy=1;
        hep->onOptionChange->Add([stepApply,a](){ stepApply(&hpct,&lastHPct); GASOLINE_HELI_RESERVE_ICON_PERCENT=(float)hpct; a(); });
        auto hix=w->AddIntRange(GetTranslatedText("t_aircraft_position_x"),&hx,-2000,4000);
        hix->addBy=1;
        hix->onOptionChange->Add([stepApply,a](){ stepApply(&hx,&lastHX); GASOLINE_HELI_RESERVE_ICON_POS_X=(float)hx; a(); });
        auto hiy=w->AddIntRange(GetTranslatedText("t_aircraft_position_y"),&hy,-2000,4000);
        hiy->addBy=1;
        hiy->onOptionChange->Add([stepApply,a](){ stepApply(&hy,&lastHY); GASOLINE_HELI_RESERVE_ICON_POS_Y=(float)hy; a(); });
        auto hisx=w->AddIntRange(GetTranslatedText("t_aircraft_scale_x"),&hsx,10,300);
        hisx->addBy=1;
        hisx->onOptionChange->Add([stepApply,a](){ stepApply(&hsx,&lastHSX); GASOLINE_HELI_RESERVE_ICON_SCALE_X=hsx/100.0f; a(); });
        auto hisy=w->AddIntRange(GetTranslatedText("t_aircraft_scale_y"),&hsy,10,300);
        hisy->addBy=1;
        hisy->onOptionChange->Add([stepApply,a](){ stepApply(&hsy,&lastHSY); GASOLINE_HELI_RESERVE_ICON_SCALE_Y=hsy/100.0f; a(); });

        auto back=w->AddButton(GetTranslatedText("t_back_2"));
        back->onClick->Add([w](){ w->Close(); OpenTestMenu(); });
    };

    static int enabled, world, custom, marker, low, lowPct, heliLow, heliPct;
    enabled=GASOLINE_ENABLED?1:0; world=GASOLINE_SHOW_WORLD_BLIP?1:0; custom=GASOLINE_USE_CUSTOM_COLOR?1:0; marker=GASOLINE_SHOW_REFUEL_MARKER?1:0;
    low=GASOLINE_LOW_FUEL_WARNING?1:0; lowPct=(int)GASOLINE_LOW_FUEL_PERCENT; heliLow=GASOLINE_HELI_LOW_FUEL_WARNING?1:0; heliPct=(int)GASOLINE_HELI_LOW_FUEL_PERCENT;
    auto w=menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y,720,GetTranslatedText("t_gas_adjust"));
    auto en=w->AddIntRange(GetTranslatedText("t_gas_system_on_off"),&enabled,0,1);en->onOptionChange->Add([](){GASOLINE_ENABLED=enabled!=0;SyncConfigFromGlobals();});
    auto b=w->AddButton(GetTranslatedText("t_gasoline1_gas_bar"));b->onClick->Add([w,openBar](){w->Close();openBar();});
    auto i=w->AddButton(GetTranslatedText("t_icongasoline"));i->onClick->Add([w,openIcon](){w->Close();openIcon();});
    auto f=w->AddButton(GetTranslatedText("t_colored_bar"));f->onClick->Add([w,openFill](){w->Close();openFill();});
    auto r=w->AddButton(GetTranslatedText("t_reserve_gas"));r->onClick->Add([w,openReserve](){w->Close();openReserve();});
    auto m=w->AddIntRange(GetTranslatedText("t_refuel_marker"),&marker,0,1);m->onOptionChange->Add([save](){GASOLINE_SHOW_REFUEL_MARKER=marker!=0;save();});
    auto wb=w->AddIntRange(GetTranslatedText("t_world_blip"),&world,0,1);wb->onOptionChange->Add([save](){GASOLINE_SHOW_WORLD_BLIP=world!=0;save();});
    auto cc=w->AddIntRange(GetTranslatedText("t_custom_color"),&custom,0,1);cc->onOptionChange->Add([save](){GASOLINE_USE_CUSTOM_COLOR=custom!=0;save();});
    auto lw=w->AddIntRange(GetTranslatedText("t_low_fuel_warning"),&low,0,1);lw->onOptionChange->Add([save](){GASOLINE_LOW_FUEL_WARNING=low!=0;save();});
    auto lp=w->AddIntRange(GetTranslatedText("t_car_warning_percent"),&lowPct,0,100);lp->onOptionChange->Add([save](){GASOLINE_LOW_FUEL_PERCENT=(float)lowPct;save();});
    auto hl=w->AddIntRange(GetTranslatedText("t_aircraft_warning"),&heliLow,0,1);hl->onOptionChange->Add([save](){GASOLINE_HELI_LOW_FUEL_WARNING=heliLow!=0;save();});
    auto hp=w->AddIntRange(GetTranslatedText("t_aircraft_warning_percent"),&heliPct,0,100);hp->onOptionChange->Add([save](){GASOLINE_HELI_LOW_FUEL_PERCENT=(float)heliPct;save();});
    auto close=w->AddButton(GetTranslatedText("t_close_2"));close->onClick->Add([w,closeTest](){closeTest(w);});
}
