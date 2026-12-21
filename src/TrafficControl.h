#pragma once

#include "pch.h"

// Sessao apenas: default OFF ao abrir o jogo. Nao salva no ini.
// ON = sem spawn novo + peds comuns parados + carros comuns com motor desligado (0918).
// Nao aplica a: player, parceiros, blip, criminosos, viaturas do mod, policia/IML/resgate.
class TrafficControl {
public:
    static void Update();
    static void SetEnabled(bool enabled);
    static bool IsEnabled();

    // V198: "Reduzir velocidade" - trafego comum a 5 km/h, sem acelerar por tiros/panico.
    // Sessao apenas (default OFF). Nao afeta player, parceiros, viaturas do mod, emergencia nem criminosos em fuga.
    static void SetSlowEnabled(bool enabled);
    static bool IsSlowEnabled();

    // Veiculos que o controle de transito NUNCA congela (ex.: carros de uma ocorrencia em andamento)
    static void AddExemptVehicle(int carRef);
    static void ClearExemptVehicles();
};
