#pragma once

#include "IModPolicia.h"
#include "IModPoliciaPullover.h"
#include "IModPoliciaDualPatrol.h"
#include "IModPoliciaFuel.h"

class ModPolicia : public IModPolicia, public IModPoliciaPullover, public IModPoliciaDualPatrol, public IModPoliciaFuel {
public:
    bool IsRadioOpen() override;
    bool IsMenuOpen() override;
    bool HasDualPatrolUnits() override;
    int GetDualPatrolVehicles(int* outHandles, int* outModels, int maxCount) override;

    bool HasPulloverTarget(float maxDistance, bool requireInFront) override;
    void TryPulloverFromController(float maxDistance, bool requireInFront) override;

    int GetDualPatrolEscortHandles(int* outHandles, int maxCount) override;

    int GetFuelInterfaceVersion() override;
    bool GetFuelHudInfo(float* outPercent) override;
    void SetExternalFuelHud(bool external) override;
};

extern IModPolicia* modPolicia;
