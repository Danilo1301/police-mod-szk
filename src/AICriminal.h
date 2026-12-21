#pragma once

#include "pch.h"
#include "AIPed.h"

class AICriminal : public AIPed {
public:
    int targetPed = -1;
    int prevTargetPed = -1;
    int findTargetTimer = 0;
    int killReissueTimer = 0; // reemite KILL_ACTOR p/ nao parar de atirar
    bool carWasSlow = true;
    int stoppedExitTimer = 0;
    int shotLastHealth = -1;   // V104: vida do carro no tick anterior (detecta tiro)
    int shotRollCooldown = 0;  // V104: ms ate poder rolar de novo a chance de descer ao ser alvejado
    int stoppedExitStep = 0; // V96: quantos intervalos de "parado" ja passaram (sobe a chance de descer)

    // Pos-batida / saida do veiculo
    bool wasInCar = false;
    int fleeReissueTimer = 0;
    int postExitTimer = -1;
    bool postExitChecked3s = false;
    int postExitDecideMs = 3000; // 2-3s parado antes de render (se nao correr)
    bool postExitCheckedRun = false;
    float exitX = 0, exitY = 0, exitZ = 0;

    int timeToSurrender = 5000;
    int surrenderTimer = 0;
    int timeElapsed = 0;

    ~AICriminal() override;

    void Start() override;
    void Update() override;

    void FindTarget();
    void DoAction();
    int GetClosestCop(float range);
};
