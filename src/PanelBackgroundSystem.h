#pragma once

#include "pch.h"

// Fundo ilustrativo atras dos widgets de luz / porta / farol (motor).
// Textura: assets/extras/panel_background.png
class PanelBackgroundSystem
{
public:
    static void Initialize();
    static void OnPlayerReady();
    static void Update(float dtMs);
    static void LoadSettings();
    static void SaveSettings();
    static void Recreate();
    static void OpenConfigMenu();
    static void GroupGetPos(float& x, float& y);
    static void GroupSetPos(float x, float y);
    static void GroupSetSize(float s);
};
