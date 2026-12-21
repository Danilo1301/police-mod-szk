#include "AICriminal.h"

#include "CleoFunctions.h"
#include "BackupUnits.h"
#include "Peds.h"
#include "Vehicles.h"
#include "BottomMessage.h"
#include "Chase.h"
#include "Criminals.h"

const float MAX_FIND_TARGET_DISTANCE = 30.0f; // limite em metros

AICriminal::~AICriminal()
{

}

void AICriminal::Start()
{
    fileLog->Log("AICriminal: Start");

    g_onPedLeaveVehicle->Add([this, alive = this->alive](int pedRef) {
        if(!*alive) return; // IA ja destruida: ouvinte antigo, ignora

        if(pedRef == this->pedRef)
        {
            fileLog->Log("Ped left vehicle");
            DoAction();
        }
    });
} 

void AICriminal::Update()
{
    //fileLog->Log("AICriminal: Update");

    if (!ACTOR_DEFINED(pedRef))
        return;
    
    auto criminal = Peds::GetPed(pedRef);
    if (!criminal) return;

    // Vitima de sequestro: nunca ataca / nao processa IA hostil
    if (criminal->flags.isKidnapVictim)
        return;

    // Em perseguicao veicular forcada (carro-forte): deixa o monitor controlar o carro
    if (criminal->flags.forceStayInVehicle && criminal->IsInAnyCar())
    {
        timeElapsed += menuSZK->deltaTime;
        return;
    }

    // Ocorrencia controla o alvo (emboscada): nao procura/reemite alvo por conta propria
    if (criminal->flags.calloutControlsTarget)
    {
        timeElapsed += menuSZK->deltaTime;
        return;
    }

    // --------- target -------------
    
    int dt = menuSZK->deltaTime;

    timeElapsed += dt;

    findTargetTimer += dt;

    if (findTargetTimer >= 3000)
    {
        findTargetTimer = 0;
        FindTarget();
    }

    if(!ACTOR_DEFINED(targetPed))
    {
        targetPed = -1;
    }

    if(targetPed != -1)
    {
        auto distanceToTarget = DistanceFromPed(targetPed, criminal->GetPosition());

        if(distanceToTarget > MAX_FIND_TARGET_DISTANCE)
        {
            targetPed = -1;
            menuDebug->AddLine("~r~Target is too far away");
        }
    }

    //

    bool targetChanged = prevTargetPed != targetPed;
    prevTargetPed = targetPed;

    if(targetChanged)
        DoAction();

    // Reemite ataque a cada 2s enquanto hostil (KILL_ACTOR unico se perde e eles param de atirar)
    if (targetPed != -1
        && ACTOR_DEFINED(targetPed)
        && !criminal->IsInAnyCar()
        && !criminal->flags.willSurrender
        && criminal->flags.willKillCops
        && !criminal->flags.hasSurrended
        && !criminal->IsDeadOrInconcious())
    {
        killReissueTimer += dt;
        if (killReissueTimer >= 2000)
        {
            killReissueTimer = 0;
            KILL_ACTOR(pedRef, targetPed);
        }
    }
    else
    {
        killReissueTimer = 0;
    }

    const bool inCarNow = criminal->IsInAnyCar();

        // Saiu do veiculo (batida / desceu): tenta correr ou atirar + janela de 3s
    if (wasInCar && !inCarNow && !criminal->flags.hasSurrended && !criminal->IsDeadOrInconcious())
    {
        auto pos = criminal->GetPosition();
        exitX = pos.x; exitY = pos.y; exitZ = pos.z;
        postExitTimer = 0;
        postExitChecked3s = false;
        postExitCheckedRun = false;

        if (criminal->flags.willKillCops)
        {
            criminal->flags.willSurrender = false;
            criminal->flags.isFleeing = false;
        }
        else
        {
            // Caiu/desceu (ex.: bateu de moto): SEMPRE corre a pe.
            // Nao existe mais "ficar parado e render sozinho": quem bate e foge
            // so para/rende se o jogador causar dano nele (tiro, soco, atropelamento...).
            postExitDecideMs = getRandomNumber(2000, 3000);
            criminal->flags.damageGraceMs = 3000; // dano da propria queda nao rende
            criminal->flags.healthWhenStartedFleeing = (float)ACTOR_HEALTH(pedRef);

            criminal->flags.willSurrender = false;
            criminal->flags.isFleeing = true;
        }

        FindTarget();
        DoAction();
        fleeReissueTimer = 0;
        killReissueTimer = 0;
    }
    wasInCar = inCarNow;

    // Contador apos saida
    if (!inCarNow && postExitTimer >= 0
        && !criminal->flags.hasSurrended && !criminal->IsDeadOrInconcious())
    {
        postExitTimer += dt;

        // Aos 3s: so decide hostil vs manter fuga; se NAO esta fugindo e NAO armado -> rende
        if (!postExitChecked3s && postExitTimer >= postExitDecideMs)
        {
            postExitChecked3s = true;

            if (criminal->flags.willKillCops)
            {
                criminal->flags.isFleeing = false;
                criminal->flags.willSurrender = false;
                FindTarget();
                DoAction();
            }
            else if (criminal->flags.isFleeing)
            {
                // Fugindo: reemite correr. So DANO rende (Ped.cpp).
                criminal->flags.healthWhenStartedFleeing = (float)ACTOR_HEALTH(pedRef);
                FindTarget();
                DoAction();
            }
            else
            {
                // Nao correu e nao armado -> rende aos 3s
                criminal->flags.hasSurrended = true;
                criminal->flags.isFleeing = false;
                criminal->flags.willSurrender = true;
                criminal->flags.showWidget = true;
                CLEAR_ACTOR_TASK(pedRef);
                criminal->SetCanDoHandsup();
                criminal->ShowBlip(COLOR_CRIMINAL);
                RUNSTOP_MSG("t_suspect_surrendered", 3000);
            }
        }

        // ~5s: se marcou fuga mas quase nao se moveu do ponto da batida = nao correu de verdade -> rende
        // REMOVIDO o auto-render por "ficou parado": quem corre so rende com DANO.
        if (false && postExitChecked3s && !postExitCheckedRun && postExitTimer >= 5000
            && !criminal->flags.willKillCops && criminal->flags.isFleeing
            && !criminal->flags.hasSurrended)
        {
            postExitCheckedRun = true;
            auto pos = criminal->GetPosition();
            float dx = pos.x - exitX, dy = pos.y - exitY;
            float dist2 = dx*dx + dy*dy;
            if (dist2 < 9.0f) // andou menos de ~3m = ficou parado
            {
                criminal->flags.hasSurrended = true;
                criminal->flags.isFleeing = false;
                criminal->flags.willSurrender = true;
                criminal->flags.showWidget = true;
                CLEAR_ACTOR_TASK(pedRef);
                criminal->SetCanDoHandsup();
                criminal->ShowBlip(COLOR_CRIMINAL);
                RUNSTOP_MSG("t_suspect_surrendered", 3000);
            }
        }
    }

    if(inCarNow && criminal->IsDriver())
    {
        auto car = Vehicles::GetVehicle(criminal->GetCurrentCar());
        if (car && Vehicles::IsValid(car) && CAR_DEFINED(car->ref))
        {
            // V104: alvejado em fuga/perseguicao -> chance de descer do veiculo (ini: chance_of_exiting_vehicle_when_shot)
            {
                int dtMs = menuSZK ? (int)menuSZK->deltaTime : 50;
                if (shotRollCooldown > 0) shotRollCooldown -= dtMs;
                int hp = GET_CAR_HEALTH(car->ref);
                bool hpDropped = (shotLastHealth >= 0 && hp < shotLastHealth);
                shotLastHealth = hp;
                bool fugitive = Chase::IsVehicleRunningFromCops(car) || criminal->flags.isFleeing;
                if (hpDropped && fugitive && shotRollCooldown <= 0 && !criminal->flags.forceStayInVehicle
                    && CHANCE_EXIT_VEHICLE_WHEN_SHOT > 0.f
                    && HAS_CAR_BEEN_DAMAGED_BY_WEAPON(car->ref, -1))
                {
                    shotRollCooldown = 2500;
                    bool leave = calculateProbability(CHANCE_EXIT_VEHICLE_WHEN_SHOT);
                    fileLog->Log("AICriminal: carro alvejado, chance=" + std::to_string((int)(CHANCE_EXIT_VEHICLE_WHEN_SHOT * 100)) + "%, desce=" + std::to_string(leave ? 1 : 0));
                    if (leave)
                        car->MakeAllOccupantsLeaveReliable();   // V220: garupa tambem desce
                }
            }

            bool isSlow = CAR_SPEED(car->ref) < 2.5f;
            bool isPlayerClose = DistanceFromPed(GetPlayerActor(), criminal->GetPosition()) < 40.0f;
            bool inChase = Chase::IsVehicleRunningFromCops(car);

            // Perseguicao + veiculo parado/batido: desce rapido (moto/carro apos batida)
            // sem exigir jogador tao perto — senao fica travado no veiculo parado
            if (isSlow && !criminal->flags.forceStayInVehicle)
            {
                stoppedExitTimer += menuSZK->deltaTime;
                if (inChase || criminal->flags.isFleeing)
                {
                    // V96: bateu e parou em fuga. NAO desce na hora: fica parado FLEE_STOPPED_SURRENDER_SECONDS;
                    // a cada intervalo parado rola o dado e a chance de descer sobe (CHASE_STOPPED_EXIT_CHANCE_STEP).
                    // So pode descer depois da distancia minima de fuga (ou apos 3 intervalos, para nao travar de vez).
                    int intervalMs = (int)(FLEE_STOPPED_SURRENDER_SECONDS * 1000.0f);
                    if (intervalMs < 3000) intervalMs = 3000;
                    if (stoppedExitTimer >= intervalMs)
                    {
                        stoppedExitTimer = 0;
                        stoppedExitStep++;
                        float distFlee = 0.f;
                        if (car->flags.fleeStartSet)
                        {
                            CVector st(car->flags.fleeStartX, car->flags.fleeStartY, car->flags.fleeStartZ);
                            distFlee = distanceBetweenPoints(GetCarPosition(car->ref), st);
                        }
                        float minD = CHASE_MIN_FLEE_DISTANCE > 0.f ? CHASE_MIN_FLEE_DISTANCE : 300.f;
                        if (car->flags.fleeMinDistOverride > minD) minD = car->flags.fleeMinDistOverride;   // V220: moto do evento foge ate 1000 m
                        bool allowed = (distFlee >= minD) || stoppedExitStep >= 3;
                        float step = CHASE_STOPPED_EXIT_CHANCE_STEP > 0.f ? CHASE_STOPPED_EXIT_CHANCE_STEP : 0.25f;
                        int chancePct = (int)(step * stoppedExitStep * 100.0f);
                        if (chancePct > 100) chancePct = 100;
                        bool leave = allowed && getRandomNumber(0, 99) < chancePct;
                        fileLog->Log("AICriminal: fuga parada " + std::to_string(stoppedExitStep) + "x, dist=" +
                                     std::to_string((int)distFlee) + "m, chance=" + std::to_string(chancePct) +
                                     "%, permitido=" + std::to_string(allowed ? 1 : 0) + ", desce=" + std::to_string(leave ? 1 : 0));
                        if (leave)
                        {
                            stoppedExitStep = 0;
                            car->MakeAllOccupantsLeaveReliable();   // V220: garupa tambem desce
                        }
                    }
                }
                else
                {
                    int needMs = VEHICLE_STOPPED_EXIT_SECONDS * 1000;
                    if (needMs < 3000) needMs = 3000;
                    if (!isPlayerClose) needMs = 999999; // so desce com player perto se nao for fuga
                    if (stoppedExitTimer >= needMs)
                    {
                        stoppedExitTimer = 0;
                        car->MakeAllOccupantsLeaveReliable();   // V220: garupa tambem desce
                    }
                }
            }
            else
            {
                stoppedExitTimer = 0;
                stoppedExitStep = 0;
            }

            carWasSlow = isSlow;
        }
    }
    else if (!inCarNow)
    {
        stoppedExitTimer = 0;
        stoppedExitStep = 0;
    }

    // A pe apos fuga/batida: reemite correr (task do jogo some e ele fica parado)
    if (!inCarNow
        && !criminal->flags.hasSurrended
        && !criminal->IsDeadOrInconcious()
        && !criminal->flags.willSurrender
        && !criminal->flags.willKillCops
        && criminal->flags.pendingSurrenderMs <= 0
        && (criminal->flags.isFleeing || Criminals::IsCriminal(criminal)))
    {
        fleeReissueTimer += dt;
        if (fleeReissueTimer >= 2500)
        {
            fleeReissueTimer = 0;
            int fleeFrom = (targetPed != -1 && ACTOR_DEFINED(targetPed)) ? targetPed : GetPlayerActor();
            if (ACTOR_DEFINED(fleeFrom))
                FLEE_FROM_ACTOR(pedRef, fleeFrom, 120.0f, -1);
        }
    }

    if(!inCarNow && !criminal->flags.hasSurrended)
    {
        // Quem esta fugindo (ex.: bateu e correu) NAO rende por ficar perto do policial:
        // so o dano causado pelo jogador faz ele parar (Ped.cpp).
        if(criminal->flags.willSurrender == false && criminal->flags.willKillCops == false
            && !criminal->flags.isFleeing && criminal->flags.pendingSurrenderMs <= 0)
        {
            int copClose = GetClosestCop(9.0f);

            if(copClose > 0)
            {
                surrenderTimer += menuSZK->deltaTime;

                // Em fuga ativa de perseguicao, demora mais pra se render (nao para na hora)
                int needSur = timeToSurrender;
                if (criminal->flags.isFleeing)
                    needSur = (CHASE_MIN_TIME_TO_SURRENDER > 5 ? CHASE_MIN_TIME_TO_SURRENDER : 40) * 1000;

                if(surrenderTimer >= needSur)
                {
                    menuDebug->AddLine("~r~criminal surrended");

                    criminal->flags.hasSurrended = true;
                    criminal->flags.isFleeing = false;
                    criminal->flags.showWidget = true;
                    criminal->SetCanDoHandsup();
                }
            }
            else
            {
                surrenderTimer = 0;
            }
        }
    }
}

