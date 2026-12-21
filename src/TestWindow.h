#pragma once

#include "pch.h"

class PoliceBase;

class TestWindow {
public:
    static void OpenWindow();
    static void OpenWidgetsMenu();
    static void OpenAuxFunctionsMenu();
    static void OpenReanimatePosMenu();
    static void OpenDelegaciaListMenu();
    static void OpenDelegaciaEditMenu(PoliceBase* base);
    static void OpenDelegaciaDeleteMenu(PoliceBase* base);
    static void OpenDelegaciaPosMenu(PoliceBase* base, int which);
    static void OpenDelegaciaIconMenu(PoliceBase* base);
    static void OpenHospitalListMenu();
    static void OpenGasStationListMenu();
    static void CleanupReanimatePreview();
    static void OpenWidgetConfigMenu(int which);
    static void OpenGroupMoveSelectMenu();
    static void OpenGroupMoveEditMenu(bool lights, bool lock, bool motor, bool seat, bool bg);
    static void TestEquip();
    // V223: configurar "mandar QTH" (prioridade de unidades no reforco)
    static void OpenQTHConfigMenu();
    static void OpenQTHUnitCategoryMenu();
    static void OpenQTHUnitList(bool aerial);
};
