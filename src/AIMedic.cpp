#include "AIMedic.h"

#include "CleoFunctions.h"
#include "Criminals.h"
#include "Peds.h"
#include "Vehicles.h"
#include "ScriptTask.h"
#include "BottomMessage.h"
#include "AIController.h"
#include "ModelLoader.h"
#include "callouts/ScientificPoliceCallout.h"

#include <algorithm>
#include <vector>
#include <utility>

static bool SafeActor(int ref)
{
    return ref > 0 && ACTOR_DEFINED(ref);
}

AIMedic::~AIMedic()
{
}

void AIMedic::Start()
{
    fileLog->Log("AIMedic: Start");
    menuDebug->AddLine("AIMedic started");

    // Leave: so uma vez por medic (evita spam DoAction / CLEO com handle morto)
    g_onPedLeaveVehicle->Add([this, alive = this->alive](int leftPedRef) {
        if (!*alive) return; // IA ja destruida: ouvinte antigo, ignora
        if (leftPedRef != this->pedRef) return;
        if (leftOnce) return;
        if (!SafeActor(this->pedRef)) return;
        leftOnce = true;
        DoAction();
    });

    g_onPedEnterVehicle->Add([this, alive = this->alive](int enteredPedRef) {
        if (!*alive) return; // IA ja destruida: ouvinte antigo, ignora
        if (enteredPedRef != this->pedRef) return;
        if (!SafeActor(this->pedRef)) return;
        // Nao reprocessa trabalho ao subir pra ir embora
        auto medic = Peds::GetPed(this->pedRef);
        if (!medic || medic->flags.hasDoneWork) return;
    });

    auto medic = Peds::GetPed(pedRef);
    if (!medic || !SafeActor(pedRef)) return;

    if (medic->IsDriver())
    {
        auto vehicle = Vehicles::GetVehicle(medic->GetCurrentCar());
        if (!vehicle || !CAR_DEFINED(vehicle->ref)) return;

        ScriptTask* taskDrive = new ScriptTask("drive");
        int* pDriveReissue = new int(0);
        taskDrive->onBegin = [this, vehicle]() {
            if (!Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref)) return;
            SET_CAR_MAX_SPEED(vehicle->ref, 20.0f);
            SET_CAR_TRAFFIC_BEHAVIOUR(vehicle->ref, DrivingMode::AvoidCars);
            CAR_DRIVE_TO(vehicle->ref, targetPosition.x, targetPosition.y, targetPosition.z);
            ENABLE_CAR_SIREN(vehicle->ref, true);
        };
        taskDrive->onExecute = [this, vehicle, pDriveReissue]() {
            if (!Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
            {
                delete pDriveReissue;
                return SCRIPT_CANCEL;
            }

            auto distance = DistanceFromVehicle(vehicle->ref, targetPosition);
            if (distance < 10.0f)
            {
                delete pDriveReissue;
                return SCRIPT_SUCCESS;
            }

            *pDriveReissue += menuSZK ? menuSZK->deltaTime : 50;
            if (*pDriveReissue >= 2000)
            {
                *pDriveReissue = 0;
                SET_CAR_MAX_SPEED(vehicle->ref, 20.0f);
                SET_CAR_TRAFFIC_BEHAVIOUR(vehicle->ref, DrivingMode::AvoidCars);
                CAR_DRIVE_TO(vehicle->ref, targetPosition.x, targetPosition.y, targetPosition.z);
                ENABLE_CAR_SIREN(vehicle->ref, true);
            }
            return SCRIPT_KEEP_GOING;
        };
        taskDrive->onCancel = []() {};
        taskDrive->onComplete = [vehicle, arrivalPos = targetPosition]() {
            if (!Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref)) return;
            // Na chegada: cada corpo recebe um socorrista/perito; sobra = fica esperando no carro
            AIMedic::DispatchOnArrival(vehicle, arrivalPos);
        };
        taskDrive->Start();
    }
}

