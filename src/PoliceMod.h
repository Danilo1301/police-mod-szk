#pragma once

#include "pch.h"

class PoliceMod {
public:
    PoliceMod();

    void OnModPreLoad();
    void OnModLoad();
    void OnGameUpdate();
    void OnFirstUpdate();
    void OnPlayerReady();
    void CreateWidgets();
    static void RecreateWidgets();
};

extern PoliceMod* policeMod;