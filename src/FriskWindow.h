#pragma once

#include "pch.h"
#include "Ped.h"
#include "Vehicle.h"

class FriskWindow {
public:
    static void OpenForPed(Ped* ped);
    // Auto abordagem (parceiro revista sozinho): mostra so o pop-up (painel) com os itens encontrados,
    // sem abrir menu e sem bloquear interacoes. Marca o individuo como revistado.
    static void ShowPedPopup(Ped* ped);
    // Revista de NPC: tira a arma da mao TEMPORARIAMENTE (nao tira do inventario) e devolve ao terminar a revista.
    static void TakeWeaponFromHand(Ped* ped);
    static void RestoreWeaponInHand(int pedRef);
    static void OpenForVehicle(Vehicle* vehicle);
    static void OpenSeizeForPed(Ped* ped);
    static void OpenSeizeForVehicle(Vehicle* vehicle);
};
