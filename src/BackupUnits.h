#pragma once

#include "pch.h"

#include "PoliceVehicles.h"
#include "Vehicle.h"
#include "AudioCollection.h"

struct RoadName
{
    AudioVariationGroup* audioGroup;
    CVector position;
};

class BackupUnits {
public:
    static std::vector<Vehicle*> backupVehicles;

    static void Initialize();
    static void InitializeRoads();
    static void Update();
    static void OnPostDrawRadar();
    static void CheckIfVehiclesAreValid();
    static bool SendQTH();   // false = sem suspeitos (nada enviado)
    static void PlayRoadName();
    static void SpawnBackupUnit(PoliceVehicleData* unit);
    static void SpawnRandomBackupUnit();
    static void SpawnHelicopterBackup();
    static void AddVehicleAsBackup(Vehicle* vehicle, bool recreatePeds);
    static PoliceVehicleData* GetRandomUnitByChance(std::vector<PoliceVehicleData>& units);
    static void OpenSpawnBackupMenu();              // V223: menu de categorias (Viatura / Aereo)
    static void OpenSpawnBackupList(bool aerial);   // V223: lista da categoria escolhida
    // V223: prioridade do QTH (menu de testes)
    static std::string GetUnitKey(const PoliceVehicleData& unit);
    static bool IsQTHPriorityUnit(const PoliceVehicleData& unit);
    static void SetQTHPriorityUnit(const PoliceVehicleData& unit, bool enabled);
    static void BuildQTHPriorityQueue();
    // V228: "Enviar QTH" chama VARIAS viaturas de reforco na hora (independe do Auto backup), uma por vez
    static void StartQTHBurst();
    static void UpdateQTHBurst();
    static void SpawnMedicUnit(CVector position);
    static void SpawnIMLUnit(CVector position);
    static void SpawnIMLUnit(CVector position, PoliceVehicleData* unit);
    static void OpenIMLSelectMenu();
    static void SpawnFiremenUnit(CVector position);
    static void SpawnStaticEmergencyNearVictim();
    static void SpawnStaticEmergencyNearVictim(CVector victimPos);
    static void DismissStaticEmergency();
    // Viatura no local so com giroflex (sem sirene) - como guincho
    static void RegisterStaticGiroflexCar(int carRef);
    static void UpdateStaticEmergencySirens();
    // Carro (ex.: guincho) so com giroflex, sem sirene, reaplicado todo frame enquanto existir
    static void AddGiroflexOnlyCar(int carRef);
    static void AddGiroflexOnlyCar(int carRef, bool withSiren);
    static void UpdateGiroflexOnlyCars();
    // Apos guincho levar veiculo: reforco sobe e vai embora (nao segue player)
    static void DismissBackupAfterTow();
    static int GetStaticEmergencyVehicles(int* outHandles, int* outModels, int maxCount);
};
