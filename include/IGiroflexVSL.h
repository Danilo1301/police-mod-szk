#pragma once

// Interface version: 3.6.0
// 3.4.0: HasModelInfo, ToggleGiroflex, GetVehiclePrevLightsState
// 3.5.0: lights/siren/horn/slot/pattern
// 3.6.0: Horn2, panel near distance, sound panel enable flag

class IGiroflexVSL {
public:
    virtual bool HasModelInfo(int modelId) = 0;
    virtual void ToggleGiroflex(int hVehicle) = 0;
    virtual bool GetVehiclePrevLightsState(int hVehicle) = 0;

    virtual void SetLights(int hVehicle, bool on) = 0;
    virtual void SetSiren(int hVehicle, bool on) = 0;
    virtual void NextSiren(int hVehicle) = 0;
    virtual void PrevSiren(int hVehicle) = 0;
    virtual int GetSirenIndex(int hVehicle) = 0;
    virtual int GetSirenCount(int hVehicle) = 0;
    virtual void SetHorn(int hVehicle, bool on) = 0;
    virtual void AdvancePattern(int hVehicle, int switchId) = 0;
    virtual bool HasLightSlot(int hVehicle, int slotId) = 0;
    virtual bool IsLightSlotOn(int hVehicle, int slotId) = 0;
    virtual void ToggleLightSlot(int hVehicle, int slotId) = 0;
    virtual void SyncPatternsComboio(int hVehicle) = 0;

    // 3.6
    virtual void SetHorn2(int hVehicle, bool on) = 0;
    virtual float GetPanelNearDistance() = 0;
    virtual bool IsSoundPanelEnabled() = 0;
};
