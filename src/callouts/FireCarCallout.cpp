#include "FireCarCallout.h"
#include "../AudioCollection.h"
#include "../BottomMessage.h"
#include "../Callouts.h"
#include "../CleoFunctions.h"
#include "../ModelLoader.h"
#include "../Peds.h"
#include "../Vehicles.h"
#include "../Vehicle.h"
#include "../ScriptTask.h"
#include "../BackupUnits.h"
#include <cmath>
#include <vector>
#include "FarCalloutPoint.h"

extern bool g_calloutReached;
extern int g_calloutEndGraceMs;
extern bool g_rescuePatientSpawned;

static CVector FireRoadNode(float minD, float maxD)
{
    return PickCalloutPointInRange(minD, maxD, true);
}

static bool PlayerIsFightingFire(int carRef, CVector carPos)
{
    int player = GetPlayerActor();
    if (!ACTOR_DEFINED(player))
        return false;

    auto ppos = GetPlayerPosition();
    float d = distanceBetweenPoints(ppos, carPos);
    if (d > 14.0f)
        return false;

    if (IS_CHAR_IN_ANY_CAR(player))
    {
        int veh = GetVehiclePedIsUsing(player);
        if (veh > 0 && CAR_DEFINED(veh) && GET_CAR_MODEL(veh) == 407)
            return d < 18.0f;
    }

    if (PedHasWeaponId(player, 42) && d < 10.0f)
        return true;

    return false;
}

std::string FireCarCallout::GetBroadcastMessage()
{
    return GetTranslatedText("callout_car_fire");
}

AudioVariationGroup* FireCarCallout::GetBroadcastAudio()
{
    return audioCalloutCarFire ? audioCalloutCarFire : audioRequestFirefighters;
}

