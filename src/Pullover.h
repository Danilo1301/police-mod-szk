#pragma once

#include "pch.h"
#include "Ped.h"
#include "Vehicle.h"

class Pullover {
public:
    static void Update();
    static void OnClickWidget();
    // true = pode abrir menu de abordagem (icone da mao / abordagem do painel)
    static void SetAllowOpenMenu(bool allow);

    static void TryPulloverFromVehicle();
    static void TryPulloverOnFoot();
    static void TryPulloverClosestVehicle();
    static void TryPulloverClosestPed(float maxDistance, bool requireInFront);
    static void TryPulloverClosestTarget(float maxDistance, bool requireInFront);
    static bool HasClosestTarget(float maxDistance, bool requireInFront);
    // Veiculo mais proximo a FRENTE do jogador (cone ~60 graus) ate maxDistance metros. Nao inicia abordagem.
    static Vehicle* FindVehicleInFront(float maxDistance);

    static void PulloverPed(Ped* ped);
    static void PulloverPed(Ped* ped, bool fromVehicle);
    static void FreePed(Ped* ped);

    static void PulloverVehicle(Vehicle* vehicle);
    static void PulloverVehicle(Vehicle* vehicle, bool fromVehicle);
    static void FreeVehicle(Vehicle* vehicle);

    static int FindAimingPed();

    static void OpenPedMenu(Ped* ped);
    static void OpenVehicleMenu(Vehicle* vehicle);
    static void OpenPassengerSelectMenu(Vehicle* vehicle);
    static void OpenPassengerPedMenu(Ped* ped, int vehicleRef);

    static void CallTowTruck(Vehicle* vehicle);
    static void AskVehicleToMoveToTheRight(Vehicle* vehicle);

    static void TeleportVehicleInFrontOfPlayer(Vehicle* vehicle);

    static void StartFriskVehicle(Vehicle* vehicle);
    static void MandarRevistarVehicle(Vehicle* vehicle);
    static void MandarRevistarPed(Ped* ped, bool silent = false); // silent: sem abrir o menu de itens (auto abordagem)
    static void StartAutoApproach(int pedRef);                    // V98: revista -> 10 s RG -> 10 s conversa aleatoria
    static void MandarAlgemarPed(Ped* ped);
    static void TeleportVehicleToPatio(Vehicle* vehicle);
};
