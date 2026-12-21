#pragma once

#include "pch.h"

// Sistema ambiente: roubo proximo (2 NPCs ja no mundo — vitima + criminoso)
// Controlado por [robbery_nearby] no settings.ini
class NearbyRobberySystem {
public:
    static void Initialize();
    static void Update();
    static void ClearActive(bool fromAbort = false);

    static bool IsActive();
    static bool IsBlockingOtherCallouts();
};
