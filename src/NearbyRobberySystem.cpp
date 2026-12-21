#include "NearbyRobberySystem.h"

#include "CleoFunctions.h"
#include "Peds.h"
#include "Ped.h"
#include "Criminals.h"
#include "BottomMessage.h"
//#include "Log.h"

#include <vector>
#include <cmath>

extern bool g_onService;
extern bool g_onACallout;
extern CVector* g_playerPosition;

namespace
{
bool s_active = false;
bool s_uiBlocking = false;
float s_tryTimerMs = 0.0f;
float s_uiBlockTimerMs = 0.0f;

int s_victimRef = -1;
int s_criminalRef = -1;
bool s_victimSpoke = false;
bool s_fleeTried = false;
bool s_criminalFleeing = false;

static bool IsPolicePedModel(int modelId)
{
    // IDs policiais / SWAT / FBI originais SA (+ comuns)
    switch (modelId)
    {
        case 265:
        case 266:
        case 267: // tenentes / sfpd
        case 274:
        case 275:
        case 276: // medics sometimes - keep civilians if needed
        case 277:
        case 278:
        case 279:
        case 280:
        case 281:
        case 282:
        case 283:
        case 284:
        case 285:
        case 286:
        case 287:
        case 288:
        case 300:
        case 301:
        case 302:
        case 303:
        case 304:
        case 305:
        case 306:
        case 307:
        case 310:
        case 311: return true;
        default: return false;
    }
}

// medics/fireman models shouldn't be police but we only exclude police list above
// refine: only true police
static bool IsExcludedPedModel(int modelId)
{
    switch (modelId)
    {
        case 280:
        case 281:
        case 282:
        case 283:
        case 284:
        case 285:
        case 286:
        case 287:
        case 288:
        case 265:
        case 266:
        case 267:
        case 300:
        case 301:
        case 302:
        case 303:
        case 304:
        case 305:
        case 306:
        case 307:
        case 310:
        case 311: return true;
        default: return false;
    }
}

static bool IsValidAmbientPed(Ped* ped)
{
    if (!ped || !ACTOR_DEFINED(ped->ref)) return false;
    if (ped->ref == GetPlayerActor()) return false;
    if (IS_CHAR_IN_ANY_CAR(ped->ref)) return false;
    if (Criminals::IsCriminal(ped)) return false;
    int model = GET_ACTOR_MODEL(ped->ref);
    if (IsExcludedPedModel(model)) return false;
    return true;
}

static float PedDistToPlayer(Ped* ped)
{
    if (!ped || !g_playerPosition) return 99999.0f;
    auto pos = GetPedPosition(ped->ref);
    return (float)distanceBetweenPoints(pos, *g_playerPosition);
}

static bool PickTwoNearbyPeds(Ped*& outVictim, Ped*& outCriminal)
{
    outVictim = nullptr;
    outCriminal = nullptr;
    if (!g_playerPosition) return false;

    std::vector<Ped*> near;
    for (auto& kv : Peds::GetPedsMap())
    {
        Ped* p = kv.second;
        if (!IsValidAmbientPed(p)) continue;
        float d = PedDistToPlayer(p);
        if (d < 15.0f || d > 80.0f) continue; // nao colado no player, mas na regiao
        near.push_back(p);
    }
    if (near.size() < 2) return false;

    int i1 = getRandomNumber(0, (int)near.size() - 1);
    int i2 = getRandomNumber(0, (int)near.size() - 1);
    int guard = 0;
    while (i2 == i1 && guard++ < 20) i2 = getRandomNumber(0, (int)near.size() - 1);
    if (i1 == i2) return false;

    outVictim = near[i1];
    outCriminal = near[i2];
    return true;
}

static void Activate(Ped* victim, Ped* criminal)
{
    s_active = true;
    s_uiBlocking = true;
    s_uiBlockTimerMs = 0.0f;
    s_victimRef = victim->ref;
    s_criminalRef = criminal->ref;
    s_victimSpoke = false;
    s_fleeTried = false;
    s_criminalFleeing = false;

    Criminals::AddCriminal(criminal);
    criminal->ShowBlip(COLOR_CRIMINAL);
    criminal->flags.willSurrender = false;

    // Vitima anda em direcao ao player (fica a ~5-8m)
    auto playerPos = GetPlayerPosition();
    // alvo a 6m na direcao atual do player (aproximado)
    float ox = playerPos.x + (float)getRandomNumber(-4, 4);
    float oy = playerPos.y + (float)getRandomNumber(5, 8);
    TASK_GO_STRAIGHT_TO_COORD(victim->ref, ox, oy, playerPos.z, 4, 10000);

    BottomMessage::SetMessage(GetTranslatedText("t_robbery_reported"), 3500);
}
} // namespace

void NearbyRobberySystem::Initialize()
{
    s_active = false;
    s_uiBlocking = false;
    s_tryTimerMs = 0.0f;
    s_victimRef = -1;
    s_criminalRef = -1;
    s_victimSpoke = false;
    s_fleeTried = false;
    s_criminalFleeing = false;
}