void AICriminal::FindTarget()
{
    fileLog->Log("AICriminal: FindTarget");

    targetPed = -1;
    findTargetTimer = 0;

    auto criminal = Peds::GetPed(pedRef);
    if (!criminal) return;

    auto vehicles = BackupUnits::backupVehicles;
    std::vector<Ped*> cops;

    // adiciona o player também
    cops.push_back(Peds::GetPed(GetPlayerActor()));

    // recolhe todos os policiais dos veículos de backup
    for (auto vehicle : vehicles)
    {
        auto owners = vehicle->GetOwners();
        for (auto ownerRef : owners)
        {
            auto cop = Peds::GetPed(ownerRef);
            if (cop)
                cops.push_back(cop);
        }
    }

    if (cops.empty())
        return;

    auto position = criminal->GetPosition();

    Ped* nearestCop = nullptr;
    float nearestDist = std::numeric_limits<float>::max();

    // acha o policial mais próximo dentro do limite
    for (auto cop : cops)
    {
        if (!cop) continue;

        if(ACTOR_DEAD(cop->ref)) continue;
        if(cop->flags.isInconcious) continue;

        float dist = distanceBetweenPoints(position, cop->GetPosition());
        if (dist < nearestDist && dist <= MAX_FIND_TARGET_DISTANCE)
        {
            nearestDist = dist;
            nearestCop = cop;
        }
    }

    // define o alvo apenas se estiver dentro do limite
    if (nearestCop)
        targetPed = nearestCop->ref;
}