void AIMedic::Update()
{
    if (!SafeActor(pedRef)) return;

    auto medic = Peds::GetPed(pedRef);
    if (!medic) return;

    auto vehicle = Vehicles::GetVehicle(medic->previousVehicle);
    if (vehicle && vehicle->flags.isDrivingAway)
        return;

    // Rebusca corpos a cada 2s (leve) se a pe e livre
    if (!medic->IsInAnyCar() && !medic->flags.hasDoneWork && medic->flags.targetPed <= 0)
    {
        idleCheckTimer += menuSZK ? menuSZK->deltaTime : 50;
        if (idleCheckTimer >= 2000)
        {
            idleCheckTimer = 0;
            FindTarget();
            if (targetPedRef > 0 && SafeActor(targetPedRef))
            {
                medic->flags.targetPed = targetPedRef;
                auto dead = Peds::GetPed(targetPedRef);
                if (dead && Peds::IsValid(dead) && SafeActor(dead->ref))
                    AproachPed(dead);
            }
            else
            {
                medic->flags.hasDoneWork = true;
            }
        }
    }
    else
    {
        idleCheckTimer = 0;
    }

    // Resolve veiculo: previousVehicle ou carro atual
    if ((!vehicle || !CAR_DEFINED(vehicle->ref)) && medic->IsInAnyCar())
        vehicle = Vehicles::GetVehicle(medic->GetCurrentCar());

    if (!vehicle || !CAR_DEFINED(vehicle->ref)) return;

    // Alguem ainda trabalhando?
    for (auto ref : vehicle->GetOwners())
    {
        if (!SafeActor(ref)) continue;
        auto m = Peds::GetPed(ref);
        if (!m) continue;
        if (m->flags.targetPed > 0 || !m->flags.hasDoneWork)
            return;
    }

    if (!AllMedicsAreDone(vehicle->ref))
        return;

    // Trabalho concluido (IML/resgate): sobe e vai embora — nao fica no local
    if (!medic->IsInAnyCar())
    {
        if (!medic->isEnteringCar && !vehicle->flags.isDrivingAway)
            vehicle->MakeOwnersEnter();
        return;
    }

    if (vehicle->IsAllOwnersInside() && !vehicle->flags.isDrivingAway)
    {
        vehicle->flags.isDrivingAway = true;
        vehicle->HideBlip();
        ENABLE_CAR_SIREN(vehicle->ref, false);
        SET_CAR_ENGINE_OPERATION(vehicle->ref, true);

        auto driverRef = vehicle->GetCurrentDriver();
        if (SafeActor(driverRef))
        {
            auto driver = Peds::GetPed(driverRef);
            if (driver)
                driver->StartDrivingRandomly();
        }
        else
        {
            // fallback: manda o carro embora mesmo sem driver registrado
            ScriptTask::MakeVehicleLeave(vehicle->ref);
        }
        REMOVE_REFERENCES_TO_CAR(vehicle->ref);
        // NAO destroi na hora — so quando ficar longe do player (~100m)
    }

    // Depois de ir embora: some so a ~100m do jogador (nao ao entrar na viatura)
    if (vehicle->flags.isDrivingAway && CAR_DEFINED(vehicle->ref))
    {
        float distPlayer = distanceBetweenPoints(vehicle->GetPosition(), GetPlayerPosition());
        if (distPlayer >= 100.0f)
        {
            vehicle->QueueDestroy(true);
        }
    }
}

void AIMedic::FindTarget()
{
    targetPedRef = -1;
    targetPeds.clear();

    if (!SafeActor(pedRef)) return;
    auto medic = Peds::GetPed(pedRef);
    if (!medic) return;

    CVector medicPos = medic->GetPosition();
    const float maxDist = 80.0f;

    struct Candidate { int ref; float dist; };
    std::vector<Candidate> candidates;

    // Corpos que outro socorrista/perito ja escolheu: cada um vai num corpo DIFERENTE
    std::vector<int> claimedByOthers;
    for (auto& kv : AIController::pedsAI)
    {
        AIMedic* other = dynamic_cast<AIMedic*>(kv.second);
        if (!other || other == this) continue;
        if (other->pedRef <= 0 || !SafeActor(other->pedRef)) continue;
        auto om = Peds::GetPed(other->pedRef);
        if (!om || !Peds::IsValid(om)) continue;
        if (om->flags.targetPed > 0)
            claimedByOthers.push_back(om->flags.targetPed);
    }

    auto peds = Peds::GetPedsMap();
    for (auto& pair : peds)
    {
        auto ped = pair.second;
        if (!ped || !SafeActor(ped->ref)) continue;
        if (!(ped->flags.isInconcious || ACTOR_DEAD(ped->ref))) continue;
        if (ped->flags.isBeingTreated) continue;
        if (std::find(claimedByOthers.begin(), claimedByOthers.end(), ped->ref) != claimedByOthers.end()) continue;

        CVector pos = ped->GetPosition();
        float distMedic = distanceBetweenPoints(medicPos, pos);
        float distCall = distanceBetweenPoints(targetPosition, pos);
        float dist = distMedic < distCall ? distMedic : distCall;
        if (dist > maxDist) continue;

        candidates.push_back({ ped->ref, distMedic });
    }

    std::sort(candidates.begin(), candidates.end(),
        [](const Candidate& a, const Candidate& b) { return a.dist < b.dist; });

    for (auto& c : candidates)
        targetPeds.push_back(c.ref);

    if (!candidates.empty())
        targetPedRef = candidates.front().ref;
}