bool NearbyRobberySystem::IsActive()
{
    return s_active;
}

bool NearbyRobberySystem::IsBlockingOtherCallouts()
{
    return s_active && s_uiBlocking;
}

void NearbyRobberySystem::ClearActive(bool fromAbort)
{
    if (s_victimRef > 0 && ACTOR_DEFINED(s_victimRef))
    {
        // remove vitima do mundo ao finalizar
        DESTROY_ACTOR(s_victimRef);
    }
    if (s_criminalRef > 0)
    {
        auto c = Peds::GetPed(s_criminalRef);
        if (c)
        {
            c->HideBlip();
            // se ainda existe e nao preso, deixa no mundo (nao destroi criminoso aqui)
        }
    }

    s_active = false;
    s_uiBlocking = false;
    s_uiBlockTimerMs = 0.0f;
    s_victimRef = -1;
    s_criminalRef = -1;
    s_victimSpoke = false;
    s_fleeTried = false;
    s_criminalFleeing = false;

    if (fromAbort) BottomMessage::SetMessage(GetTranslatedText("t_robbery_closed"), 2500);
}

void NearbyRobberySystem::Update()
{
    float dt = menuSZK ? (float)menuSZK->deltaTime : 50.0f;

    // --- Ativo: logica de vitima / criminoso ---
    if (s_active)
    {
        auto victim = (s_victimRef > 0) ? Peds::GetPed(s_victimRef) : nullptr;
        auto criminal = (s_criminalRef > 0) ? Peds::GetPed(s_criminalRef) : nullptr;

        // Criminoso preso / morto / sumiu → encerra e remove vitima
        bool criminalDone = false;
        if (!criminal || !ACTOR_DEFINED(s_criminalRef))
            criminalDone = true;
        else if (!Criminals::IsCriminal(criminal))
            criminalDone = true; // removido da lista = preso/finalizado
        else if (!ACTOR_DEFINED(criminal->ref))
            criminalDone = true;

        if (criminalDone)
        {
            ClearActive(false);
            return;
        }

        // Vitima fala quando chega perto do player (5-8m)
        if (victim && ACTOR_DEFINED(victim->ref) && !s_victimSpoke)
        {
            float vd = PedDistToPlayer(victim);
            if (vd <= 8.5f)
            {
                s_victimSpoke = true;
                BottomMessage::SetMessage(GetTranslatedText("t_victim_help_robbed"), 4500);
                // fica proximo: segue o player de leve
                TASK_FOLLOW_FOOTSTEPS(victim->ref, GetPlayerActor());
            }
            else if (vd > 12.0f)
            {
                // continua aproximando
                auto pp = GetPlayerPosition();
                TASK_GO_STRAIGHT_TO_COORD(victim->ref, pp.x, pp.y, pp.z, 4, 8000);
            }
        }

        // Apos mensagem: se player a <=15m do criminoso, rola chance de fuga
        if (s_victimSpoke && !s_fleeTried && criminal && ACTOR_DEFINED(criminal->ref))
        {
            float cd = PedDistToPlayer(criminal);
            if (cd <= 15.0f)
            {
                s_fleeTried = true;
                float fleeChance = (float)ROBBERY_NEARBY_FLEE_CHANCE;
                if (fleeChance < 0.0f) fleeChance = 0.0f;
                if (fleeChance > 1.0f) fleeChance = 1.0f;
                if (calculateProbability(fleeChance))
                {
                    s_criminalFleeing = true;
                    criminal->flags.willSurrender = false;
                    FLEE_FROM_ACTOR(criminal->ref, GetPlayerActor(), 80.0f, 30000);
                    BottomMessage::SetMessage(GetTranslatedText("t_suspect_started_running"), 3000);
                }
            }
        }

        // Mantem vitima perto do policial
        if (s_victimSpoke && victim && ACTOR_DEFINED(victim->ref))
        {
            float vd = PedDistToPlayer(victim);
            if (vd > 12.0f) TASK_FOLLOW_FOOTSTEPS(victim->ref, GetPlayerActor());
        }

        return;
    }

    // --- Inativo: tenta gerar ---
    if (ROBBERY_NEARBY_ENABLED != 1) return;
    if (!g_onService) return;
    if (g_onACallout) return; // nao empilha com ocorrencia formal

    int intervalSec = ROBBERY_NEARBY_INTERVAL_SECONDS;
    if (intervalSec < 10) intervalSec = 10;

    // timer aproximado: PoliceMod chama Update() todo frame — acumula ~16ms
    s_tryTimerMs += dt;
    if (s_tryTimerMs < (float)intervalSec * 1000.0f) return;
    s_tryTimerMs = 0.0f;

    float chance = (float)ROBBERY_NEARBY_CHANCE;
    if (chance < 0.0f) chance = 0.0f;
    if (chance > 1.0f) chance = 1.0f;
    if (!calculateProbability(chance)) return;

    Ped* victim = nullptr;
    Ped* criminal = nullptr;
    if (!PickTwoNearbyPeds(victim, criminal)) return;

    Activate(victim, criminal);
}
