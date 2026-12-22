#pragma once

#include "pch.h"
#include <vector>
#include <map>
#include <string>

class Checkpoint;

struct RefuelPoint
{
    CVector position;
    float baseRadius = 4.5f; // raio original (antes do ajuste de tamanho em %)
    float radius = 4.5f;     // raio em uso (baseRadius * GAS_CIRCLE_SCALE)
    Checkpoint* checkpoint = nullptr;
};

struct GasStation
{
    std::string displayName;  // nome mostrado nos menus
    std::string fileName;     // ex.: gas_station_1.ini (em data/gas_stations)
    bool saved = false;       // ja existe em disco
    std::string iconFile;     // icone em assets/map (vazio = gas_station.png padrao)

    CVector basePosition = CVector(0, 0, 0);
    // refuel1..4 do .ini (0,0,0 = nao definido). O editor do menu mexe no refuel1 ("Abastecer").
    CVector refuelPos[4] = { CVector(0, 0, 0), CVector(0, 0, 0), CVector(0, 0, 0), CVector(0, 0, 0) };
    std::vector<RefuelPoint> points; // pontos ativos (derivados de refuelPos / basePosition)
};

class GasolineSystem
{
public:
    static void Initialize();
    static void Update(float dt);
    static void OnDraw();
    static void OnPostDrawRadar();
    static void OnVehicleRemoved(int vehicleRef);

    static bool IsEnabled();
    // Usado pelo MotorSystem: tanque vazio = nao liga motor
    static float GetFuelPercent(int vehicleRef);
    static void OpenTestMenu();
    static void OpenCreditosMenu();
    static void ForceRefuelFromTest();
    static void SyncConfigFromGlobals();
    // UI de abastecimento só é criada após o MenuSZK/Frontend estar pronto.
    static void OnPlayerReady();

    // Editor de postos (menu de testes > Definir posto de gasolina)
    static int GetStationCount();
    static GasStation* GetStationByIndex(int index);
    static GasStation* GetOrCreatePendingStation();
    static void ApplyStationPositions(GasStation* st); // refaz os pontos de abastecimento
    static GasStation* FindNearestStation(CVector from, float radius);
    static void DeleteStation(GasStation* st);
    static void SaveStation(GasStation* st);
    static void ApplyCircleSettings(); // raio (%) e esconder circulo vermelho em todos os postos

    // Integracao com o VitalsSurvivalTW (interface "ModPoliciaFuel", ver IModPoliciaFuel.h)
    // GetHudFuelInfo: true se o medidor esta sendo mostrado agora (jogador num veiculo); outPercent = 0..1
    static bool GetHudFuelInfo(float& outPercent);
    // SetExternalHud(true): outro mod desenha a gasolina -> esconde barra, fundo, icone e icone de reserva (batimento de ~2 s)
    static void SetExternalHud(bool external);
    static bool IsExternalHud();

private:
    static void RebuildPoints(GasStation* st);
    static void LoadConfig();
    static void LoadStations();
    static void CreateBarUI();
    static void UpdateBarUI(float percent, bool inVehicle, int displayVehicleRef = 0, bool aircraftRefuelingFromTruck = false);
    static void EnsureFuelForVehicle(int vehicleRef);
    static void ConsumeFuelMoving(int vehicleRef, float distanceMeters);
    static void ConsumeFuelIdle(int vehicleRef, float dtMs);
    static bool IsAircraftModel(int modelId);
    static bool IsAircraft(int vehicleRef);
    static void EnsureFuelForAircraft(int vehicleRef);
    static void ConsumeAircraftFuelMoving(int vehicleRef, float distanceMeters);
    static void ConsumeAircraftFuelIdle(int vehicleRef, float dtMs);
    static float GetAircraftFuelPercent(int vehicleRef);
    static int FindAircraftNearFuelTruck(int truckRef);
    static bool IsNearFuelTruck(int vehicleRef);
    static void UpdateAircraftRefuelLogic(int aircraftRef, float dtMs);
    static void UpdateRefuelLogic(int vehicleRef, float dtMs);
    static void OpenRefuelMenu(bool refueling);
    static void CloseRefuelMenu(bool dismissedByUser);
    static void StartRefueling();
    static void StopRefueling();
    static void UpdateLowFuelWarning(int vehicleRef, float percent, bool aircraft);
    static void UpdateAircraftReserveSound(int vehicleRef, float percent);
    static bool IsPlayerAtRefuelPoint(int vehicleRef);
    static void CreateRefuelWidget();
    static void UpdateRefuelWidget(int targetVehicle, bool available);
    static void HideRefuelWidget();

    // estado lido pelo VitalsSurvivalTW (preenchido em UpdateBarUI)
    static float s_hudPct;
    static bool s_hudShow;
    static long long s_hudTickMs;       // quando UpdateBarUI rodou pela ultima vez
    static long long s_extHudUntilMs;   // gasolina externa vale ate este instante (0 = desligada)

    static bool s_enabled;
    static bool s_initialized;
    static bool s_uiCreated;

    static float s_barPosX, s_barPosY, s_barWidth, s_barHeight; // fundo (gasoline1)
    static float s_fillPosX, s_fillPosY; // fill colorido (posição independente)
    static float s_iconPosX, s_iconPosY, s_iconSize;
    static float s_fillScaleX, s_fillScaleY;
    static float s_iconScaleX, s_iconScaleY;
    static float s_reservePosX, s_reservePosY, s_reserveScaleX, s_reserveScaleY;
    static float s_reserveHeliPosX, s_reserveHeliPosY, s_reserveHeliScaleX, s_reserveHeliScaleY;
    static float s_bgScaleX, s_bgScaleY;
    static bool s_useCustomColor;
    static int s_customR, s_customG, s_customB;
    static float s_litersPer1000m, s_tankCapacity, s_secondsPer10Liters, s_idleLitersPerMin;
    static int s_menuStep;

    // créditos
    static bool s_creditosEnabled;
    static float s_creditosPosX, s_creditosPosY, s_creditosSize;
    static int s_creditosMenuStep;
    static mszk::ITexture* s_creditosTexture;
    static ui::Box* s_creditosHud;
    static bool s_showRefuelMarker;
    static bool s_showBorder;
    static bool s_showIcon;
    static bool s_showWorldBlip;
    static mszk::ITexture* s_reserveIconTexture;
    static ui::Box* s_reserveIconHud;
    static bool s_reserveIconTestMode;
    static std::map<int, bool> s_lowFuelWarned;
    static std::map<int, bool> s_aircraftReserveSoundWarned;

    static mszk::ITexture* s_barTexture;
    static mszk::ITexture* s_fillTexture;
    static mszk::ITexture* s_iconTexture;
    static mszk::ITexture* s_mapIconTexture;

    static ui::Box* s_barBg;
    static ui::Box* s_barFill;
    static ui::Box* s_barMask; // não usado (estilo vida)
    static ui::Box* s_iconHud;

    static std::vector<GasStation*> s_stations;
    static std::map<int, float> s_fuel;
    static std::map<int, float> s_aircraftFuel;
    static int s_refuelTargetVehicle;

    static CVector s_lastPlayerPos;
    static bool s_hasLastPos;

    static bool s_refuelMenuOpen;
    static bool s_isRefueling;
    static bool s_refuelDismissed; // fechou manualmente: so volta ao sair e reentrar
    static bool s_forceRefuel; // abastecer pelo menu de teste
    static bool s_wasAtPump;
    static mszk::IWindow* s_refuelWindow;
    static mszk::IWidget* s_refuelWidget;
    static int s_refuelWidgetVehicle;
};
