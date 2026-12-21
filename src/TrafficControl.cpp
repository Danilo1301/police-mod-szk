#include "TrafficControl.h"
#include "CleoFunctions.h"
#include "Vehicles.h"
#include "BackupUnits.h"
#include "DualPatrol.h"
#include "Chase.h"
#include <set>

static bool s_enabled = false;
static bool s_densityApplied = false;
static int s_accumMs = 0;
static std::set<int> s_frozenCarRefs;
static std::set<int> s_exemptCarRefs;

static const float FREEZE_RADIUS = 120.0f;

// V198 - Reduzir velocidade
static bool s_slowEnabled = false;
static int s_slowAccumMs = 0;
static std::set<int> s_slowedCarRefs;
static const float SLOW_RADIUS = 250.0f;
static const int SLOW_INTERVAL_MS = 100;
static const float SLOW_SPEED_MS = 1.39f;      // 5 km/h
static const float SLOW_TRIGGER_MS = 1.5f;     // so mexe se passar disso (evita tremer parado)
static const int FREEZE_INTERVAL_MS = 400;

static bool IsEmergencyModel(int modelId)
{
    // Ambulancia / IML / bombeiros / policia comuns
    switch (modelId)
    {
    case 416: // Ambulance
    case 407: // Firetruck
    case 544: // Firetruck LA
    case 408: // Trashmaster (alguns mods usam util)
    case 525: // Towtruck
    case 428: // Securicar
    case 427: // Enforcer
    case 490: // FBI Rancher
    case 528: // FBI Truck
    case 523: // HPV1000
    case 596: case 597: case 598: case 599: // Police
    case 601: // S.W.A.T. van
    case 442: // Romero (funeraria / IML em alguns packs)
    case 420: case 438: // Taxi (nao emergency, mas nao trava se for unidade do mod)
        return true;
    default:
        return false;
    }
}

static bool IsProtectedVehicle(Vehicle* veh)
{
    if (!veh || !Vehicles::IsValid(veh) || !CAR_DEFINED(veh->ref))
        return true;

    // Viatura do jogador
    if (veh->ref == g_lastPlayerVehicle) return true;

    // Carros de uma ocorrencia em andamento (ex.: emboscada)
    if (s_exemptCarRefs.count(veh->ref)) return true;

    // Marcadas pelo mod (backup / dual / conduzir)
    if (veh->flags.isBackup || veh->flags.isDualPatrol || veh->flags.isTransportUnit)
        return true;

    // Modelos de emergencia
    int modelId = GET_CAR_MODEL(veh->ref);
    if (IsEmergencyModel(modelId))
        return true;

    for (auto* v : BackupUnits::backupVehicles)
    {
        if (v == veh) return true;
    }
    for (auto* v : DualPatrol::escortVehicles)
    {
        if (v == veh) return true;
    }

    // Parceiros do jogador: se algum dono e do grupo do player, nao trava
    auto owners = veh->GetOwners();
    for (int oref : owners)
    {
        if (oref > 0 && ACTOR_DEFINED(oref))
        {
            // motorista/passageiro com AI de emergencia ja marcado como owner do backup
            // se o carro tem policeVehicleData, e viatura do mod
            if (veh->policeVehicleData)
                return true;
        }
    }
    if (veh->policeVehicleData)
        return true;

    return false;
}

static void ApplyDensityStopSpawn()
{
    SET_PED_DENSITY_MULTIPLIER(0.0f);
    SET_CAR_DENSITY_MULTIPLIER(0.0f);
    s_densityApplied = true;
}

static void RestoreDensity()
{
    SET_PED_DENSITY_MULTIPLIER(1.0f);
    SET_CAR_DENSITY_MULTIPLIER(1.0f);
    s_densityApplied = false;
}

static void FreezeNearby()
{
    auto playerPos = GetPlayerPosition();

    // Loop focado estritamente em veículos do mapa, ignorando peds globais
    for (auto& pair : Vehicles::GetVehiclesMap())
    {
        Vehicle* veh = pair.second;
        if (!veh || !Vehicles::IsValid(veh) || !CAR_DEFINED(veh->ref)) continue;
        
        if (IsProtectedVehicle(veh))
        {
            FREEZE_CAR_POSITION(veh->ref, false);
            continue;
        }

        auto pos = veh->GetPosition();
        if (distanceBetweenPoints(pos, playerPos) > FREEZE_RADIUS) continue;

        SET_CAR_MAX_SPEED(veh->ref, 0.0f);
        CAR_TURN_OFF_ENGINE(veh->ref);
        FREEZE_CAR_POSITION(veh->ref, true);
        s_frozenCarRefs.insert(veh->ref);
    }
}