void AIMedic::DoAction()
{
    if (!SafeActor(pedRef)) return;

    auto medic = Peds::GetPed(pedRef);
    if (!medic) return;

    // V229: quem desceu so pra esperar ao lado da viatura (sem corpo dele) nao pega corpo nenhum
    if (medic->flags.standbyOutside)
    {
        medic->flags.targetPed = -1;
        medic->flags.hasDoneWork = true;
        return;
    }

    FindTarget();

    if (medic->IsInAnyCar())
        return;

    if (isIML && SafeActor(medic->ref))
    {
        GIVE_ACTOR_WEAPON(medic->ref, 43, 100);
        SET_CURRENT_ACTOR_WEAPON(medic->ref, 43);
    }

    if (targetPedRef > 0 && SafeActor(targetPedRef))
    {
        if (medic->flags.targetPed <= 0)
        {
            medic->flags.targetPed = targetPedRef;
            medic->flags.hasDoneWork = false;
            auto dead = Peds::GetPed(targetPedRef);
            if (dead && Peds::IsValid(dead) && SafeActor(dead->ref))
                AproachPed(dead);
        }
    }
    else
    {
        medic->flags.hasDoneWork = true;
    }
}

void AIMedic::AproachPed(Ped* deadPed)
{
    if (!deadPed || !Peds::IsValid(deadPed) || !SafeActor(deadPed->ref)) return;
    if (!SafeActor(pedRef)) return;

    deadPed->flags.isBeingTreated = true;

    auto medic = Peds::GetPed(pedRef);
    if (!medic) return;

    if (isIML)
    {
        GIVE_ACTOR_WEAPON(medic->ref, 43, 100);
        SET_CURRENT_ACTOR_WEAPON(medic->ref, 43);
    }

    int deadRef = deadPed->ref;
    int medicRef = medic->ref;

    ScriptTask* taskAproach = new ScriptTask("medic_approach");
    taskAproach->SetStartAgainIfTimeout(2000);
    taskAproach->onBegin = [medicRef, deadRef]() {
        if (!SafeActor(medicRef) || !SafeActor(deadRef)) return;
        CLEAR_ACTOR_TASK(medicRef);
        TASK_FOLLOW_FOOTSTEPS(medicRef, deadRef);
    };
    taskAproach->onExecute = [medicRef, deadRef]() {
        if (!SafeActor(medicRef) || !SafeActor(deadRef)) return SCRIPT_CANCEL;

        // Distancia via coords (sem opcode LocateChar)
        CVector a = GetPedPosition(medicRef);
        CVector b = GetPedPosition(deadRef);
        float dist = distanceBetweenPoints(a, b);
        if (dist < 1.5f) return SCRIPT_SUCCESS;
        return SCRIPT_KEEP_GOING;
    };
    taskAproach->onCancel = [this, deadRef, medicRef]() {
        auto dead = Peds::GetPed(deadRef);
        if (dead && Peds::IsValid(dead))
            dead->flags.isBeingTreated = false;
        auto medic = Peds::GetPed(medicRef);
        if (medic && Peds::IsValid(medic))
            medic->flags.targetPed = -1;
    };
    taskAproach->onComplete = [this, deadRef]() {
        auto dead = Peds::GetPed(deadRef);
        if (!dead || !Peds::IsValid(dead) || !SafeActor(deadRef)) return;
        if (isIML)
            ProcessIMLBody(dead);
        else
            RessurectPed(dead);
    };
    taskAproach->Start();
}

