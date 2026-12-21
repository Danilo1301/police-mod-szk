#pragma once

#include <memory>

struct AIPed {
public:
    int pedRef = -1;

    // "Token de vida": os ouvintes de evento (g_onPedLeaveVehicle etc.) nunca sao removidos e capturam "this".
    // Quando a IA e destruida (delete em AIController), o token vira false e o ouvinte antigo passa a ser ignorado
    // em vez de ler memoria ja liberada.
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    virtual ~AIPed();

    virtual void Start();
    virtual void Update();
};