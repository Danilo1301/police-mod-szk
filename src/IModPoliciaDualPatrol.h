#pragma once

// Interface opcional: viaturas do DualPatrol (comboio/apoio) para o LightsFuncs.
// Registrada como "ModPoliciaDualPatrol" (separada da "ModPolicia" de proposito:
// versoes antigas do Mod Policia nao tem esta interface e o LightsFuncs simplesmente nao a encontra = sem crash).

class IModPoliciaDualPatrol {
public:
    // Preenche outHandles com os handles das viaturas do DualPatrol (carros E helicopteros de apoio).
    // NAO inclui veiculos estaticos de emergencia (resgate). Retorna quantos foram escritos (0 = nenhum).
    // O LightsFuncs chama isso no maximo 4x por segundo, so quando ha algo pra sincronizar.
    virtual int GetDualPatrolEscortHandles(int* outHandles, int maxCount) = 0;
};
