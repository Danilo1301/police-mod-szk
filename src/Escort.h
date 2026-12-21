#pragma once

#include "pch.h"

#include "Ped.h"
#include "Vehicle.h"
#include "PoliceVehicleData.h"

// Definidos em Escort.cpp
extern Ped* g_escortingPed;
extern Ped* g_carryingPed;
extern Ped* g_carryingPed2; // segundo ao tirar os dois

class Escort {
public:
    static void Update();
    static void OpenEscortWindow(Ped* ped);
    static void OpenCarryingPedOptions(Ped* ped);
    static void EscortPed(Ped* ped);
    static void OnPlayerEnterVehicle();
    static bool IsEscortingSomeone();
    static bool IsCarryingSomeone();
    static bool IsPedBeeingCarried(Ped* ped);
    static Vehicle* GetClosestOpenTrunk();
    static void OpenRemoveTrunkPedMenu(Vehicle* vehicle);
    static void RemoveTrunkPedAndCarry(Vehicle* vehicle);
    static void RemoveBothTrunkPedsAndCarry(Vehicle* vehicle);

    // Viatura pra conduzir
    static void OpenTransportSelectMenu(Ped* criminal);
    static void CallTransportVehicle(Ped* criminal); // abre menu de escolha
    static void CallAmbulanceTransport(Ped* patient); // resgate: ambulancia automatica
    static void SpawnTransportUnit(PoliceVehicleData* unit, Ped* criminal);
    static void OpenTransportVehicleMenu(Vehicle* vehicle);
    static void TransportTakeAndLeave(Vehicle* vehicle);
    static void TransportLeave(Vehicle* vehicle, bool hadSuspect);
};