void AICriminal::DoAction()
{
    fileLog->Log("AICriminal: DoAction");

    auto criminal = Peds::GetPed(pedRef);
    if (!criminal) return;
    
    if(criminal->IsDeadOrInconcious()) return;
    if(criminal->flags.hasSurrended) return;
    if(criminal->flags.calloutControlsTarget) return; // a ocorrencia comanda o combate

    if(criminal->IsInAnyCar())
        return;

    // Apos sair do veiculo em fuga: nunca fica idle
    if (criminal->flags.isFleeing)
        criminal->flags.willSurrender = false;

    int aim = (targetPed != -1 && ACTOR_DEFINED(targetPed)) ? targetPed : GetPlayerActor();
    if (!ACTOR_DEFINED(aim))
        aim = GetPlayerActor();

    if(!criminal->flags.willSurrender)
    {
        if (criminal->flags.willKillCops)
        {
            GIVE_ACTOR_WEAPON(pedRef, 22, 50);
            KILL_ACTOR(pedRef, aim);
            menuDebug->AddLine("~r~Criminal is now killing " + std::to_string(aim));
        }
        else
        {
            FLEE_FROM_ACTOR(pedRef, aim, 200.0f, -1);
            menuDebug->AddLine("~r~Criminal is now running away from " + std::to_string(aim));
        }
    }
    else
    {
        // Mesmo "rendido potencial": se veio de perseguicao e ainda nao hasSurrended, corre
        if (criminal->flags.isFleeing)
        {
            FLEE_FROM_ACTOR(pedRef, aim, 120.0f, -1);
        }
    }

    fileLog->Log("AICriminal: DoAction DONE");
}

