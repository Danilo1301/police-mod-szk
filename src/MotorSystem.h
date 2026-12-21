#pragma once

#include "pch.h"

// Widget para ligar/desligar o motor manualmente.
// Usa o mesmo opcode 0918 utilizado pelo sistema de gasolina.
class MotorSystem
{
public:
    static void Initialize();
    static void OnPlayerReady();
    static void OnVehicleRemoved(int ref);
    static void Update(float dtMs);
    static void LoadSettings();
    static void SaveSettings();
    static void OpenMenu();
    static void GroupGetPos(float& x, float& y);
    static void GroupSetPos(float x, float y);
    static void GroupSetSize(float s);
    static void GroupRecreate();

    // Forcado pela gasolina quando tanque zera (mantem OFF no map do motor)
    static void ForceEngineOff(int carRef);
    // true se o jogador pode ligar o motor (tem combustivel, se gasolina ligada)
    static bool CanStartEngine(int carRef);
};