void AIMedic::RessurectPed(Ped* deadPed)
{
    if (!SafeActor(pedRef) || !deadPed || !SafeActor(deadPed->ref)) return;
    auto medic = Peds::GetPed(pedRef);
    if (!medic) return;

    int medicRef = medic->ref;
    int deadRef = deadPed->ref;

    // Garante IFP MEDIC carregado
    LOAD_ANIMATION("MEDIC");

    auto tpPosition = GetPedPositionWithOffset(deadRef, ReanimateOffset());
    SET_CHAR_COORDINATES(medicRef, tpPosition.x, tpPosition.y, tpPosition.z);
    CLEAR_ACTOR_TASK(medicRef);

    // CPR em loop durante o atendimento (loop=1)
    auto playCpr = [medicRef]() {
        if (!SafeActor(medicRef)) return;
        if (!HAS_ANIMATION_LOADED("MEDIC"))
        {
            LOAD_ANIMATION("MEDIC");
            return;
        }
        CLEAR_ACTOR_TASK(medicRef);
        // framedelta 4, loop 1 — anima de verdade ate o fim do WAIT
        PERFORM_ANIMATION_AS_ACTOR(medicRef, "CPR", "MEDIC", 4.0f, 1, 0, 0, 0, -1);
    };
    playCpr();
    // Reaplica a cada 1.5s caso o jogo corte a anim
    for (int t = 1500; t <= 5500; t += 1500)
    {
        WAIT(t, [playCpr]() { playCpr(); });
    }

    WAIT(6000, [deadRef]() {
        auto deadPed = Peds::GetPed(deadRef);
        if (!deadPed || !Peds::IsValid(deadPed) || !SafeActor(deadRef)) return;
        if (calculateProbability(CHANCE_MEDIC_REANIMATE_SUCCESS))
        {
            deadPed->Reanimate();
            deadPed->flags.isBeingTreated = false;
            deadPed->flags.isFleeing = false;
            deadPed->flags.willSurrender = true;
            deadPed->flags.willKillCops = false;
            deadPed->flags.hasSurrended = true;
        }
        else
        {
            BottomMessage::SetMessage(GetTranslatedText("t_suspect_died"), 4000);
            Criminals::RemoveCriminal(deadPed);
            deadPed->flags.isBeingTreated = false;
            deadPed->QueueDestroy();
        }
    });

    WAIT(6000 + 500, [this, medicRef]() {
        if (!SafeActor(medicRef)) return;
        CLEAR_ACTOR_TASK(medicRef);
        auto medic = Peds::GetPed(medicRef);
        if (!medic) return;
        medic->flags.targetPed = -1;
        DoAction();
    });
}

void AIMedic::ProcessIMLBody(Ped* deadPed)
{
    if (!SafeActor(pedRef) || !deadPed || !SafeActor(deadPed->ref)) return;
    auto medic = Peds::GetPed(pedRef);
    if (!medic) return;

    int deadRef = deadPed->ref;
    int medicRef = medic->ref;

    auto tpPosition = GetPedPositionWithOffset(deadRef, ReanimateOffset());
    SET_CHAR_COORDINATES(medicRef, tpPosition.x, tpPosition.y, tpPosition.z);

    CLEAR_ACTOR_TASK(medicRef);

    // Camera (43) model 367 — evita BlendAnimation crash
    ModelLoader::AddModelToLoad(367);
    ModelLoader::LoadAll([this, medicRef, deadRef]() {
        if (!SafeActor(medicRef)) return;
        if (HAS_MODEL_LOADED(367))
        {
            GIVE_ACTOR_WEAPON(medicRef, 43, 999);
            SET_CURRENT_ACTOR_WEAPON(medicRef, 43);
        }
        if (SafeActor(deadRef))
            AIM_AT_ACTOR(medicRef, deadRef, 7000);

        for (int t = 200; t <= 2000; t += 400)
        {
            WAIT(t, [medicRef]() {
                if (!SafeActor(medicRef)) return;
                if (!HAS_MODEL_LOADED(367)) return;
                GIVE_ACTOR_WEAPON(medicRef, 43, 999);
                SET_CURRENT_ACTOR_WEAPON(medicRef, 43);
            });
        }

        WAIT(6000, [this, medicRef, deadRef]() {
            // Para mirar antes de destruir o corpo (handle morto + AIM = crash)
            if (SafeActor(medicRef))
                CLEAR_ACTOR_TASK(medicRef);

            auto deadPed = Peds::GetPed(deadRef);
            if (deadPed && Peds::IsValid(deadPed) && SafeActor(deadRef))
            {
                deadPed->flags.isBeingTreated = false;
                bool wasForensic = deadPed->flags.isForensicBody;
                deadPed->QueueDestroy();
                if (wasForensic)
                    NotifyForensicBodyRemoved();
                BottomMessage::SetMessage(GetTranslatedText("t_body_taken_to_morgue"), 3500);
            }

            if (SafeActor(medicRef))
            {
                auto medic = Peds::GetPed(medicRef);
                if (medic)
                {
                    medic->flags.targetPed = -1;
                    DoAction();
                }
            }
        });
    });
}

