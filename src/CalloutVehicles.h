#pragma once

#include "pch.h"
#include <vector>

// Veiculos de ocorrencias (fuga / roubado localizado etc.)
// Arquivo: mods/data/policeModSZK/data/police_vehicles/vehicles_callout/vehiclescallouts.ini
// Um ID por linha. Editavel pelo usuario.
class CalloutVehicles {
public:
    static void Initialize();
    static void Reload();
    // Sorteia um modelId da lista (se so 1, sempre esse)
    static int GetRandomVehicleModelId();
    static const std::vector<int>& GetAllIds();
};
