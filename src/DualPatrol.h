#pragma once

#include "pch.h"
#include "Vehicle.h"
#include "PoliceVehicleData.h"
#include <vector>
#include <map>

// Comboio / Apoio — viaturas com CAR_FOLLOW_CAR; heli com FOLLOW ou ORBIT (portado do mod antigo).
class DualPatrol {
public:
    static std::vector<Vehicle*> escortVehicles;

    static int selectedVehicleIndex;
    static int selectedHeliIndex;
    static float followDistance;
    static bool showBlips;
    static bool autoPosition;        // posicionamento automatico: viaturas nascem uma atras da outra atras do jogador
    static bool followOnFoot;        // seguir a pe quando jogador desce (config do menu/ini)
    static int selectedOccupants;      // 1..4 policiais na viatura
    static int selectedSkinIndex;      // indice da farda (backup_peds.ini / skins)
    static int selectedRemapIndex;     // 0=Padrao, 1=Aleatorio, 2+=remap do MultiRemap
    static int selectedHeliRemapIndex;

    // Menu heli (igual antigo, adaptado)
    static int selectedHeliMode;       // 0=follow, 1=orbit, 2=orbit lock
    static int selectedHeliHeight;     // 50..150 ou 999=variavel
    static int selectedHeliRadius;     // 10..150 ou 999=variavel
    static int selectedHeliSpeed;      // 10..200
    static int selectedHeliAngle;      // 0..60 step 5 (bank)
    static int selectedHeliDirection;  // 0=anti-horario, 1=horario

    // Auto Heli pós-ocorrência
    static bool autoHeliEnabled;
    static int autoHeliOrbitSeconds;   // 5..20 step 5 (tempo orbitando antes de ir embora)

    static void Initialize();
    static void Update(int dt);
    static void LoadSettings();
    static void SaveSettings();

    static void CreateMenu();
    static void CreateHeliMenu();

    // {modelo, nome} de backup_vehicles.ini ou backup_helicopters.ini, em ordem de ID
    static std::vector<std::pair<int, std::string>> ListBackupVehicles(bool helicopters);
    static void SetPlayerCar(int carRef); // ultima viatura do jogador (referencia do spawn do comboio)
    static void SpawnEscortUnit(PoliceVehicleData* unit, bool forceHelicopter = false);
    static void SpawnEscortHeli(PoliceVehicleData* unit);
    // Orbit lock fixo em coordenada (assalto a banco etc.)
    static void SpawnOrbitLockHeliAt(CVector center, int vehicleModelId, int heightMenu, int radiusMenu, int speedMenuOrVar, int angleDeg, bool clockwise);
    static void StartBankHeliLeave();
    // Move o centro da orbita da aguia da ocorrencia (ex.: acompanhar o carro de fuga). No-op se nao houver aguia ativa.
    static void SetBankHeliOrbitCenter(CVector center);
    static void SpawnAutoHeliAfterCallout();
    static void RemoveAll();
    static void RemoveVehiclesOnly();
    static void RemoveHelisOnly();
    static bool HasAnyUnit();
    // true se existe helicoptero de apoio vivo (comboio/apoio, Aguia chamada pelo radio, Aguia de ocorrencia).
    // Enquanto true, criminoso em fuga/inconsciente NAO some por distancia.
    static bool HasActiveSupportHeli();

    static void CheckIfVehiclesAreValid();
    // Lista pronta de handles das viaturas/helis de apoio para o LightsFuncs (refeita a cada 250 ms no Update).
    // Quem le (LightsFuncs) so copia ate 32 inteiros: sem opcode, sem varrer vetor, sem mexer em Vehicle*.
    static void RefreshHandleSnapshot();
    static int  GetHandleSnapshot(int* out, int maxCount);
    static void UpdateSirenSync();
    // true = helicoptero (Aguia/favela/orbit/qualquer modelo de heli): nunca entra na integracao de sirene/luzes
    static bool IsHeliUnit(Vehicle* v);

    // Widget parceiros: parar/seguir comboio e helicopteros
    static bool unitsPaused;
    static void SetUnitsPaused(bool paused);
};
