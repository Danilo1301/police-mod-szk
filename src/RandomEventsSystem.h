#pragma once

#include "pch.h"

// Eventos aleatorios ambientes (so em servico, modo policial):
//  1) Dois NPCs em uma moto fugindo da policia apos roubar outro NPC
//  2) NPC comeca a correr quando a viatura chega a 30 m dele
//  3) NPC comeca a atirar na viatura
// Controlado por [random_events] no settings.ini
class RandomEventsSystem {
public:
    static void Initialize();
    static void Update();
    static void ClearActive(bool silent = true);
    static bool IsActive();
};
