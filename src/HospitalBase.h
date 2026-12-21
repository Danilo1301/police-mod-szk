#pragma once

#include "pch.h"
#include "Checkpoint.h"

class HospitalBase {
public:
    std::string displayName;   // nome mostrado nos menus
    std::string fileName;      // ex.: hospital_1.ini (em data/hospitals)
    bool saved = false;        // ja existe em disco
    bool isFallback = false;   // hospital padrao embutido (nenhum .ini existe)
    std::string iconFile;      // icone em assets/map (vazio = hospital_dep.png padrao)

    CVector basePosition = CVector(0, 0, 0);

    // "Deixar vitima" (circulo no chao). 0,0,0 = nao definido (usa o blip como circulo)
    CVector leavePatientPosition = CVector(0, 0, 0);
    Checkpoint* leavePatientCheckpoint = nullptr;
    bool hasLeaveGround = false;
    float groundHoldMs = 0.0f;
    CVector groundEffectivePosition = CVector(0, 0, 0);

    // Circulo extra (heli/teto): so via .ini, nao tem editor no menu
    CVector leavePatientHeliPosition = CVector(0, 0, 0);
    Checkpoint* leavePatientHeliCheckpoint = nullptr;
    bool hasLeaveHeli = false;
    float heliHoldMs = 0.0f;

    HospitalBase();

    static bool IsZero(const CVector& v) { return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f; }

    void SyncCheckpoints(); // posicoes, raio (%) e esconder circulo vermelho
    void Update();
    void OnPostDrawRadar();
    void OnDraw();
};
