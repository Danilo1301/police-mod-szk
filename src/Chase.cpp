#include "Chase.h"

#include "CleoFunctions.h"
#include "Vehicles.h"
#include "Peds.h"
#include "Criminals.h"
#include "ModelLoader.h"
#include "BottomMessage.h"
#include "DualPatrol.h"
#include <algorithm>
#include <set>

std::vector<Vehicle*> Chase::vehiclesInChase;

// V104: funcao auxiliar "viatura que passa entra na perseguicao" (padrao Off, menu de testes > funcoes auxiliares)
static bool IsStreetPoliceModel(int model)
{
    switch (model)
    {
        case 596: case 597: case 598: case 599: case 523: case 490: case 427:
            return true;
        default: return false;
    }
}

static void UpdateAuxChaseJoin(int dt)
{
    static std::set<int> s_joined;   // refs de carros que ja rolaram (entraram ou nao)
    static std::set<int> s_following;
    static int s_acc = 0;

    if (AUX_CHASE_JOIN != 1 || Chase::vehiclesInChase.empty())
    {
        s_joined.clear();
        s_following.clear();
        s_acc = 0;
        return;
    }

    s_acc += dt;
    if (s_acc < 2000) return;
    s_acc = 0;

    Vehicle* suspect = nullptr;
    for (auto v : Chase::vehiclesInChase)
        if (v && Vehicles::IsValid(v) && CAR_DEFINED(v->ref)) { suspect = v; break; }
    if (!suspect) return;

    int playerRef = GetPlayerActor();
    auto suspectPos = GetCarPosition(suspect->ref);

    // reemite o seguir para quem ja entrou
    for (auto it = s_following.begin(); it != s_following.end();)
    {
        if (!CAR_DEFINED(*it) || IS_CAR_DEAD(*it)) { it = s_following.erase(it); continue; }
        CAR_FOLLOW_CAR(*it, suspect->ref, 8.0f);
        ++it;
    }

    auto list = Vehicles::GetAllCarsInSphere(suspectPos, 60.0f);
    for (auto v : list)
    {
        if (!v || v == suspect || !Vehicles::IsValid(v) || !CAR_DEFINED(v->ref)) continue;
        if (!v->HasDriver()) continue;
        if (v->GetCurrentDriver() == playerRef) continue;
        bool police = IsStreetPoliceModel(v->GetModelId()) || v->policeVehicleData != nullptr;
        if (!police) continue;
        if (s_joined.count(v->ref)) continue;
        s_joined.insert(v->ref);
        if (s_joined.size() > 200) s_joined.clear();

        if (!calculateProbability(AUX_CHASE_JOIN_CHANCE)) continue;

        SET_CAR_ENGINE_OPERATION(v->ref, true);
        ENABLE_CAR_SIREN(v->ref, true);
        CAR_FOLLOW_CAR(v->ref, suspect->ref, 8.0f);
        s_following.insert(v->ref);
        RUNSTOP_MSG("t_police_car_joined_chase", 3000);
    }
}

void Chase::Update()
{
    auto playerPos = GetPlayerPosition();
    static int s_reissueAccum = 0;
    int dt = menuSZK ? menuSZK->deltaTime : 50;
    s_reissueAccum += dt;

    UpdateAuxChaseJoin(dt);

    for (int i = (int)vehiclesInChase.size() - 1; i >= 0; i--)
    {
        Vehicle* vehicle = vehiclesInChase[i];
        if (!Vehicles::IsValid(vehicle))
        {
            vehiclesInChase.erase(vehiclesInChase.begin() + i);
            continue;
        }

        auto carPos = GetCarPosition(vehicle->ref);
        float distPlayer = distanceBetweenPoints(carPos, playerPos);

        // Distancia desde o inicio da fuga
        float distFlee = 0.f;
        if (vehicle->flags.fleeStartSet)
        {
            CVector start(vehicle->flags.fleeStartX, vehicle->flags.fleeStartY, vehicle->flags.fleeStartZ);
            distFlee = distanceBetweenPoints(carPos, start);
        }

        // Maximo: remove
        float maxD = CHASE_MAX_FLEE_DISTANCE > 100.f ? CHASE_MAX_FLEE_DISTANCE : 5000.f;
        // V198: o carro do criminoso NUNCA some por distancia (antes so ficava com heli de apoio)
        if (false && (distFlee > maxD || distPlayer > maxD))
        {
            for (auto pedRef : vehicle->GetCurrentOccupants())
            {
                auto ped = Peds::GetPed(pedRef);
                if (ped)
                {
                    Criminals::RemoveCriminal(ped);
                    ped->QueueDestroy();
                }
            }
            vehicle->HideBlip();
            vehicle->QueueDestroy(false);
            vehiclesInChase.erase(vehiclesInChase.begin() + i);
            continue;
        }

        // Reemite fuga se quase parado (bateu / travou) — um pouco mais rapido que antes
        float speed = 0.f;
        if (CAR_DEFINED(vehicle->ref))
            speed = CAR_SPEED(vehicle->ref);

        if (speed < 2.0f)
            vehicle->flags.fleeStoppedMs += (float)dt;
        else
            vehicle->flags.fleeStoppedMs = 0;

        int reissueMs = CHASE_REISSUE_MS > 400 ? CHASE_REISSUE_MS : 1200;
        if (s_reissueAccum >= reissueMs)
        {
            // so reemite se ainda nao passou o minimo de distancia OU ainda deve fugir
            float minD = CHASE_MIN_FLEE_DISTANCE > 0.f ? CHASE_MIN_FLEE_DISTANCE : 1000.f;
            bool canStopTrying = (distFlee >= minD);
            if (!canStopTrying || speed >= 1.0f)
            {
                SET_CAR_ENGINE_OPERATION(vehicle->ref, true);
                SET_CAR_TRAFFIC_BEHAVIOUR(vehicle->ref, DrivingMode::AvoidCars);
                SET_CAR_TO_PSYCHO_DRIVER(vehicle->ref);
                SET_CAR_MAX_SPEED(vehicle->ref, CHASE_VEHICLE_MAX_SPEED);
            }
        }

        // Parado tempo minimo DEPOIS da distancia minima -> ocupantes podem se render (AICriminal tambem)
        float needStop = FLEE_STOPPED_SURRENDER_SECONDS > 0.f ? FLEE_STOPPED_SURRENDER_SECONDS : 10.f;
        float minD = CHASE_MIN_FLEE_DISTANCE > 0.f ? CHASE_MIN_FLEE_DISTANCE : 1000.f;
        if (distFlee >= minD && vehicle->flags.fleeStoppedMs >= needStop * 1000.f)
        {
            for (auto pedRef : vehicle->GetCurrentOccupants())
            {
                auto ped = Peds::GetPed(pedRef);
                if (!ped) continue;
                // so marca willSurrender; AI cuida de sair do carro
                if (!ped->flags.willKillCops)
                {
                    ped->flags.willSurrender = true;
                    ped->flags.isFleeing = false;
                }
            }
        }
    }
    if (s_reissueAccum >= (CHASE_REISSUE_MS > 400 ? CHASE_REISSUE_MS : 1200))
        s_reissueAccum = 0;
}


