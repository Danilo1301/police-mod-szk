#include "ScientificPoliceCallout.h"
#include "../AudioCollection.h"
#include "../BottomMessage.h"
#include "../Callouts.h"
#include "../CleoFunctions.h"
#include "../ModelLoader.h"
#include "../Peds.h"
#include "../Vehicles.h"
#include "../Vehicle.h"
#include "../ScriptTask.h"
#include <cmath>
#include <vector>
#include "FarCalloutPoint.h"

extern bool g_calloutReached;

// Cena da Policia Cientifica: viaturas + contagem de corpos
static std::vector<int> g_scienceSceneVehicles;
static int g_scienceBodiesRemaining = 0;
static bool g_scienceLeaveTriggered = false;

static void ScienceVehiclesLeave()
{
    if (g_scienceLeaveTriggered)
        return;
    g_scienceLeaveTriggered = true;

    BottomMessage::SetMessage(GetTranslatedText("t_forensics_team_leaving"), 3500);

    for (int cr : g_scienceSceneVehicles)
    {
        if (!CAR_DEFINED(cr))
            continue;
        auto v = Vehicles::GetVehicle(cr);
        if (!v || !Vehicles::IsValid(v))
            continue;

        // Policiais reentram e vao embora
        WAIT(500, [cr]() {
            if (!CAR_DEFINED(cr))
                return;
            auto v = Vehicles::GetVehicle(cr);
            if (!v || !Vehicles::IsValid(v))
                return;

            // Tenta colocar ocupantes de volta (os que estao perto)
            auto pos = v->GetPosition();
            for (auto& pair : Peds::GetPedsMap())
            {
                auto* ped = pair.second;
                if (!ped || !ACTOR_DEFINED(ped->ref))
                    continue;
                if (distanceBetweenPoints(ped->GetPosition(), pos) > 25.0f)
                    continue;
                if (IS_CHAR_IN_ANY_CAR(ped->ref))
                    continue;
                // Sobe como passageiro/motorista se houver vaga
                int seat = -1;
                if (!v->HasDriver())
                    ENTER_CAR_AS_DRIVER_AS_ACTOR(ped->ref, cr, 2000);
                else
                    ACTOR_ENTER_CAR_PASSENGER_SEAT(ped->ref, cr, 2000, 0);
            }

            WAIT(1500, [cr]() {
                if (!CAR_DEFINED(cr))
                    return;
                auto v = Vehicles::GetVehicle(cr);
                if (!v || !Vehicles::IsValid(v))
                    return;
                ENABLE_CAR_SIREN(cr, false);
                SET_CAR_ENGINE_OPERATION(cr, true);
                SET_CAR_MAX_SPEED(cr, 28.0f);
                SET_CAR_TRAFFIC_BEHAVIOUR(cr, DrivingMode::AvoidCars);
                auto driver = Peds::GetPed(v->GetCurrentDriver());
                if (driver && ACTOR_DEFINED(driver->ref))
                    driver->StartDrivingRandomly();
                REMOVE_REFERENCES_TO_CAR(cr);
            });
        });
    }

    g_scienceSceneVehicles.clear();
}

void NotifyForensicBodyRemoved()
{
    if (g_scienceBodiesRemaining <= 0)
        return;
    g_scienceBodiesRemaining--;
    if (g_scienceBodiesRemaining <= 0)
        ScienceVehiclesLeave();
}

static CVector ScienceRoadNode(float minD, float maxD)
{
    return PickCalloutPointInRange(minD, maxD, false);
}

std::string ScientificPoliceCallout::GetBroadcastMessage()
{
    return GetTranslatedText("callout_scientific");
}

AudioVariationGroup* ScientificPoliceCallout::GetBroadcastAudio()
{
    return audioCalloutScientificPolice;
}

