#include "TransferCustodyCallout.h"
#include "../BottomMessage.h"
#include "../CleoFunctions.h"
#include "../ScriptTask.h"
#include "../ModelLoader.h"
#include "../Peds.h"
#include "../Vehicles.h"
#include "../Callouts.h"
#include "../AudioCollection.h"
#include "../pch.h"
#include "../BackupUnits.h"
#include <vector>
#include <cmath>

extern bool g_calloutReached;
extern int g_activeCalloutMarker;
extern AudioVariationGroup* audioCalloutTransferCustody;

static CVector GetPedPathInRange(float minDist, float maxDist)
{
    auto player = GetPlayerPosition();
    std::vector<CVector> ok;
    for (int i = 0; i < 28; i++)
    {
        float ang = (float)getRandomNumber(0, 359) * 0.017453292f;
        float dist = (float)getRandomNumber((int)minDist, (int)maxDist);
        float tx = player.x + cosf(ang) * dist;
        float ty = player.y + sinf(ang) * dist;
        auto node = STORE_PED_PATH_COORDS_CLOSEST_TO(tx, ty, player.z);
        if (node.z < -50.0f || node.z > 800.0f) continue;
        float d = distanceBetweenPoints(player, node);
        if (d >= minDist && d <= maxDist)
            ok.push_back(node);
    }
    if (!ok.empty())
        return ok[getRandomNumber(0, (int)ok.size() - 1)];
    return STORE_PED_PATH_COORDS_CLOSEST_TO(player.x + 500.0f, player.y + 500.0f, player.z);
}

std::string TransferCustodyCallout::GetBroadcastMessage()
{
    return GetTranslatedText("callout_transfer_custody");
}

AudioVariationGroup* TransferCustodyCallout::GetBroadcastAudio()
{
    return audioCalloutTransferCustody;
}

int TransferCustodyCallout::GetWeight() const { return 80; }
int TransferCustodyCallout::GetLevel() const { return 1; }