void Chase::StartChaseWithVehicle(Vehicle* vehicle)
{
	fileLog->Log("Chase: StartChaseWithVehicle");

	if (!vehicle) return;

	// Garante icone do veiculo SEMPRE, mesmo se falhar a troca do motorista
	vehicle->ShowBlip(COLOR_CRIMINAL);
	vehicle->flags.showWidget = true;

	if (std::find(vehiclesInChase.begin(), vehiclesInChase.end(), vehicle) == vehiclesInChase.end())
		vehiclesInChase.push_back(vehicle);

	auto oldDriver = Peds::GetPed(vehicle->GetCurrentDriver());

	if(oldDriver == nullptr) return;


    auto driverModelId = GET_ACTOR_MODEL(oldDriver->ref);

    REMOVE_CHAR_FROM_CAR_MAINTAIN_POSITION(oldDriver->ref, vehicle->ref);
    
    auto newDriverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(vehicle->ref, PedType::CivMale, driverModelId);
    auto driver = Peds::RegisterPed(newDriverRef);

    driver->CopyFrom(*oldDriver);
    
    oldDriver->DestroyImmediate();

    // Motor precisa estar ligado: a ordem de parada desliga o motor e a fuga atrasada falhava
    SET_CAR_ENGINE_OPERATION(vehicle->ref, true);
    SET_CAR_TRAFFIC_BEHAVIOUR(vehicle->ref, DrivingMode::AvoidCars);
    SET_CAR_TO_PSYCHO_DRIVER(vehicle->ref);
    SET_CAR_MAX_SPEED(vehicle->ref, CHASE_VEHICLE_MAX_SPEED);
    {
        auto p = GetCarPosition(vehicle->ref);
        vehicle->flags.fleeStartX = p.x;
        vehicle->flags.fleeStartY = p.y;
        vehicle->flags.fleeStartZ = p.z;
        vehicle->flags.fleeStartSet = true;
        vehicle->flags.fleeStoppedMs = 0;
    }


    vehicle->SetOwners();
    vehicle->ShowBlip(COLOR_CRIMINAL);
    vehicle->flags.showWidget = true; // icone no veiculo durante fuga

    for(auto pedRef : vehicle->GetCurrentOccupants())
    {
        auto ped = Peds::GetPed(pedRef);
        if(!ped) continue;

        // Em fuga veicular: nao fica parado apos batida
        ped->flags.willSurrender = false;
        ped->flags.isFleeing = true;
        ped->flags.hasSurrended = false;
        ped->flags.forceStayInVehicle = false; // pode descer apos batida
        ped->ShowBlip(COLOR_CRIMINAL);
        Criminals::AddCriminal(ped);

        if(ped->flags.willKillCops)
        {
            ModelLoader::AddModelToLoad(346);
            ModelLoader::LoadAll([ped]() {
                if (ped && ACTOR_DEFINED(ped->ref))
                    GIVE_ACTOR_WEAPON(ped->ref, 22, 100);
            });
        }
    }
}

void Chase::OnVehicleDestroyed(Vehicle* vehicle)
{
    vehiclesInChase.erase(std::remove(vehiclesInChase.begin(), vehiclesInChase.end(), vehicle), vehiclesInChase.end());
}

void Chase::PruneInvalid()
{
    for (int i = (int)vehiclesInChase.size() - 1; i >= 0; i--)
    {
        Vehicle* v = vehiclesInChase[i];
        if (!Vehicles::IsValid(v))
            vehiclesInChase.erase(vehiclesInChase.begin() + i);
    }
}

void Chase::AbortChase()
{
    for(auto vehicle : vehiclesInChase)
    {
        if (!Vehicles::IsRegistered(vehicle)) continue; // ponteiro ja apagado
        vehicle->RemoveBlips();
        vehicle->flags.fleeRolled = false;

        auto occupants = vehicle->GetCurrentOccupants();
        for(auto pedRef : occupants)
        {
            auto ped = Peds::GetPed(pedRef);
            Criminals::RemoveCriminal(ped);
        }
    }

    vehiclesInChase.clear();
}

bool Chase::IsVehicleRunningFromCops(Vehicle* vehicle)
{
    return std::find(vehiclesInChase.begin(), vehiclesInChase.end(), vehicle) != vehiclesInChase.end();
}