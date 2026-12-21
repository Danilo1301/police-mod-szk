#include "StolenCarCallout.h"

#include "../AudioCollection.h"
#include "../RadioSounds.h"
#include "../BottomMessage.h"
#include "../ScriptTask.h"
#include "../CleoFunctions.h"
#include "../ATMSystem.h"
#include "../ModelLoader.h"
#include "../Peds.h"
#include "../Criminals.h"
#include "../Callouts.h"
#include "../Vehicles.h"
#include "../CalloutVehicles.h"

extern bool g_calloutReached;

std::string StolenCarCallout::GetBroadcastMessage()
{
    return GetTranslatedText("callout_stolen_vehicle");
}

AudioVariationGroup* StolenCarCallout::GetBroadcastAudio()
{
    return audioCalloutStolenCar;
}

void StolenCarCallout::OnAccept()
{
    BottomMessage::SetMessage(GetTranslatedText("t_go_to_the_vehicle_on_map"), 3000);

    const float CALLOUT_DISTANCE = 800.0f;

    auto playerActor = GET_PLAYER_ACTOR(0);
    // Garante pelo menos ~250m de distancia do player
    float distX = 0, distY = 0;
    for (int tries = 0; tries < 12; ++tries)
    {
        distX = (float)getRandomNumber(-CALLOUT_DISTANCE, CALLOUT_DISTANCE);
        distY = (float)getRandomNumber(-CALLOUT_DISTANCE, CALLOUT_DISTANCE);
        if (distX*distX + distY*distY >= 250.0f*250.0f) break;
        if (tries == 11) { distX = 300.0f; distY = 200.0f; }
    }

    float x = 0, y = 0, z = 0;
    STORE_COORDS_FROM_ACTOR_WITH_OFFSET(playerActor, distX, distY, 0, &x, &y, &z);

    auto carNodePosition = GET_CLOSEST_CAR_NODE(x, y, z);

    int marker = CreateMarker(carNodePosition.x, carNodePosition.y, carNodePosition.z, 0, 3, 3);

    ScriptTask* taskAproach = new ScriptTask("aproach_callout");
    taskAproach->onBegin = []() {

    };
    // Exige chegar perto (60m). Antes era 150m e finalizava cedo demais.
    auto seenFar = std::make_shared<bool>(false);
    taskAproach->onExecute = [carNodePosition, seenFar]() {

        auto playerPosition = GetPlayerPosition();
        auto distance = distanceBetweenPoints(playerPosition, carNodePosition);

        if (distance > 200.0f)
            *seenFar = true;

        // So completa se ja esteve longe (ou spawn ja distante) E chegou a 60m
        if (distance > 60.0f) return SCRIPT_KEEP_GOING;
        if (!*seenFar && distance < 60.0f)
        {
            // Spawn caiu perto demais: ainda marca como ok apos 60m
            return SCRIPT_SUCCESS;
        }
        return SCRIPT_SUCCESS;
    };
    taskAproach->onComplete = [marker, carNodePosition]() {
        
        g_calloutReached = true;

        DISABLE_MARKER(marker);

        BottomMessage::SetMessage(GetTranslatedText("t_approach_the_suspect_vehicle"), 4000);

        // ID vem do vehiclescallouts.ini (suporta addons / IDs altos)
        CalloutVehicles::Reload();
        int vehicleModel = CalloutVehicles::GetRandomVehicleModelId();
        int driverModel = 20;

        // allowAnyPed=true no veiculo libera IDs altos (estilo DualPatrol/Backup)
        ModelLoader::AddModelToLoad(vehicleModel, true);
        ModelLoader::AddModelToLoad(driverModel);
        ModelLoader::LoadAll([vehicleModel, driverModel, carNodePosition]() {

            int carRef = CREATE_CAR_AT(vehicleModel, carNodePosition.x, carNodePosition.y, carNodePosition.z);

            auto car = Vehicles::RegisterVehicle(carRef);
            car->originalDoc.isStolen = true;
            car->currentDoc.isStolen = true;
            car->ShowBlip(COLOR_CRIMINAL);

            auto driverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(carRef, PedType::CivMale, driverModel);
            auto driver = Peds::RegisterPed(driverRef);

            Criminals::AddCriminal(driver);

            REMOVE_REFERENCES_TO_CAR(carRef);
            SET_CAR_ENGINE_OPERATION(carRef, true);
            SET_CAR_TO_PSYCHO_DRIVER(carRef);
        });
    };
    taskAproach->Start();
}