void FireCarCallout::OnAccept()
{
    BottomMessage::SetMessage(GetTranslatedText("t_search_marked_area_on_radar"), 4000);

    float minD = 400.0f, maxD = 2000.0f;
    if (FIRE_FAR_CALLOUTS)
    {
        minD = (float)FIRE_FAR_MIN_METERS;
        maxD = (float)FIRE_FAR_MAX_METERS;
    }

    CVector pos = FireRoadNode(minD, maxD);
    int marker = CreateMarker(pos.x, pos.y, pos.z, 0, 3, 3);
    g_rescuePatientSpawned = false;

    ScriptTask* task = new ScriptTask("fire_car_approach");
    task->onBegin = []() {};
    task->onExecute = [pos]() {
        return FarDist2D(GetPlayerPosition(), pos) > 80.0 ? SCRIPT_KEEP_GOING : SCRIPT_SUCCESS;
    };
    task->onComplete = [pos0 = pos, marker]() {
        CVector pos = ResolveCalloutPointAtArrival(pos0, true);
        g_calloutReached = true;
        DISABLE_MARKER(marker);
        if (g_activeCalloutMarker == marker)
            g_activeCalloutMarker = -1;

        BottomMessage::SetMessage(GetTranslatedText("t_vehicle_fire_put_it_out"), 4500);

        const int carModels[] = { 405, 421, 445, 466, 478, 479, 529, 540, 547, 550, 551, 566 };
        int carModel = carModels[getRandomNumber(0, (int)(sizeof(carModels) / sizeof(carModels[0])) - 1)];
        int skin = GetSafeRandomPedSkin();
        if (skin <= 0)
            skin = 7;

        ModelLoader::AddModelToLoad(carModel);
        ModelLoader::AddModelToLoad(skin);
        ModelLoader::LoadAll([pos, carModel, skin]() {
            if (!HAS_MODEL_LOADED(carModel))
            {
                REQUEST_MODEL(carModel);
                LOAD_REQUESTED_MODELS();
            }
            if (!HAS_MODEL_LOADED(carModel))
                return;

            auto ground = GET_CLOSEST_CAR_NODE(pos.x, pos.y, pos.z);
            int carRef = CREATE_CAR_AT(carModel, ground.x, ground.y, ground.z);
            if (!CAR_DEFINED(carRef))
                return;

            auto car = Vehicles::RegisterVehicle(carRef);
            if (!car)
                return;

            // Parado / "ja sofreu batida" — nao anda sozinho
            SET_CAR_ENGINE_OPERATION(carRef, false);
            SET_CAR_MAX_SPEED(carRef, 0.0f);
            FREEZE_CAR_POSITION(carRef, true);
            SET_CAR_HEALTH(carRef, 280);
            SET_CAR_IMMUNITIES(carRef, 0, 0, 1, 0, 0);
            car->flags.isBackup = true;
            car->ShowBlip(CRGBA(255, 100, 20));

            // Garante extinguidor (model 366 obrigatorio)
            int player = GetPlayerActor();
            if (ACTOR_DEFINED(player))
            {
                ModelLoader::AddModelToLoad(366);
                ModelLoader::LoadAll([player]() {
                    if (!ACTOR_DEFINED(player) || !HAS_MODEL_LOADED(366)) return;
                    GIVE_ACTOR_WEAPON(player, 42, 200);
                    SET_CURRENT_ACTOR_WEAPON(player, 42);
                });
            }

            // Corpo inconsciente no chao (sempre)
            {
                int vskin = skin;
                if (!HAS_MODEL_LOADED(vskin))
                {
                    REQUEST_MODEL(vskin);
                    LOAD_REQUESTED_MODELS();
                }
                if (!HAS_MODEL_LOADED(vskin))
                    vskin = 7;

                float a = (float)getRandomNumber(0, 359) * 0.017453292f;
                auto vp = STORE_PED_PATH_COORDS_CLOSEST_TO(
                    ground.x + cosf(a) * 3.5f,
                    ground.y + sinf(a) * 3.5f,
                    ground.z);
                if (vp.z < -50.0f || distanceBetweenPoints(vp, ground) > 20.0f)
                {
                    vp.x = ground.x + 3.0f;
                    vp.y = ground.y + 2.0f;
                    vp.z = ground.z;
                }

                int pref = CREATE_ACTOR_PEDTYPE(PedType::CivMale, vskin, vp.x, vp.y, vp.z);
                if (ACTOR_DEFINED(pref))
                {
                    auto ped = Peds::RegisterPed(pref);
                    if (ped)
                    {
                        ped->flags.isInconcious = true;
                        ped->flags.isRescuePatient = true;
                        ped->flags.showWidget = true;
                        ped->flags.willSurrender = true;
                        ped->flags.willKillCops = false;
                        SET_ACTOR_HEALTH(pref, 100.0f);
                        CLEAR_ACTOR_TASK(pref);
                        FREEZE_CHAR_POSITION(pref, true);
                        PERFORM_ANIMATION_AS_ACTOR(pref, "KO_skid_front", "PED", 4.0f, 0, 1, 1, 1, -1);
                        ped->ShowBlip(CRGBA(255, 50, 50));
                        g_rescuePatientSpawned = true;
                    }
                }
            }

            if (RESCUE_SPAWN_EMERGENCY_NEAR_VICTIM == 1)
                BackupUnits::SpawnStaticEmergencyNearVictim(ground);

            g_calloutEndGraceMs = 25000;

            // Chance de explodir quando o jogador chega perto; fogo continua apos
            bool* exploded = new bool(false);
            int explodeChance = getRandomNumber(1, 100); // 55% de chance
            bool willExplode = explodeChance <= 55;

            ScriptTask* monitor = new ScriptTask("fire_car_monitor");
            monitor->onBegin = []() {};
            int* progress = new int(0);
            monitor->onExecute = [carRef, progress, exploded, willExplode]() {
                if (!CAR_DEFINED(carRef))
                {
                    delete progress;
                    delete exploded;
                    return SCRIPT_SUCCESS;
                }

                auto carPos = GetCarPosition(carRef);
                float distPlayer = distanceBetweenPoints(GetPlayerPosition(), carPos);

                // Explode uma vez ao se aproximar
                if (willExplode && !*exploded && distPlayer < 25.0f)
                {
                    *exploded = true;
                    FREEZE_CAR_POSITION(carRef, false);
                    EXPLODE_CAR(carRef);
                    // Reaplica fogo/visual de queimado apos explosao
                    WAIT(800, [carRef]() {
                        if (!CAR_DEFINED(carRef))
                            return;
                        FREEZE_CAR_POSITION(carRef, true);
                        SET_CAR_HEALTH(carRef, 200);
                        SET_CAR_ENGINE_OPERATION(carRef, false);
                        SET_CAR_MAX_SPEED(carRef, 0.0f);
                    });
                }

                bool fighting = PlayerIsFightingFire(carRef, carPos);
                if (fighting)
                {
                    float radius = 8.0f;
                    int player = GetPlayerActor();
                    if (ACTOR_DEFINED(player) && IS_CHAR_IN_ANY_CAR(player))
                    {
                        int veh = GetVehiclePedIsUsing(player);
                        if (veh > 0 && CAR_DEFINED(veh) && GET_CAR_MODEL(veh) == 407)
                            radius = 16.0f;
                    }
                    EXTINGUISH_FIRE_AT_POINT(carPos.x, carPos.y, carPos.z, radius);
                    (*progress) += (radius > 10.0f) ? 3 : 1;
                }

                int hp = GET_CAR_HEALTH(carRef);
                if (*progress >= 12)
                {
                    EXTINGUISH_FIRE_AT_POINT(carPos.x, carPos.y, carPos.z, 20.0f);
                    if (hp < 500)
                        SET_CAR_HEALTH(carRef, 650);
                    delete progress;
                    delete exploded;
                    return SCRIPT_SUCCESS;
                }

                // Mantem sucata/queimado
                if (hp > 350)
                    SET_CAR_HEALTH(carRef, 220);
                FREEZE_CAR_POSITION(carRef, true);
                SET_CAR_MAX_SPEED(carRef, 0.0f);

                return SCRIPT_KEEP_GOING;
            };
            monitor->onComplete = [carRef]() {
                if (CAR_DEFINED(carRef))
                {
                    auto p = GetCarPosition(carRef);
                    EXTINGUISH_FIRE_AT_POINT(p.x, p.y, p.z, 20.0f);
                    SET_CAR_HEALTH(carRef, 700);
                    FREEZE_CAR_POSITION(carRef, true);
                }
                BottomMessage::SetMessage(GetTranslatedText("t_fire_extinguished"), 3500);

                // Se a vitima ja foi levada/teleportada, viaturas do local vao embora
                bool patientStillHere = false;
                for (auto& kv : Peds::GetPedsMap())
                {
                    auto* ped = kv.second;
                    if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) continue;
                    if (ped->flags.isRescuePatient)
                    {
                        patientStillHere = true;
                        break;
                    }
                }
                if (!patientStillHere)
                    BackupUnits::DismissStaticEmergency();
            };
            monitor->Start();
        });
    };
    task->Start();
}