static void UnfreezeAllKnown()
{
    for (auto& pair : Vehicles::GetVehiclesMap())
    {
        Vehicle* veh = pair.second;
        if (!veh || !Vehicles::IsValid(veh) || !CAR_DEFINED(veh->ref)) continue;

        FREEZE_CAR_POSITION(veh->ref, false);

        if (s_frozenCarRefs.count(veh->ref) && !IsProtectedVehicle(veh))
        {
            SET_CAR_ENGINE_OPERATION(veh->ref, true);
            SET_CAR_MAX_SPEED(veh->ref, 25.0f);
            SET_CAR_TRAFFIC_BEHAVIOUR(veh->ref, DrivingMode::StopForCars);

            int driverPed = GET_DRIVER_OF_CAR(veh->ref);
            if (driverPed != 0 && ACTOR_DEFINED(driverPed))
            {
                CLEAR_ACTOR_TASK(driverPed);
            }
        }
    }
    s_frozenCarRefs.clear();
}

// Criminoso em fuga / carro de ocorrencia nunca e reduzido
static bool IsSlowExempt(Vehicle* veh)
{
    if (IsProtectedVehicle(veh)) return true;
    if (veh->flags.isDrivingAway || veh->flags.isNearbyStolenTarget) return true;
    if (Chase::IsVehicleRunningFromCops(veh)) return true;
    return false;
}

static void SlowNearby()
{
    auto playerPos = GetPlayerPosition();

    for (auto& pair : Vehicles::GetVehiclesMap())
    {
        Vehicle* veh = pair.second;
        if (!veh || !Vehicles::IsValid(veh) || !CAR_DEFINED(veh->ref)) continue;
        if (IsSlowExempt(veh)) continue;

        auto pos = veh->GetPosition();
        if (distanceBetweenPoints(pos, playerPos) > SLOW_RADIUS) continue;

        int ref = veh->ref;

        // Limite do piloto automatico + tira o "motorista louco" (panico por tiro/colisao/atropelamento)
        SET_CAR_MAX_SPEED(ref, SLOW_SPEED_MS);
        SET_CAR_TO_NORMAL_DRIVER(ref);
        s_slowedCarRefs.insert(ref);

        // Trava a velocidade real: panico/tiros nao conseguem acelerar acima de 5 km/h
        float speed = CAR_SPEED(ref);
        if (speed > SLOW_TRIGGER_MS)
        {
            if (speed > 4.0f)
                SET_CAR_FORWARD_SPEED(ref, speed * 0.8f);   // freada suave a partir de velocidade alta
            else
                SET_CAR_FORWARD_SPEED(ref, SLOW_SPEED_MS);
        }
    }
}

static void RestoreSlowKnown()
{
    for (int ref : s_slowedCarRefs)
    {
        if (ref <= 0 || !CAR_DEFINED(ref)) continue;
        SET_CAR_MAX_SPEED(ref, 25.0f);
    }
    s_slowedCarRefs.clear();
}

void TrafficControl::SetSlowEnabled(bool enabled)
{
    if (s_slowEnabled == enabled) return;
    s_slowEnabled = enabled;
    s_slowAccumMs = 0;
    if (enabled)
        SlowNearby();
    else
        RestoreSlowKnown();
}

bool TrafficControl::IsSlowEnabled()
{
    return s_slowEnabled;
}

void TrafficControl::SetEnabled(bool enabled)
{
    if (s_enabled == enabled) return;
    s_enabled = enabled;
    if (enabled)
    {
        ApplyDensityStopSpawn();
        FreezeNearby();
    }
    else
    {
        RestoreDensity();
        UnfreezeAllKnown();
    }
}

void TrafficControl::AddExemptVehicle(int carRef)
{
    if (carRef > 0) s_exemptCarRefs.insert(carRef);
}

void TrafficControl::ClearExemptVehicles()
{
    s_exemptCarRefs.clear();
}

bool TrafficControl::IsEnabled()
{
    return s_enabled;
}

void TrafficControl::Update()
{
    if (s_slowEnabled)
    {
        s_slowAccumMs += (int)menuSZK->deltaTime;
        if (s_slowAccumMs >= SLOW_INTERVAL_MS)
        {
            s_slowAccumMs = 0;
            SlowNearby();
        }
    }

    if (!s_enabled) return;
    if (!s_densityApplied)
    {
        ApplyDensityStopSpawn();
    }
    s_accumMs += (int)menuSZK->deltaTime;
    if (s_accumMs < FREEZE_INTERVAL_MS) return;
    s_accumMs = 0;
    FreezeNearby();
}
