#pragma once

#include "pch.h"

// Widgets independentes de farol e trava das portas.
// [lights] e [lockdoor] ficam em settingsextra.ini.
class LightsLockDoorSystem
{
public:
    static void Initialize();
    static void OnPlayerReady();
    static void Update(float dtMs);
    static void LoadSettings();
    static void SaveSettings();
    static void OpenLightsMenu();
    static void OpenLockDoorMenu();
    static void GroupGetLightsPos(float& x, float& y);
    static void GroupSetLightsPos(float x, float y);
    static void GroupSetLightsSize(float s);
    static void GroupGetLockPos(float& x, float& y);
    static void GroupSetLockPos(float x, float y);
    static void GroupSetLockSize(float s);
};
