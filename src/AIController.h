#pragma once

#include "pch.h"

#include "Vehicle.h"
#include "AIVehicle.h"
#include "Ped.h"
#include "AIPed.h"

class AIController {
public:
    static std::map<Vehicle*, AIVehicle*> vehicleAIs;
    static std::map<Ped*, AIPed*> pedsAI;

    static void AddAIToVehicle(Vehicle* vehicle, AIVehicle* ai);
    static void RemoveAIsFromVehicle(Vehicle* vehicle);

    static void AddAIToPed(Ped* ped, AIPed* ai);
    static void RemoveAIsFromPed(Ped* ped);
    static void DetachPed(Ped* ped); // ~Ped: solta a IA do ped e apaga so no proximo Update (nunca no meio de ai->Update)
    static std::vector<AIPed*> aiGraveyard;

    static void Update();
};