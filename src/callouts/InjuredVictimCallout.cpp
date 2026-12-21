#include "InjuredVictimCallout.h"

#include "../AudioCollection.h"
#include "../BottomMessage.h"
#include "../CleoFunctions.h"
#include "../ScriptTask.h"
#include "../ModelLoader.h"
#include "../Peds.h"
#include "../Callouts.h"
#include "../Checkpoint.h"
#include "../BackupUnits.h"
#include "FarCalloutPoint.h"

#include <vector>
#include <cmath>

extern bool g_calloutReached;
extern int g_calloutEndGraceMs;

// Flag: paciente de resgate foi spawnado com sucesso (evita "resgate concluido" falso)
bool g_rescuePatientSpawned = false;

// No de pedestre a uma faixa de distancia do player (ver FarCalloutPoint.h)
static CVector GetPedPathFarFromPlayer(float minDist, float maxDist)
{
    return PickCalloutPointInRange(minDist, maxDist, false);
}

std::string InjuredVictimCallout::GetBroadcastMessage()
{
    return GetTranslatedText("callout_injured_victim");
}

AudioVariationGroup* InjuredVictimCallout::GetBroadcastAudio()
{
    // Audio opcional futuro: pasta/key "callout_injured_victim"
    // Se nao houver arquivos, Callouts trata nullptr (silencio + unmute)
    return audioCalloutInjuredVictim;
}

int InjuredVictimCallout::GetWeight() const
{
    return 100;
}

int InjuredVictimCallout::GetLevel() const
{
    return 1;
}

void InjuredVictimCallout::OnAccept()
{
    BottomMessage::SetMessage(GetTranslatedText("t_search_marked_area_on_radar"), 4000);

    // Distancia normal ou longe (settings [resgate] far_callouts)
    float minD = 400.0f;
    float maxD = 2000.0f;
    if (RESCUE_FAR_CALLOUTS == 1)
    {
        minD = (float)RESCUE_FAR_MIN_METERS;
        maxD = (float)RESCUE_FAR_MAX_METERS;
    }
    CVector position = GetPedPathFarFromPlayer(minD, maxD);

    // Blip amarelo pequeno de aproximacao (igual outras ocorrencias) — SEM big circle
    g_kidnapRegionActive = false;
    g_rescuePatientSpawned = false;
    int approachMarker = CreateMarker(position.x, position.y, position.z, 0, 3, 3);

    ScriptTask* taskApproach = new ScriptTask("injured_approach");
    taskApproach->onBegin = []() {};
    taskApproach->onExecute = [position]() {
        if (FarDist2D(GetPlayerPosition(), position) > 80.0)
            return SCRIPT_KEEP_GOING;
        return SCRIPT_SUCCESS;
    };
    taskApproach->onComplete = [position0 = position, approachMarker]() {
        CVector position = ResolveCalloutPointAtArrival(position0, false);
        g_calloutReached = true;
        DISABLE_MARKER(approachMarker);
        if (g_activeCalloutMarker == approachMarker)
            g_activeCalloutMarker = -1;

        BottomMessage::SetMessage(GetTranslatedText("t_unconscious_victim_give_aid"), 4000);

        int skin = GetSafeRandomPedSkin();
        if (skin <= 0) skin = 7;

        ModelLoader::AddModelToLoad(skin);
        ModelLoader::LoadAll([skin, position]() {
            if (!HAS_MODEL_LOADED(skin)) return;

            auto ground = STORE_PED_PATH_COORDS_CLOSEST_TO(position.x, position.y, position.z);

            int patientCount = (getRandomNumber(1,100) <= 50) ? 2 : 1;
            auto spawnPatient = [skin](CVector pp) -> Ped* {
                int ref = CREATE_ACTOR_PEDTYPE(PedType::CivMale, skin, pp.x, pp.y, pp.z);
                if (!ACTOR_DEFINED(ref)) return nullptr;
                auto ped = Peds::RegisterPed(ref);
                if (!ped) { DESTROY_ACTOR(ref); return nullptr; }
                ped->flags.isInconcious = true; ped->flags.isRescuePatient = true; ped->flags.showWidget = true;
                ped->flags.willSurrender = true; ped->flags.willKillCops = false;
                SET_ACTOR_HEALTH(ref,100.0f); CLEAR_ACTOR_TASK(ref);
                PERFORM_ANIMATION_AS_ACTOR(ref,"KO_skid_front","PED",4.0f,0,1,1,1,-1);
                ped->ShowBlip(CRGBA(255,50,50)); return ped;
            };
            Ped* first = spawnPatient(ground);
            if (!first) return;
            if (patientCount == 2) {
                float ang=(float)getRandomNumber(0,359)*0.017453292f; float d=(float)getRandomNumber(2,5);
                CVector secondPos=STORE_PED_PATH_COORDS_CLOSEST_TO(ground.x+cosf(ang)*d,ground.y+sinf(ang)*d,ground.z);
                if(distanceBetweenPoints(secondPos,ground)<2.0f){secondPos.x=ground.x+cosf(ang)*4.0f;secondPos.y=ground.y+sinf(ang)*4.0f;}
                Ped* second=spawnPatient(secondPos);
                if(second && distanceBetweenPoints(second->GetPosition(),first->GetPosition())<1.8f) second->QueueDestroy();
            }

            g_rescuePatientSpawned = true;
            g_calloutEndGraceMs = 15000;

            // settings.ini [resgate] spawn_emergency_near_victim = 1
            if (RESCUE_SPAWN_EMERGENCY_NEAR_VICTIM == 1)
            {
                BackupUnits::SpawnStaticEmergencyNearVictim(ground);
            }
        });
    };
    taskApproach->Start();
}
