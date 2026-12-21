#pragma once

#include "pch.h"

#include "Vehicle.h"

class Chase {
public:
    static std::vector<Vehicle*> vehiclesInChase;

    static void Update();

    static void StartChaseWithVehicle(Vehicle* vehicle);
    static void OnVehicleDestroyed(Vehicle* vehicle); // chamado pelo ~Vehicle: tira o ponteiro da lista
    static void AbortChase();
    static void PruneInvalid(); // tira da lista veiculos invalidos/sem ocupantes que fugiram
    static bool IsVehicleRunningFromCops(Vehicle* vehicle);
};