void AIMedic::DispatchOnArrival(Vehicle* vehicle, CVector callPosition)
{
    if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref)) return;

    // 1) quantos corpos precisam de atendimento (mesmo filtro do FindTarget)
    const CVector carPos = vehicle->GetPosition();
    int bodies = 0;
    for (auto& pair : Peds::GetPedsMap())
    {
        auto ped = pair.second;
        if (!ped || !SafeActor(ped->ref)) continue;
        if (!(ped->flags.isInconcious || ACTOR_DEAD(ped->ref))) continue;
        if (ped->flags.isBeingTreated) continue;
        CVector pos = ped->GetPosition();
        float d1 = distanceBetweenPoints(carPos, pos);
        float d2 = distanceBetweenPoints(callPosition, pos);
        if ((d1 < d2 ? d1 : d2) > 80.0f) continue;
        bodies++;
    }

    // V219: se o jogador chamou, ha pelo menos 1 corpo a atender: o passageiro sempre desce (1 corpo = so o passageiro; 2+ = passageiro e motorista)
    if (bodies < 1) bodies = 1;

    // 2) ocupantes: passageiros primeiro, motorista por ultimo
    std::vector<int> ordered;
    for (int r : vehicle->GetCurrentPassengers())
        if (SafeActor(r) && std::find(ordered.begin(), ordered.end(), r) == ordered.end()) ordered.push_back(r);
    int drv = vehicle->GetCurrentDriver();
    if (SafeActor(drv) && std::find(ordered.begin(), ordered.end(), drv) == ordered.end()) ordered.push_back(drv);
    if (ordered.empty()) return;   // V219: ninguem valido no carro

    // 3) min(corpos, ocupantes) vao trabalhar; V229: o resto TAMBEM desce, mas so fica parado ao lado da viatura
    //    (ex.: 1 corpo = so o passageiro trabalha, o motorista desce e espera). Quando todos terminarem, todos entram de volta.
    size_t leaveCount = (size_t)bodies < ordered.size() ? (size_t)bodies : ordered.size();
    std::vector<int> leavers(ordered.begin(), ordered.end());

    for (size_t i = leaveCount; i < ordered.size(); i++)
    {
        auto waiter = Peds::GetPed(ordered[i]);
        if (!waiter || !Peds::IsValid(waiter)) continue;
        waiter->flags.targetPed = -1;
        waiter->flags.hasDoneWork = true;   // nao tem corpo pra ele
        waiter->flags.standbyOutside = true; // desce e fica ao lado, sem procurar corpo
    }

    if (!leavers.empty())
        vehicle->MakeAllOccupantsLeaveReliable(&leavers);
}

bool AIMedic::AllMedicsAreDone(int vehicleRef)
{
    auto vehicle = Vehicles::GetVehicle(vehicleRef);
    if (!vehicle) return false;

    auto owners = vehicle->GetOwners();
    if (owners.empty()) return false;

    for (auto ref : owners)
    {
        auto medic = Peds::GetPed(ref);
        if (!medic) continue;
        if (!medic->flags.hasDoneWork) return false;
    }
    return true;
}
