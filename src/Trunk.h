#pragma once

#include <vector>
#include <unordered_map>
#include <string>

// Veiculo em edicao de porta-malas (-1 = nenhum)
extern int g_trunkEditingVehicleRef;

class Trunk {
public:
    int vehicleRef = 0;
    std::vector<int> pedsInside;
    // Offset X e rotacao FIXOS por ped (nao recalcula por indice ao tirar o outro)
    std::unordered_map<int, float> pedFixedOffsetX;
    std::unordered_map<int, float> pedFixedSeatRot;

    Trunk(int vehicleRef);

    void AddPedToTrunk(int pedRef);
    void RemoveAllPeds(bool silent = false);
    void RemovePed(int pedRef, bool silent = false);
    void CreatePreviewPeds();
    void UpdatePreviewPeds();
    void CheckForNulls();
    void ApplySeatHeadings(); // reaplica rotacao (usa valores fixos por ped)
    int GetCapacity();                 // 1 se "apenas um ocupante", senao 2
    std::string GetAnimName();         // animacao configurada para ESTE veiculo
    void RefreshSeats(); // re-prenda mantendo posicao fixa de cada ped

    std::vector<int> GetPedsInTrunk() { return pedsInside; }
    bool HasPedsInside() { return !pedsInside.empty(); }

    static void OpenCustomizeMenu(int vehicleRef);
    static void EndTrunkEdit(int vehicleRef);
};