void TransferCustodyCallout::OnAccept()
{
    BottomMessage::SetMessage(GetTranslatedText("t_search_marked_area_on_radar"), 4000);

    CVector position = GetPedPathInRange(300.0f, 1500.0f);
    CVector road = GET_CLOSEST_CAR_NODE(position.x, position.y, position.z);
    if (road.z < -50.0f) road = position;

    int approachMarker = CreateMarker(position.x, position.y, position.z, 0, 3, 3);

    ScriptTask* taskApproach = new ScriptTask("transfer_custody_approach");
    taskApproach->onBegin = []() {};
    taskApproach->onExecute = [position]() {
        if (distanceBetweenPoints(GetPlayerPosition(), position) > 90.0f)
            return SCRIPT_KEEP_GOING;
        return SCRIPT_SUCCESS;
    };
    taskApproach->onComplete = [position, road, approachMarker]() {
        if (approachMarker > 0)
            DISABLE_MARKER(approachMarker);
        g_calloutReached = true;

        // Modelos: viatura 596/597/598, policial 280, 1-2 detidos
        int carModels[] = { 596, 597, 598 };
        int carModel = carModels[getRandomNumber(0, 2)];
        int copSkin = 280;
        int numSuspects = (getRandomNumber(0, 99) < 50) ? 2 : 1;

        std::vector<int> skins;
        for (int i = 0; i < numSuspects; i++)
            skins.push_back(getRandomNumber(7, 80)); // civ skins comuns

        ModelLoader::AddModelToLoad(carModel, true);
        ModelLoader::AddModelToLoad(copSkin, true);
        for (int sk : skins)
            ModelLoader::AddModelToLoad(sk, true);

        ModelLoader::LoadAll([position, road, carModel, copSkin, skins]() {
            if (!HAS_MODEL_LOADED(carModel) || !HAS_MODEL_LOADED(copSkin)) return;

            int car = CREATE_CAR_AT(carModel, road.x, road.y, road.z);
            Vehicle* veh = nullptr;
            int copDriver = 0, copPass = 0;
            if (car > 0)
            {
                SET_CAR_Z_ANGLE(car, (float)getRandomNumber(0, 359));
                LOCK_CAR_DOORS(car, 1);
                SET_CAR_ENGINE_OPERATION(car, true);
                veh = Vehicles::RegisterVehicle(car);

                // Policiais JA DENTRO da viatura (motorista + passageiro)
                copDriver = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(car, PedType::CivMale, copSkin);
                if (copDriver > 0)
                {
                    auto* cp = Peds::RegisterPed(copDriver);
                    if (cp) cp->ShowBlip(COLOR_POLICE);
                }
                copPass = CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT(car, PedType::CivMale, copSkin, 0);
                if (copPass > 0)
                {
                    auto* cp = Peds::RegisterPed(copPass);
                    if (cp) cp->ShowBlip(COLOR_POLICE);
                }
                if (veh)
                    veh->SetOwners(); // donos = policiais no carro (menu conduzir)

                // Giroflex + sirene ligados
                // sem sirene - so giroflex
                if (veh && veh->ptr)
                {
                    uint8_t* flags = (uint8_t*)((uintptr_t)veh->ptr + 0x42D + 4);
                    *flags |= 0x80;
                }
                BackupUnits::RegisterStaticGiroflexCar(car);
                // so giroflex (sem sirene) - igual guincho / dual patrol luzes gerais
                if (veh)
                {
                    veh->flags.isTransportUnit = true;
                    veh->flags.showWidget = true; // widget igual viatura de conducao
                    veh->ShowBlip(COLOR_POLICE);
                }

                // Reaplica sirene (RegisterStatic desliga sirene - forca de novo)
                // sem sirene - so giroflex

            }

            // Detidos FORA, ja com maos pra tras
            auto pedNode = STORE_PED_PATH_COORDS_CLOSEST_TO(position.x, position.y, position.z);
            for (size_t i = 0; i < skins.size(); i++)
            {
                int sk = skins[i];
                if (!HAS_MODEL_LOADED(sk)) continue;
                float ox = (float)i * 1.5f;
                int suspect = CREATE_ACTOR_PEDTYPE(PedType::CivMale, sk, pedNode.x + ox, pedNode.y + 2.0f, pedNode.z);
                if (suspect <= 0) continue;
                SET_CHAR_HEADING(suspect, (float)getRandomNumber(0, 359));
                auto* ped = Peds::RegisterPed(suspect);
                if (ped)
                {
                    ped->flags.showWidget = true;
                    ped->flags.isHandcuffed = true;
                    ped->SetAnim("bomber", "PED");
                    ped->PerformAnims();
                    ped->ShowBlip(COLOR_CRIMINAL);
                }
            }

            BottomMessage::SetMessage(GetTranslatedText("t_put_the_suspect_in_police_car"), 4500);

            // Quando o jogador chegar perto (~35m), policiais SAEM da viatura
            // (mantem giroflex/sirene no carro)
            if (car > 0 && (copDriver > 0 || copPass > 0))
            {
                int carRef = car;
                int dRef = copDriver;
                int pRef = copPass;
                ScriptTask* taskExit = new ScriptTask("transfer_cops_exit");
                taskExit->onBegin = []() {};
                taskExit->onExecute = [carRef, position]() {
                    if (!CAR_DEFINED(carRef)) return SCRIPT_SUCCESS;
                    float d = distanceBetweenPoints(GetPlayerPosition(), GetCarPosition(carRef));
                    if (d > 35.0f) return SCRIPT_KEEP_GOING;
                    return SCRIPT_SUCCESS;
                };
                taskExit->onComplete = [carRef, dRef, pRef]() {
                    if (CAR_DEFINED(carRef))
                    {
                        LOCK_CAR_DOORS(carRef, 1);
                        // sem sirene - so giroflex
                        auto* v = Vehicles::GetVehicle(carRef);
                        if (v && v->ptr)
                        {
                            uint8_t* flags = (uint8_t*)((uintptr_t)v->ptr + 0x42D + 4);
                            *flags |= 0x80;
                        }
                    }
                    auto leave = [](int pedRef) {
                        if (pedRef <= 0 || !ACTOR_DEFINED(pedRef)) return;
                        if (IS_CHAR_IN_ANY_CAR(pedRef))
                            EXIT_CAR_AS_ACTOR(pedRef);
                    };
                    leave(dRef);
                    leave(pRef);
                };
                taskExit->Start();
            }
        });
    };
    taskApproach->Start();
}