int AICriminal::GetClosestCop(float range)
{
    Ped* nearestCop = nullptr;
    float nearestDist = FLT_MAX;

    auto criminal = Peds::GetPed(pedRef);
    if (!criminal) return -1;

    auto position = criminal->GetPosition();

    auto vehicles = BackupUnits::backupVehicles;
    std::vector<Ped*> cops;

    // adiciona o player também
    cops.push_back(Peds::GetPed(GetPlayerActor()));

    // recolhe todos os policiais dos veículos de backup
    for (auto vehicle : vehicles)
    {
        if(!Vehicles::IsValid(vehicle))
        {
            BottomMessage::AddMessage("~r~Invalid vehicle 1", 5000);
            continue;
        }

        auto owners = vehicle->GetOwners();
        for (auto ownerRef : owners)
        {
            auto cop = Peds::GetPed(ownerRef);
            if (cop)
                cops.push_back(cop);
        }
    }

    // encontra o mais próximo
    for (auto cop : cops)
    {
        if (!cop) continue;
        if (ACTOR_DEAD(cop->ref)) continue;
        if (cop->flags.isInconcious) continue;

        float dist = distanceBetweenPoints(position, cop->GetPosition());
        if (dist < nearestDist && dist <= range)
        {
            nearestDist = dist;
            nearestCop = cop;
        }
    }

    return nearestCop ? nearestCop->ref : -1;
}