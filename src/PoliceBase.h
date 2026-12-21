#pragma once

#include "pch.h"

#include "Checkpoint.h"

class PoliceBase {
public:
    std::string displayName;   // nome mostrado nos menus (vem do .ini)
    std::string fileName;      // ex.: police_station_1.ini (em data/police_stations)
    bool saved = false;        // ja existe em disco
    std::string iconFile;      // icone em assets/map (vazio = police_dep.png padrao)

    CVector basePosition = CVector(0, 0, 0);

    CVector leaveCriminalPosition = CVector(0, 0, 0);
    Checkpoint* leaveCriminalCheckpoint = nullptr;

    CVector getPartnerPosition = CVector(0, 0, 0);
    Checkpoint* getPartnerCheckpoint = nullptr;

    PoliceBase();
    
    static bool IsZero(const CVector& v) { return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f; }

    void SyncCheckpoints(); // raio (%) e esconder circulo vermelho
    void Update();
    void OnPostDrawRadar();
    void OnDraw();
};