void ScientificPoliceCallout::OnAccept()
{
    BottomMessage::SetMessage(GetTranslatedText("science_search_area"), 4000);

    g_scienceSceneVehicles.clear();
    g_scienceBodiesRemaining = 0;
    g_scienceLeaveTriggered = false;

    float minD = 400.0f, maxD = 2000.0f;
    if (SCIENCE_FAR_CALLOUTS)
    {
        minD = (float)SCIENCE_FAR_MIN_METERS;
        maxD = (float)SCIENCE_FAR_MAX_METERS;
    }
    CVector pos = ScienceRoadNode(minD, maxD);
    int marker = CreateMarker(pos.x, pos.y, pos.z, 0, 3, 3);

    ScriptTask* task = new ScriptTask("scientific_approach");
    task->onBegin = []() {};
    task->onExecute = [pos]() {
        return FarDist2D(GetPlayerPosition(), pos) > 80.0 ? SCRIPT_KEEP_GOING : SCRIPT_SUCCESS;
    };
    task->onComplete = [pos0 = pos, marker]() {
        CVector pos = ResolveCalloutPointAtArrival(pos0, false);
        g_calloutReached = true;
        DISABLE_MARKER(marker);
        if (g_activeCalloutMarker == marker)
            g_activeCalloutMarker = -1;

        BottomMessage::SetMessage(GetTranslatedText("science_scene_found"), 4000);

        ModelLoader::AddModelToLoad(SCIENCE_VEHICLE_MODEL_ID);
        ModelLoader::AddModelToLoad(SCIENCE_PED_MODEL_ID, true);
        ModelLoader::AddModelToLoad(416);
        ModelLoader::AddModelToLoad(274, true);

        // Prepara 1..5 corpos com skins distintas e posicoes separadas
        int count = getRandomNumber(1, 5);
        std::vector<int> skins;
        std::vector<CVector> bodyPos;
        for (int i = 0; i < count; i++)
        {
            float a = (float)getRandomNumber(0, 359) * 0.017453292f;
            float d = 2.5f + (float)i * 2.0f + (float)getRandomNumber(0, 3);
            auto bp = STORE_PED_PATH_COORDS_CLOSEST_TO(pos.x + cosf(a) * d, pos.y + sinf(a) * d, pos.z);
            // Evita sobreposicao
            for (int tries = 0; tries < 8; tries++)
            {
                bool ok = true;
                for (auto& op : bodyPos)
                {
                    if (distanceBetweenPoints(bp, op) < 2.0f)
                    {
                        ok = false;
                        break;
                    }
                }
                if (ok)
                    break;
                a = (float)getRandomNumber(0, 359) * 0.017453292f;
                d = 3.0f + (float)getRandomNumber(2, 12);
                bp = STORE_PED_PATH_COORDS_CLOSEST_TO(pos.x + cosf(a) * d, pos.y + sinf(a) * d, pos.z);
            }
            bodyPos.push_back(bp);
            int skin = GetSafeRandomPedSkin();
            if (skin <= 0)
                skin = 7;
            skins.push_back(skin);
            ModelLoader::AddModelToLoad(skin);
        }

        ModelLoader::LoadAll([pos, skins, bodyPos, count]() {
            if (!HAS_MODEL_LOADED(SCIENCE_VEHICLE_MODEL_ID) || !HAS_MODEL_LOADED(SCIENCE_PED_MODEL_ID))
                return;

            auto pp = GET_CLOSEST_CAR_NODE(pos.x - 14, pos.y - 6, pos.z);
            auto ap = GET_CLOSEST_CAR_NODE(pos.x + 14, pos.y + 6, pos.z);
            if (distanceBetweenPoints(pp, ap) < 10)
            {
                ap.x = pos.x + 18;
                ap.y = pos.y + 8;
                ap.z = pos.z;
            }

            auto spawnUnit = [](int model, int pedModel, CVector p, CVector look, int occupants) {
                int cr = CREATE_CAR_AT(model, p.x, p.y, p.z);
                if (!CAR_DEFINED(cr))
                    return;
                auto car = Vehicles::RegisterVehicle(cr);
                if (!car)
                    return;
                car->flags.isBackup = true;
                car->ShowBlip(COLOR_POLICE);
                float dx = look.x - p.x, dy = look.y - p.y;
                SET_CAR_Z_ANGLE(cr, atan2f(-dx, dy) * 57.2957795f);
                if (occupants < 1)
                    occupants = 1;
                if (occupants > 4)
                    occupants = 4;
                int dr = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(cr, PedType::Special, pedModel);
                if (ACTOR_DEFINED(dr))
                    Peds::RegisterPed(dr);
                for (int i = 1; i < occupants; i++)
                {
                    int pr = CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT(cr, PedType::Special, pedModel, i - 1);
                    if (ACTOR_DEFINED(pr))
                        Peds::RegisterPed(pr);
                }
                car->SetOwners();
                SET_CAR_ENGINE_OPERATION(cr, true);
                ENABLE_CAR_SIREN(cr, true);
                if (car->ptr)
                {
                    uint8_t* flags = (uint8_t*)((uintptr_t)car->ptr + 0x42D + 4);
                    *flags |= 0x80;
                }
                g_scienceSceneVehicles.push_back(cr);
                WAIT(2500, [cr]() {
                    if (!CAR_DEFINED(cr))
                        return;
                    auto v = Vehicles::GetVehicle(cr);
                    if (v)
                        v->MakeAllOccupantsLeaveReliable();
                });
            };

            spawnUnit(SCIENCE_VEHICLE_MODEL_ID, SCIENCE_PED_MODEL_ID, pp, pos, SCIENCE_VEHICLE_OCCUPANTS);
            if (HAS_MODEL_LOADED(416) && HAS_MODEL_LOADED(274))
                spawnUnit(416, 274, ap, pos, 1);

            // Spawna TODOS os corpos de uma vez (1 a 5)
            int spawned = 0;
            for (int i = 0; i < count && i < (int)skins.size(); i++)
            {
                int skin = skins[i];
                if (!HAS_MODEL_LOADED(skin))
                    continue;
                auto bp = bodyPos[i];
                int r = CREATE_ACTOR_PEDTYPE(PedType::CivMale, skin, bp.x, bp.y, bp.z);
                if (!ACTOR_DEFINED(r))
                    continue;
                auto p = Peds::RegisterPed(r);
                if (!p)
                    continue;
                p->flags.isForensicBody = true;
                p->flags.isInconcious = true;
                p->flags.showWidget = true;
                SET_ACTOR_HEALTH(r, 100);
                CLEAR_ACTOR_TASK(r);
                PERFORM_ANIMATION_AS_ACTOR(r, "KO_skid_front", "PED", 4.0f, 0, 1, 1, 1, -1);
                p->ShowBlip(CRGBA(255, 50, 50));
                spawned++;
            }
            g_scienceBodiesRemaining = spawned;
            if (g_scienceBodiesRemaining < 1)
                g_scienceBodiesRemaining = 1;
        });
    };
    task->Start();
}
