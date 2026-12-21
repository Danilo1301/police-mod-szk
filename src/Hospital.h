#pragma once

#include "pch.h"
#include "HospitalBase.h"

class Hospital {
private:
    static std::vector<HospitalBase*> Bases;
    static std::string basesFolderPath;
public:
    static void Initialize();
    static void LoadBases();
    static void Update();
    static void OnPostDrawRadar();
    static void OnDraw();

    // Editor de hospitais (menu de testes)
    static int GetCount();
    static HospitalBase* GetByIndex(int index);
    static HospitalBase* GetOrCreatePending();
    static void ApplyPositions(HospitalBase* base);
    static HospitalBase* FindNearest(CVector from, float radius);
    static void DeleteBase(HospitalBase* base);
    static void SaveBase(HospitalBase* base);
};
