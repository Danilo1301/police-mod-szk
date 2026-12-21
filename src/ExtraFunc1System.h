#pragma once

#include "pch.h"

// settingsextra.ini
// [extrafuncoes1]
// enabled = 0
// widget_x / widget_y / widget_size
// IDs = 0  ou  484,479,...

class ExtraFunc1System
{
public:
    static void Initialize();
    static void OnPlayerReady();
    static void Update(float dtMs);
    static void LoadSettings();
    static void SaveSettings();
    static void RecreateWidget();
    static void OpenConfigMenu();
    static void GroupGetPos(float& x, float& y);
    static void GroupSetPos(float x, float y);
    static void GroupSetSize(float s);
};
