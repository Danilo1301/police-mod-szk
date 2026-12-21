#include "ScriptTask.h"

#include "ModelLoader.h"
#include "CleoFunctions.h"
#include "Peds.h"
#include "BottomMessage.h"
#include "TopMessage.h"
#include "Vehicles.h"
#include <memory>
#include <cmath>

ScriptTask::ScriptTask(std::string name)
{
    this->name = name;
}

void ScriptTask::Start()
{
    menuDebug->AddLine("task : " + name + " : start");

    if(onBegin) onBegin();

    CleoFunctions::AddWaitForFunction(name, [this]() {
        timePassedToTimeout += menuSZK->deltaTime;
        totalTimeElapsed += menuSZK->deltaTime;
        
        if(timeout > 0)
        {
            if(timePassedToTimeout >= timeout)
            {
                timePassedToTimeout = 0;
                if(onBegin) onBegin();
            }
        }

        if(onExecute)
        {
            int result = onExecute();
            scriptStatus = result;
        } else {
            scriptStatus = SCRIPT_SUCCESS;
        }

        return scriptStatus != SCRIPT_KEEP_GOING;
    }, [this]() {
        auto fn_onComplete = onComplete;
        auto fn_onCancel = onCancel;

        menuDebug->AddLine("task : " + name + " : completed");

        if(deleteOnComplete)
            delete this;

        if(scriptStatus == SCRIPT_SUCCESS)
        {
            if(fn_onComplete) fn_onComplete();
        } else {
            if(fn_onCancel) fn_onCancel();
        }
    });
}

void ScriptTask::SetStartAgainIfTimeout(int timeout)
{
    this->timeout = timeout;
}

void ScriptTask::MakeVehicleLeave(int vehicleRef)
{
    auto startPosition = GetCarPosition(vehicleRef);

    auto targetPosition = GET_CLOSEST_CAR_NODE(startPosition.x, startPosition.y + 1000, startPosition.z);

    SET_CAR_MAX_SPEED(vehicleRef, 20.0f);
    SET_CAR_TRAFFIC_BEHAVIOUR(vehicleRef, DrivingMode::StopForCarsIgnoreLights);
    CAR_DRIVE_TO(vehicleRef, targetPosition.x, targetPosition.y, targetPosition.z);
}

void ScriptTask::DriveAwayFast(int vehicleRef, int forceRemoveAfterMs)
{
    if (vehicleRef <= 0 || !CAR_DEFINED(vehicleRef)) return;

    auto pickDestination = [vehicleRef]() {
        auto carPos = GetCarPosition(vehicleRef);
        auto player = GetPlayerPosition();
        float base = atan2f(carPos.y - player.y, carPos.x - player.x)
                     + ((float)getRandomNumber(-45, 45)) * 0.017453292f;
        auto node = GET_CLOSEST_CAR_NODE(carPos.x + cosf(base) * 450.0f, carPos.y + sinf(base) * 450.0f, carPos.z);
        CAR_DRIVE_TO(vehicleRef, node.x, node.y, node.z);
    };

    auto elapsed = std::make_shared<int>(0);
    auto slow = std::make_shared<int>(0);
    auto forceRemove = std::make_shared<bool>(false);

    ScriptTask* t = new ScriptTask("drive_away_fast");
    t->onBegin = [vehicleRef, pickDestination]() {
        SET_CAR_ENGINE_OPERATION(vehicleRef, true);
        SET_CAR_TRAFFIC_BEHAVIOUR(vehicleRef, DrivingMode::AvoidCars);
        SET_CAR_MAX_SPEED(vehicleRef, 35.0f);
        pickDestination();
    };
    t->onExecute = [vehicleRef, pickDestination, elapsed, slow, forceRemove, forceRemoveAfterMs]() -> int {
        if (!CAR_DEFINED(vehicleRef)) return SCRIPT_SUCCESS;
        int dt = menuSZK ? menuSZK->deltaTime : 50;
        *elapsed += dt;

        if (CAR_SPEED(vehicleRef) < 2.0f) *slow += dt; else *slow = 0;
        if (*slow >= 3000) // parou (trancou em algo / semaforo): reemite com outro destino
        {
            *slow = 0;
            SET_CAR_ENGINE_OPERATION(vehicleRef, true);
            pickDestination();
        }

        double dist = distanceBetweenPoints(GetCarPosition(vehicleRef), GetPlayerPosition());
        if (forceRemoveAfterMs > 0 && *elapsed >= forceRemoveAfterMs && dist > 60.0)
        {
            *forceRemove = true;
            return SCRIPT_SUCCESS;
        }
        if (dist > 250.0 || *elapsed >= 120000) return SCRIPT_SUCCESS; // o despawn normal cuida do resto
        return SCRIPT_KEEP_GOING;
    };
    t->onComplete = [vehicleRef, forceRemove]() {
        if (!*forceRemove || !CAR_DEFINED(vehicleRef)) return;
        auto v = Vehicles::GetVehicle(vehicleRef);
        if (v && !v->IsPlayerInside())
        {
            v->HideBlip();
            v->QueueDestroy(true);
        }
    };
    t->Start();
}

void ScriptTask::CreateTest()
{
    // int pedModelId = 40;

    // ModelLoader::AddModelToLoad(pedModelId);

    // ModelLoader::LoadAll([pedModelId]() {
    //     auto playerActor = GetPlayerActor();
    //     auto playerPosition = GetPedPosition(playerActor);

    //     auto spawnPosition = STORE_PED_PATH_COORDS_CLOSEST_TO(playerPosition.x, playerPosition.y, playerPosition.z);
    //     auto targetPosition = spawnPosition;
    //     targetPosition.x += 10;

    //     auto pedRef = CREATE_ACTOR_PEDTYPE(PedType::CivMale, pedModelId, spawnPosition.x, spawnPosition.y, spawnPosition.z);
    //     auto ped = Peds::RegisterPed(pedRef);

    //     //

    //     ScriptTask* taskWalkToAnotherPoint = new ScriptTask("test_walk");
    //     taskWalkToAnotherPoint->SetStartAgainIfTimeout(8000);

    //     taskWalkToAnotherPoint->onBegin = [pedRef, targetPosition]() {
    //         BottomMessage::SetMessage(GetTranslatedText("t_running_task"), 1000);
    //         TASK_GO_TO_COORD_ANY_MEANS(pedRef, targetPosition.x, targetPosition.y, targetPosition.z, 6, false);
    //     };
    //     taskWalkToAnotherPoint->onExecute = [taskWalkToAnotherPoint, pedRef, targetPosition]() {
            
    //         auto distance = DistanceFromPed(pedRef, targetPosition);

    //         menuDebug->AddLine("distance to " + CVectorToString(targetPosition) + " is " + std::to_string(distance));

    //         if(distance > 3.0f)
    //         {
    //             return false;
    //         }

    //         return true;
    //     };
    //     taskWalkToAnotherPoint->onComplete = [ped]() {
            
    //         BottomMessage::SetMessage(GetTranslatedText("t_task_completed"), 3000);
    //         Objectives::ClearObjective();
            
    //     };
    //     taskWalkToAnotherPoint->Start();

    //     Objectives::SetObjective("Aguarde o ped chegar ao destino");
    // });
}