#pragma once

#include "pch.h"

// Controlador de giroflex no mod Policia (UI apenas + emergencia).
// Texturas: assets/giroflex/
class GiroflexPanelSystem
{
public:
    static void Initialize();
    static void OnPlayerReady();
    static void Update(float dtMs);
    static void LoadSettings();
    static void SaveSettings();

    static void OpenMainConfigMenu();   // Testes > Giroflex
    static void OpenWidgetConfigMenu(); // Widgets > widget painel
    static void OpenControllerConfigMenu();
    static void OpenIconListMenu();
    static void OpenIconConfigMenu(int iconIndex);
    static void OpenGroupIconsSelectMenu();
    static void OpenGroupIconsEditMenu();

    static void SetWidgetMenuReturn(int v); // 0=Widgets 1=Giroflex menu
    static void TogglePanel();
    static void ClosePanel();
};
