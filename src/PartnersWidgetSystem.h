#pragma once
#include "pch.h"

// Widget parar/seguir parceiros — so aparece com parceiro spawnado
class PartnersWidgetSystem
{
public:
    static void Initialize();
    static void OnPlayerReady();
    static void Update(float dtMs);
    static void LoadSettings();
    static void SaveSettings();
    static void RecreateWidget();
    static void OpenConfigMenu();
    // Menu de teste "Parceiros" (final do menu de testes): Widget + Extras (parceiro sair da viatura)
    static void OpenTestPartnersMenu();
    static void OpenExtrasMenu();
    static void GroupGetPos(float& x, float& y);
    static void GroupSetPos(float x, float y);
    static void GroupSetSize(float s);
};
