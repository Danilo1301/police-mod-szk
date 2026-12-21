#include "PursuitCallout.h"

#include "../AudioCollection.h"
#include "../BottomMessage.h"
#include "../ScriptTask.h"
#include "../CleoFunctions.h"
#include "../ModelLoader.h"
#include "../Peds.h"
#include "../Criminals.h"
#include "../Vehicles.h"
#include "../CalloutVehicles.h"
#include "../Chase.h"
#include "../BackupUnits.h"
#include "../AICop.h"
#include "../AIController.h"

extern bool g_calloutReached;

std::string PursuitCallout::GetBroadcastMessage()
{
    // English key expected in localizations; fallback string if missing
    auto t = GetTranslatedText("callout_pursuit_in_progress");
    if (t.empty() || t == "callout_pursuit_in_progress")
        return "~y~[DISPATCH] ~w~Pursuit in progress reported in the area";
    return t;
}

AudioVariationGroup* PursuitCallout::GetBroadcastAudio()
{
    // Prefer dedicated pursuit audio (assets/audios/callouts/pursuit.wav)
    // If missing, group is empty — GetRandomAudio() returns nullptr — no crash
    if (audioCalloutPursuit)
        return audioCalloutPursuit;
    return nullptr;
}

void PursuitCallout::OnAccept()
{
    BottomMessage::SetMessage(GetTranslatedText("t_go_to_the_vehicle_on_map"), 3000);

    const float CALLOUT_DISTANCE = 700.0f;
    auto playerActor = GET_PLAYER_ACTOR(0);
    auto distX = getRandomNumber(-(int)CALLOUT_DISTANCE, (int)CALLOUT_DISTANCE);
    auto distY = getRandomNumber(-(int)CALLOUT_DISTANCE, (int)CALLOUT_DISTANCE);

    float x = 0, y = 0, z = 0;
    STORE_COORDS_FROM_ACTOR_WITH_OFFSET(playerActor, (float)distX, (float)distY, 0, &x, &y, &z);
    auto carNodePosition = GET_CLOSEST_CAR_NODE(x, y, z);

    int marker = CreateMarker(carNodePosition.x, carNodePosition.y, carNodePosition.z, 0, 3, 3);

    ScriptTask* taskApproach = new ScriptTask("aproach_pursuit_callout");
    taskApproach->onBegin = []() {};
    taskApproach->onExecute = [carNodePosition]() {
        auto playerPosition = GetPlayerPosition();
        auto distance = distanceBetweenPoints(playerPosition, carNodePosition);
        if (distance > 150.0f) return SCRIPT_KEEP_GOING;
        return SCRIPT_SUCCESS;
    };
    taskApproach->onComplete = [marker, carNodePosition]() {
        g_calloutReached = true;
        DISABLE_MARKER(marker);

        BottomMessage::SetMessage(GetTranslatedText("t_dispatch_suspect_fleeing"), 4000);

        CalloutVehicles::Reload();
        int criminalCarModel = CalloutVehicles::GetRandomVehicleModelId();
        const int policeModels[3] = {596, 597, 598};
        int policeCarModel = policeModels[getRandomNumber(0, 2)];
        int officerModel = 280;
        int driverModel = 20;

        ModelLoader::AddModelToLoad(criminalCarModel, true);
        ModelLoader::AddModelToLoad(policeCarModel, true);
        ModelLoader::AddModelToLoad(officerModel, true);
        ModelLoader::AddModelToLoad(driverModel);
        ModelLoader::LoadAll([criminalCarModel, policeCarModel, officerModel, driverModel, carNodePosition]() {
            // Criminal car a bit ahead
            float cx = carNodePosition.x;
            float cy = carNodePosition.y;
            float cz = carNodePosition.z;

            int criminalCarRef = CREATE_CAR_AT(criminalCarModel, cx, cy, cz);
            if (criminalCarRef <= 0) return;
            auto criminalCar = Vehicles::RegisterVehicle(criminalCarRef);
            if (!criminalCar) return;
            criminalCar->originalDoc.isStolen = true;
            criminalCar->currentDoc.isStolen = true;
            criminalCar->ShowBlip(COLOR_CRIMINAL);

            auto driverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(criminalCarRef, PedType::CivMale, driverModel);
            auto driver = Peds::RegisterPed(driverRef);
            if (driver)
            {
                Criminals::AddCriminal(driver);
                driver->ShowBlip(COLOR_CRIMINAL);
                driver->flags.willSurrender = false;
                driver->flags.isFleeing = true;
            }

            REMOVE_REFERENCES_TO_CAR(criminalCarRef);
            SET_CAR_ENGINE_OPERATION(criminalCarRef, true);
            SET_CAR_TO_PSYCHO_DRIVER(criminalCarRef);
            SET_CAR_MAX_SPEED(criminalCarRef, 40.0f);
            Chase::StartChaseWithVehicle(criminalCar);

            // Police unit behind
            float ox = 0, oy = 0, oz = 0;
            STORE_COORDS_FROM_CAR_WITH_OFFSET(criminalCarRef, 0.0f, -18.0f, 0.0f, &ox, &oy, &oz);
            auto policeNode = GET_CLOSEST_CAR_NODE(ox, oy, oz);

            int policeCarRef = CREATE_CAR_AT(policeCarModel, policeNode.x, policeNode.y, policeNode.z);
            if (policeCarRef <= 0) return;
            auto policeCar = Vehicles::RegisterVehicle(policeCarRef);
            if (!policeCar) return;
            policeCar->ShowBlip(COLOR_POLICE);

            auto officerRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(policeCarRef, PedType::CivMale, officerModel);
            auto officer = Peds::RegisterPed(officerRef);
            (void)officer;

            REMOVE_REFERENCES_TO_CAR(policeCarRef);
            SET_CAR_ENGINE_OPERATION(policeCarRef, true);
            // Giroflex/sirene ligados
            ENABLE_CAR_SIREN(policeCarRef, true);
            if (policeCar->ptr)
            {
                uint8_t* flags = (uint8_t*)((uintptr_t)policeCar->ptr + 0x42D + 4);
                *flags |= 0x80;
            }
            // Nao usar so CAR_FOLLOW uma vez (fica tipo dual).
            // Marca como reforco e liga AICop = mesma IA de pedir reforco em fuga.
            policeCar->flags.isBackup = true;
            policeCar->SetOwners();
            SET_CAR_TRAFFIC_BEHAVIOUR(policeCarRef, DrivingMode::AvoidCars);
            SET_CAR_MAX_SPEED(policeCarRef, (float)CHASE_POLICE_MAX_SPEED);
            CAR_FOLLOW_CAR(policeCarRef, criminalCarRef, 7.0f);

            if (officer && Peds::IsValid(officer))
            {
                try {
                    ModelLoader::AddModelToLoad(346);
                    ModelLoader::LoadAll([officerRef]() {
                        if (ACTOR_DEFINED(officerRef))
                            GIVE_ACTOR_WEAPON(officerRef, 22, 100);
                    });
                    auto ai = new AICop();
                    AIController::AddAIToPed(officer, ai);
                    ai->Start();
                } catch (...) {}
            }
        });
    };
    taskApproach->Start();
}
