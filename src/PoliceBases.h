#pragma once

#include "pch.h"

#include "PoliceBase.h"

class PoliceBases {
private:
    static std::vector<PoliceBase*> Bases;
    static std::string basesFolderPath;
public:
    // Editor de delegacias (menu de testes)
    static int GetCount();
    static PoliceBase* GetByIndex(int index);
    static PoliceBase* GetOrCreatePending(); // proxima delegacia (ainda nao salva)
    static void ApplyPositions(PoliceBase* base); // move os checkpoints
    static PoliceBase* FindNearest(CVector from, float radius); // pelo blip (basePosition)
    static void DeleteBase(PoliceBase* base);     // apaga o .ini e remove da memoria
    static void SaveBase(PoliceBase* base);       // gera/atualiza o .ini
    static void Initialize();
    static void LoadBases();
    static void Update();
    static void OnPostDrawRadar();
    static void OnDraw();
};