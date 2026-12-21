#include "DisputeCallout.h"
#include "../AudioCollection.h"

#include "../BottomMessage.h"
#include "../CleoFunctions.h"
#include "../ScriptTask.h"
#include "../ModelLoader.h"
#include "../Peds.h"
#include "../Callouts.h"

#include <vector>
#include <cmath>

extern bool g_calloutReached;

// No de pedestre entre 200m e 1500m do player
static CVector GetPedPathInRange(float minDist, float maxDist)
{
    auto player = GetPlayerPosition();
    std::vector<CVector> ok;

    for (int i = 0; i < 24; i++)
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

    // fallback
    return STORE_PED_PATH_COORDS_CLOSEST_TO(player.x + 400.0f, player.y + 400.0f, player.z);
}

std::string DisputeCallout::GetBroadcastMessage()
{
    return GetTranslatedText("callout_dispute");
}

AudioVariationGroup* DisputeCallout::GetBroadcastAudio()
{
    // Audio opcional: se o WAV nao existir, o grupo fica vazio e o sistema toca sem voz, sem crash.
    return audioCalloutDispute;
}

int DisputeCallout::GetWeight() const
{
    // Peso moderado para a ocorrencia aparecer no sorteio.
    return 70;
}

void DisputeCallout::OnAccept()
{
    BottomMessage::SetMessage(GetTranslatedText("t_search_marked_area_on_radar"), 4000);

    CVector position = GetPedPathInRange(200.0f, 1200.0f);
    // De longe: SO o blip amarelo pequeno padrao (igual as outras ocorrencias). O circulo vermelho grande
    // so aparece quando o player chega perto (onComplete abaixo).
    g_kidnapRegionActive = false;
    int marker = CreateMarker(position.x, position.y, position.z, 0, 3, 3);

    ScriptTask* taskApproach = new ScriptTask("dispute_approach");
    taskApproach->onBegin = []() {};
    taskApproach->onExecute = [position]() {
        if (distanceBetweenPoints(GetPlayerPosition(), position) > 250.0f)
            return SCRIPT_KEEP_GOING;
        return SCRIPT_SUCCESS;
    };
    taskApproach->onComplete = [position, marker]() {
        g_calloutReached = true;
        DISABLE_MARKER(marker);
        BottomMessage::SetMessage(GetTranslatedText("t_person_attacking_pedestrians"), 4500);

        // Um agressor + dois pedestres para dar a sensacao de uma briga acontecendo na rua.
        int skinAtk = GetSafeRandomPedSkin();
        int skinVic1 = GetSafeRandomPedSkin();
        int skinVic2 = GetSafeRandomPedSkin();
        if (skinAtk <= 0) skinAtk = 7;
        if (skinVic1 <= 0 || skinVic1 == skinAtk) skinVic1 = 19;
        if (skinVic2 <= 0 || skinVic2 == skinAtk || skinVic2 == skinVic1) skinVic2 = 23;

        ModelLoader::AddModelToLoad(skinAtk);
        ModelLoader::AddModelToLoad(skinVic1);
        ModelLoader::AddModelToLoad(skinVic2);
        ModelLoader::LoadAll([skinAtk, skinVic1, skinVic2, position]() {
            // Se a ocorrencia foi cancelada enquanto os modelos carregavam, nao crie peds fora do contexto.
            if (!Callouts::IsInCallout())
                return;

            if (!HAS_MODEL_LOADED(skinAtk) || !HAS_MODEL_LOADED(skinVic1) || !HAS_MODEL_LOADED(skinVic2))
                return;

            auto ground = STORE_PED_PATH_COORDS_CLOSEST_TO(position.x, position.y, position.z);
            if (ground.z < -50.0f || ground.z > 800.0f)
                return;

            int atkRef = CREATE_ACTOR_PEDTYPE(PedType::CivMale, skinAtk,
                                               ground.x, ground.y, ground.z);
            if (!ACTOR_DEFINED(atkRef)) return;
            auto atk = Peds::RegisterPed(atkRef);
            if (!atk) {
                if (ACTOR_DEFINED(atkRef)) DESTROY_ACTOR(atkRef);
                return;
            }

            atk->flags.willSurrender = false;
            atk->flags.willKillCops = false;
            atk->flags.showWidget = true;
            SET_ACTOR_HEALTH(atkRef, 100.0f); // V195: vida de NPC normal

            // Faca: deixa a agressao visualmente clara, mas o alvo continua sendo civil.
            GIVE_ACTOR_WEAPON(atkRef, 4, 1);
            SET_CURRENT_ACTOR_WEAPON(atkRef, 4);

            auto spawnVictim = [](int skin, const CVector& base, float dx, float dy) -> int {
                auto pos = STORE_PED_PATH_COORDS_CLOSEST_TO(base.x + dx, base.y + dy, base.z);
                int ref = CREATE_ACTOR_PEDTYPE(PedType::CivMale, skin, pos.x, pos.y, pos.z);
                return ref;
            };

            int vic1Ref = spawnVictim(skinVic1, ground, 3.0f, 1.0f);
            int vic2Ref = spawnVictim(skinVic2, ground, -3.0f, -1.0f);
            if (!ACTOR_DEFINED(vic1Ref) && !ACTOR_DEFINED(vic2Ref)) {
                if (ACTOR_DEFINED(atkRef)) DESTROY_ACTOR(atkRef);
                Peds::RemovePed(atkRef);
                return;
            }

            Ped* vic1 = ACTOR_DEFINED(vic1Ref) ? Peds::RegisterPed(vic1Ref) : nullptr;
            Ped* vic2 = ACTOR_DEFINED(vic2Ref) ? Peds::RegisterPed(vic2Ref) : nullptr;

            // Se o registro falhar, nao deixe um actor sem dono solto no mundo.
            if (!vic1 && ACTOR_DEFINED(vic1Ref)) {
                DESTROY_ACTOR(vic1Ref);
                vic1Ref = -1;
            }
            if (!vic2 && ACTOR_DEFINED(vic2Ref)) {
                DESTROY_ACTOR(vic2Ref);
                vic2Ref = -1;
            }
            if (vic1Ref <= 0 && vic2Ref <= 0) {
                if (ACTOR_DEFINED(atkRef)) DESTROY_ACTOR(atkRef);
                Peds::RemovePed(atkRef);
                return;
            }

            // A vitima mais proxima foge primeiro; a segunda entra na confusao logo depois.
            if (vic1Ref > 0 && ACTOR_DEFINED(vic1Ref) && ACTOR_DEFINED(atkRef))
                FLEE_FROM_ACTOR(vic1Ref, atkRef, 100.0f, 3500);
            if (vic2Ref > 0 && ACTOR_DEFINED(vic2Ref) && ACTOR_DEFINED(atkRef))
                FLEE_FROM_ACTOR(vic2Ref, atkRef, 100.0f, 3500);

            if (vic1Ref > 0 && ACTOR_DEFINED(vic1Ref) && !ACTOR_DEAD(vic1Ref)
                && ACTOR_DEFINED(atkRef) && !ACTOR_DEAD(atkRef))
                KILL_ACTOR(atkRef, vic1Ref);

            int* pAttackTimer = new int(0);
            int* pBlipTimer = new int(0);
            int* pVictimTimer = new int(0);

            g_kidnapRegionPos = GetPedPosition(atkRef);
            g_kidnapRegionActive = true;

            ScriptTask* monitor = new ScriptTask("dispute_street_assault");
            monitor->onBegin = []() {};
            monitor->onExecute = [atkRef, vic1Ref, vic2Ref, pAttackTimer, pBlipTimer, pVictimTimer, vic1, vic2]() {
                if (!Callouts::IsInCallout()) {
                    g_kidnapRegionActive = false;
                    if (ACTOR_DEFINED(atkRef)) QueueDestroyPed(atkRef);
                    if (vic1 && Peds::IsValid(vic1) && ACTOR_DEFINED(vic1Ref)) vic1->QueueDestroy();
                    else if (vic1Ref > 0 && ACTOR_DEFINED(vic1Ref)) QueueDestroyPed(vic1Ref);
                    if (vic2 && Peds::IsValid(vic2) && ACTOR_DEFINED(vic2Ref)) vic2->QueueDestroy();
                    else if (vic2Ref > 0 && ACTOR_DEFINED(vic2Ref)) QueueDestroyPed(vic2Ref);
                    delete pAttackTimer;
                    delete pBlipTimer;
                    delete pVictimTimer;
                    return SCRIPT_CANCEL;
                }

                int dt = menuSZK ? menuSZK->deltaTime : 50;
                *pAttackTimer += dt;
                *pVictimTimer += dt;
                *pBlipTimer += dt;

                // Alterna entre os dois pedestres para o agressor continuar atacando.
                if (*pAttackTimer >= 2500) {
                    *pAttackTimer = 0;

                    // Depois da abordagem (rendeu / fugiu / revistando / algemado / inconsciente) quem comanda
                    // o agressor e a IA da abordagem. Antes o KILL_ACTOR era reenviado a cada 2,5 s e brigava
                    // com ela: o agressor ia e voltava devagar. Agora so ataca enquanto nao foi abordado.
                    bool underControl = false;
                    {
                        auto ap = Peds::GetPed(atkRef);
                        if (ap && Peds::IsValid(ap)) {
                            underControl = ap->flags.hasSurrended || ap->flags.isFleeing || ap->flags.isHandcuffed
                                        || ap->flags.isBeingFrisked || ap->flags.hasBeenFrisked
                                        || ap->flags.isInconcious || ap->flags.beeingEscorted;
                        }
                    }

                    if (!underControl && ACTOR_DEFINED(atkRef) && !ACTOR_DEAD(atkRef)) {
                        int target = -1;
                        if (vic1Ref > 0 && ACTOR_DEFINED(vic1Ref) && !ACTOR_DEAD(vic1Ref)) target = vic1Ref;
                        else if (vic2Ref > 0 && ACTOR_DEFINED(vic2Ref) && !ACTOR_DEAD(vic2Ref)) target = vic2Ref;

                        if (target > 0 && ACTOR_DEFINED(target) && !ACTOR_DEAD(target)) {
                            // Nao limpe a task antes do comando: no Android isso pode invalidar
                            // o estado interno do actor e provocar crash em ProcessCommands.
                            KILL_ACTOR(atkRef, target);
                        }
                    }
                }

                // Reforca a fuga da segunda vitima e mantem a cena dinamica.
                if (*pVictimTimer >= 3000) {
                    *pVictimTimer = 0;
                    if (ACTOR_DEFINED(atkRef) && !ACTOR_DEAD(atkRef)) {
                        if (vic1Ref > 0 && ACTOR_DEFINED(vic1Ref) && !ACTOR_DEAD(vic1Ref))
                            FLEE_FROM_ACTOR(vic1Ref, atkRef, 100.0f, 3500);
                        if (vic2Ref > 0 && ACTOR_DEFINED(vic2Ref) && !ACTOR_DEAD(vic2Ref))
                            FLEE_FROM_ACTOR(vic2Ref, atkRef, 100.0f, 3500);
                    }
                }

                // Atualiza o blip para acompanhar o agressor.
                if (*pBlipTimer >= 5000) {
                    *pBlipTimer = 0;
                    if (ACTOR_DEFINED(atkRef) && !ACTOR_DEAD(atkRef)) {
                        g_kidnapRegionPos = GetPedPosition(atkRef);
                        g_kidnapRegionActive = true;
                    }
                }

                return SCRIPT_KEEP_GOING;
            };
            monitor->onComplete = []() {};
            monitor->Start();
        });
    };
    taskApproach->Start();
}
