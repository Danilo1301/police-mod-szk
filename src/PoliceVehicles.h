#pragma once

#include "pch.h"

#include "PoliceVehicleData.h"
#include "Vehicle.h"

#include <map>
#include <vector>
#include <string>

class PoliceVehicles {
public:
    static std::vector<PoliceVehicleData> vehicles;
    static std::vector<PoliceVehicleData> helicopters;
    static std::vector<PoliceVehicleData> transportVehicles; // viatura pra conduzir
    static std::vector<PoliceVehicleData> imlVehicles;       // IML

    static std::map<int, PoliceVehicleData> trunkByModelId;

    static void Initialize();

    static void LoadVehiclesFromFolder(const std::string& folder, std::vector<PoliceVehicleData>& outVector);
    static void LoadUnitsFromFolder(const std::string& folder, const std::string& iniFileName,
                                    const std::string& sectionName, std::vector<PoliceVehicleData>& outVector);
    static void LoadTransportUnits(const std::string& folder, std::vector<PoliceVehicleData>& outVector);
    static void LoadTrunksFromFolder(const std::string& folder);
    static void ApplyTrunkDataToUnits();
    static void SaveTrunkConfig(int modelId, const PoliceVehicleData& data);

    static void EnsureDefaultTransportUnits();
    static void EnsureDefaultIMLUnits();

    static std::string GetTrunksFolder();
    static std::string GetTrunkIniPath(int modelId);
    static std::string GetTransportFolder();
    static std::string GetIMLFolder();

    static bool HasTrunkConfig(int modelId);

    // V228: aplica o remap (MultiRemap) numa viatura de conduzir/reforco/IML. Sem remaps no .ini usa "random".
    // Reaplica 2x depois (MultiRemap pode sobrescrever o remap logo apos a criacao do carro).
    static void ApplyUnitRemap(int carRef, const std::vector<std::string>& remaps);
};

inline bool IsModelAPoliceHelicopter(int modelId)
{
    return std::any_of(
        PoliceVehicles::helicopters.begin(),
        PoliceVehicles::helicopters.end(),
        [modelId](const PoliceVehicleData& u) {
            return u.vehicleModelId == modelId;
        }
    );
}

inline bool IsModelAPoliceVehicle(int modelId)
{
    return std::any_of(
        PoliceVehicles::vehicles.begin(),
        PoliceVehicles::vehicles.end(),
        [modelId](const PoliceVehicleData& u) {
            return u.vehicleModelId == modelId;
        }
    );
}

inline PoliceVehicleData* GetPoliceVehicleDataByModelId(int modelId)
{
    for (auto& u : PoliceVehicles::vehicles)
        if (u.vehicleModelId == modelId) return &u;
    for (auto& u : PoliceVehicles::helicopters)
        if (u.vehicleModelId == modelId) return &u;
    for (auto& u : PoliceVehicles::transportVehicles)
        if (u.vehicleModelId == modelId) return &u;
    for (auto& u : PoliceVehicles::imlVehicles)
        if (u.vehicleModelId == modelId) return &u;
    auto it = PoliceVehicles::trunkByModelId.find(modelId);
    if (it != PoliceVehicles::trunkByModelId.end())
        return &it->second;
    return nullptr;
}
