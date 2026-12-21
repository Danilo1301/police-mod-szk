#pragma once

#include "pch.h"

// settingsextra.ini em mods/data/policeModSZK/
// [seatbelt]
// Seatbelt = 0/1
// IDs = 0  ou  490,538,...
// automatic seatbelt = 0/1
// time automatic seatbelt = 3000
// icon_x / icon_y  (padrao = posicao da barra de gasolina)
// widget_x / widget_y (offset do botao ao lado do radio; 0,0 = padrao)
// menu_step = 1|5|10|20|50

class SeatbeltSystem
{
public:
    static void Initialize();
    static void OnPlayerReady();
    static void Update(float dtMs);
    static void LoadSettings();
    static void SaveSettings();
    static void OpenExtrasMenu();
    static void OpenSeatbeltMenu();
    static void GroupGetPos(float& x, float& y);
    static void GroupSetPos(float x, float y);
    static void GroupSetSize(float s);
};
