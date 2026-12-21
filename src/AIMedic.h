#pragma once

#include "pch.h"
#include "AIPed.h"
#include "Ped.h"
#include "Vehicle.h"

class AIMedic : public AIPed {
public:
    CVector targetPosition = CVector();

    int targetPedRef = -1;
    std::vector<int> targetPeds;

    bool isDrivingAway = false;
    bool leftOnce = false;
    bool isIML = false; // true = Instituto Médico Legal (foto + remove corpo)
    int idleCheckTimer = 0; // throttle re-busca de corpos

    ~AIMedic() override;

    void Start() override;
    void Update() override;

    void FindTarget();

    void DoAction();

    void AproachPed(Ped* ped);
    void RessurectPed(Ped* ped);
    void ProcessIMLBody(Ped* deadPed);

    static bool AllMedicsAreDone(int vehicleRef);
    // Na chegada: conta corpos x ocupantes. Passageiros trabalham primeiro; o motorista so trabalha se faltar gente.
    // V229: quem nao tem corpo tambem desce e fica ao lado da viatura (standbyOutside); todos entram de volta ao terminar.
    static void DispatchOnArrival(Vehicle* vehicle, CVector callPosition);
};