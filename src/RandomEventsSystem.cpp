#include "RandomEventsSystem.h"

#include "CleoFunctions.h"
#include "Peds.h"
#include "Ped.h"
#include "Vehicles.h"
#include "Vehicle.h"
#include "Criminals.h"
#include "BottomMessage.h"
#include "DualPatrol.h"
#include "ModelLoader.h"

#include <vector>
#include <cmath>

extern bool g_onService;
extern bool g_onACallout;
extern CVector* g_playerPosition;

namespace
{
    enum class EventType { None, BikeEscape, PedRunsAway, PedShoots };

    // --------- estado geral ---------
    EventType s_type = EventType::None;
    bool  s_loading = false;          // aguardando ModelLoader (spawn assincrono)
    float s_tryTimerMs = 0.0f;
    float s_eventAgeMs = 0.0f;
    float s_cooldownMs = 0.0f;        // intervalo minimo entre eventos

    // --------- evento 1: moto ---------
    int   s_bikeRef = -1;
    int   s_riderRef = -1;
    int   s_passengerRef = -1;
    int   s_victimRef = -1;
    bool  s_victimSpoke = false;
    float s_victimCleanupMs = 0.0f;
    float s_bikeRedirectMs = 0.0f;
    CVector s_bikeStart(0.0f, 0.0f, 0.0f);   // V220: onde a fuga comecou (distancia minima de fuga)
    bool  s_bikePassengerKicked = false;     // V220: garupa ja foi mandado descer depois que o piloto desceu
    float s_bikePassengerCheckMs = 0.0f;

    // --------- eventos 2 e 3: ped alvo ---------
    int   s_targetRef = -1;
    bool  s_triggered = false;
    float s_reissueMs = 0.0f;

    // --------- config (constantes simples) ---------
    const float TRIGGER_RUN_DISTANCE   = 30.0f;   // viatura a 30 m => NPC corre
    const float TRIGGER_SHOOT_DISTANCE = 35.0f;   // viatura a 35 m => NPC atira
    const float EVENT_MAX_AGE_MS       = 6.0f * 60.0f * 1000.0f;
    const float FAR_DESPAWN_DISTANCE   = 350.0f;
    // V220: moto do evento: foge o mais rapido possivel e pelo menos 1000 m antes de poder parar
    const float BIKE_MIN_FLEE_DISTANCE = 1000.0f;
    const float BIKE_REDIRECT_MS       = 4000.0f;   // renova o destino/velocidade a cada 4 s (antes 8 s)
    inline float BikeMaxSpeed() { return CHASE_VEHICLE_MAX_SPEED > 100 ? (float)CHASE_VEHICLE_MAX_SPEED : 100.0f; }   // o maximo do mod (ou 100)

    // ----------------------------------------------------------------------
    // utilidades
    // ----------------------------------------------------------------------
    bool IsPoliceModelId(int model)
    {
        switch (model)
        {
            case 596: case 597: case 598: case 599:
            case 523: case 490: case 528: case 427: case 601:
                return true;
            default:
                return false;
        }
    }

    // Player esta dentro de uma viatura (do mod ou policial original do jogo)?
    bool IsPlayerInPatrolCar()
    {
        int player = GetPlayerActor();
        if (!ACTOR_DEFINED(player) || !IS_CHAR_IN_ANY_CAR(player)) return false;
        int car = GetVehiclePedIsUsing(player);
        if (car <= 0 || !CAR_DEFINED(car)) return false;

        auto v = Vehicles::GetVehicle(car);
        if (v && Vehicles::IsValid(v) && v->policeVehicleData != nullptr) return true;
        return IsPoliceModelId(GET_CAR_MODEL(car));
    }

    bool IsExcludedPedModel(int modelId)
    {
        switch (modelId)
        {
            case 274: case 275: case 276:                       // paramedicos
            case 277: case 278: case 279:                       // bombeiros
            case 280: case 281: case 282: case 283: case 284:   // policia
            case 285: case 286: case 287: case 288:
            case 265: case 266: case 267:
            case 300: case 301: case 302: case 303: case 304:
            case 305: case 306: case 307: case 310: case 311:
                return true;
            default:
                return false;
        }
    }

    bool IsValidAmbientPed(Ped* ped)
    {
        if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) return false;
        if (ped->ref == GetPlayerActor()) return false;
        if (IS_CHAR_IN_ANY_CAR(ped->ref)) return false;
        if (ACTOR_DEAD(ped->ref)) return false;
        if (Criminals::IsCriminal(ped)) return false;
        if (IsExcludedPedModel(GET_ACTOR_MODEL(ped->ref))) return false;
        return true;
    }

    float DistToPlayer(const CVector& p)
    {
        if (!g_playerPosition) return 99999.0f;
        return (float)distanceBetweenPoints(p, *g_playerPosition);
    }

    Ped* PickAmbientPed(float minDist, float maxDist)
    {
        if (!g_playerPosition) return nullptr;
        std::vector<Ped*> list;
        for (auto& kv : Peds::GetPedsMap())
        {
            Ped* p = kv.second;
            if (!IsValidAmbientPed(p)) continue;
            float d = DistToPlayer(GetPedPosition(p->ref));
            if (d < minDist || d > maxDist) continue;
            list.push_back(p);
        }
        if (list.empty()) return nullptr;
        return list[getRandomNumber(0, (int)list.size() - 1)];
    }

    void MakeHostileCriminal(Ped* ped, bool killCops)
    {
        Criminals::AddCriminal(ped);
        ped->flags.willSurrender = false;
        ped->flags.willKillCops = killCops;
        ped->flags.wantedByJustice = true;
        ped->ShowBlip(COLOR_CRIMINAL);
    }

    // V220: aplica a fuga "ao maximo" na moto (motor ligado, sem frear no transito, velocidade maxima)
    void ApplyBikeFlee(int bikeRef)
    {
        if (bikeRef <= 0 || !CAR_DEFINED(bikeRef)) return;
        SET_CAR_ENGINE_OPERATION(bikeRef, true);
        SET_CAR_TRAFFIC_BEHAVIOUR(bikeRef, DrivingMode::AvoidCars);
        SET_CAR_TO_PSYCHO_DRIVER(bikeRef);
        SET_CAR_MAX_SPEED(bikeRef, BikeMaxSpeed());
    }

    void CleanupBike(bool destroy)
    {
        for (int ref : { s_riderRef, s_passengerRef })
        {
            if (ref <= 0) continue;
            auto p = Peds::GetPed(ref);
            if (!p) continue;
            p->HideBlip();
            if (Criminals::IsCriminal(p)) Criminals::RemoveCriminal(p);
            if (destroy) p->QueueDestroy();
        }
        if (s_bikeRef > 0)
        {
            auto v = Vehicles::GetVehicle(s_bikeRef);
            if (v && Vehicles::IsValid(v))
            {
                v->HideBlip();
                if (destroy) v->QueueDestroy(false);
            }
        }
        s_bikeRef = s_riderRef = s_passengerRef = -1;
    }

    void CleanupVictim()
    {
        if (s_victimRef > 0)
        {
            auto p = Peds::GetPed(s_victimRef);
            if (p && Peds::IsValid(p)) p->QueueDestroy();
        }
        s_victimRef = -1;
    }

    void CleanupTarget(bool hideBlipOnly)
    {
        if (s_targetRef > 0)
        {
            auto p = Peds::GetPed(s_targetRef);
            if (p && Peds::IsValid(p))
            {
                p->HideBlip();
                if (!hideBlipOnly && Criminals::IsCriminal(p)) Criminals::RemoveCriminal(p);
            }
        }
        s_targetRef = -1;
    }

    void FinishEvent()
    {
        // Moto: so remove ped/veiculo se estiverem longe (nao some na cara do jogador)
        s_type = EventType::None;
        s_loading = false;
        s_eventAgeMs = 0.0f;
        s_triggered = false;
        s_victimSpoke = false;
        s_reissueMs = 0.0f;
        s_cooldownMs = 60000.0f; // respiro minimo entre eventos
    }

    // ----------------------------------------------------------------------
    // EVENTO 1: dois NPCs em uma moto fugindo da policia apos roubar um NPC
    // ----------------------------------------------------------------------
    void StartBikeEscape()
    {
        if (!g_playerPosition) return;

        // Ponto de largada: 80-110 m a frente do player, na via mais proxima
        float fx = 0, fy = 0, fz = 0;
        STORE_COORDS_FROM_ACTOR_WITH_OFFSET(GetPlayerActor(),
            (float)getRandomNumber(-20, 20), (float)getRandomNumber(80, 110), 0.0f, &fx, &fy, &fz);
        CVector node = GET_CLOSEST_CAR_NODE(fx, fy, fz);
        if (node.x == 0.0f && node.y == 0.0f) return;
        float d = DistToPlayer(node);
        if (d < 50.0f || d > 200.0f) return;

        static const int bikeModels[] = { 461, 463, 521, 581 }; // PCJ-600, Freeway, FCR-900, BF-400
        int bikeModel = bikeModels[getRandomNumber(0, 3)];
        int skinRider = GetSafeRandomPedSkin(); if (skinRider <= 0) skinRider = 7;
        int skinPass  = GetSafeRandomPedSkin(); if (skinPass  <= 0) skinPass  = 7;
        int skinVict  = GetSafeRandomPedSkin(); if (skinVict  <= 0) skinVict  = 9;

        s_loading = true;
        s_type = EventType::BikeEscape;
        s_eventAgeMs = 0.0f;

        ModelLoader::AddModelToLoad(bikeModel, true);
        ModelLoader::AddModelToLoad(skinRider);
        ModelLoader::AddModelToLoad(skinPass);
        ModelLoader::AddModelToLoad(skinVict);

        ModelLoader::LoadAll([=]() {
            s_loading = false;
            if (s_type != EventType::BikeEscape) return;

            int bikeRef = CREATE_CAR_AT(bikeModel, node.x, node.y, node.z);
            if (bikeRef <= 0 || !CAR_DEFINED(bikeRef)) { FinishEvent(); return; }

            auto bike = Vehicles::RegisterVehicle(bikeRef);

            int riderRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(bikeRef, PedType::CivMale, skinRider);
            int passRef  = CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT(bikeRef, PedType::CivMale, skinPass, 0);
            if (riderRef <= 0 || !ACTOR_DEFINED(riderRef))
            {
                if (bike) bike->QueueDestroy(false);
                FinishEvent();
                return;
            }

            auto rider = Peds::RegisterPed(riderRef);
            Ped* pass = (passRef > 0 && ACTOR_DEFINED(passRef)) ? Peds::RegisterPed(passRef) : nullptr;

            if (rider) MakeHostileCriminal(rider, false);
            if (pass)
            {
                // Garupa as vezes esta armado
                bool armed = calculateProbability(0.35f);
                MakeHostileCriminal(pass, armed);
                if (armed) { GIVE_ACTOR_WEAPON(passRef, 22, 60); SET_CURRENT_ACTOR_WEAPON(passRef, 22); }
            }
            if (bike) bike->ShowBlip(COLOR_CRIMINAL);

            s_bikeRef = bikeRef;
            s_riderRef = riderRef;
            s_passengerRef = (pass ? passRef : -1);

            // Foge para longe do player em alta velocidade
            REMOVE_REFERENCES_TO_CAR(bikeRef);
            ApplyBikeFlee(bikeRef);   // V220: velocidade maxima (antes saia no padrao e ficava lenta)
            float dx = node.x - g_playerPosition->x;
            float dy = node.y - g_playerPosition->y;
            float len = std::sqrt(dx * dx + dy * dy); if (len < 1.0f) len = 1.0f;
            // V220: destino bem longe (1200 m) para a fuga nao acabar curta
            CVector farNode = GET_CLOSEST_CAR_NODE(node.x + dx / len * 1200.0f, node.y + dy / len * 1200.0f, node.z);
            CAR_DRIVE_TO(bikeRef, farNode.x, farNode.y, farNode.z);
            s_bikeRedirectMs = BIKE_REDIRECT_MS;
            s_bikeStart = node;
            s_bikePassengerKicked = false;
            s_bikePassengerCheckMs = 0.0f;
            if (bike)
            {
                // V220: mesma regra de fuga dos carros: so pode parar/descer por conta propria depois de 1000 m
                bike->flags.fleeStartX = node.x; bike->flags.fleeStartY = node.y; bike->flags.fleeStartZ = node.z;
                bike->flags.fleeStartSet = true;
                bike->flags.fleeStoppedMs = 0;
                bike->flags.fleeMinDistOverride = BIKE_MIN_FLEE_DISTANCE;
            }
            if (rider) rider->flags.isFleeing = true;
            if (pass)  pass->flags.isFleeing = true;

            // Vitima do roubo: fica na calcada entre o player e a moto, pedindo ajuda
            float vx = node.x - dx / len * 12.0f, vy = node.y - dy / len * 12.0f;
            CVector vpos = STORE_PED_PATH_COORDS_CLOSEST_TO(vx, vy, node.z);
            int victimRef = CREATE_ACTOR_PEDTYPE(PedType::CivMale, skinVict, vpos.x, vpos.y, vpos.z);
            if (victimRef > 0 && ACTOR_DEFINED(victimRef))
            {
                Peds::RegisterPed(victimRef);
                s_victimRef = victimRef;
                s_victimSpoke = false;
                s_victimCleanupMs = 90000.0f;
                TASK_GO_STRAIGHT_TO_COORD(victimRef, g_playerPosition->x, g_playerPosition->y, g_playerPosition->z, 4, 12000);
            }

            BottomMessage::SetMessage(GetTranslatedText("t_bike_thieves_fleeing"), 4500);
        });
    }

    void UpdateBikeEscape(float dt)
    {
        if (s_loading) return;

        // Vitima: pede ajuda quando o player se aproxima e some depois de um tempo
        if (s_victimRef > 0)
        {
            auto victim = Peds::GetPed(s_victimRef);
            if (!victim || !Peds::IsValid(victim) || !ACTOR_DEFINED(s_victimRef))
                s_victimRef = -1;
            else
            {
                s_victimCleanupMs -= dt;
                if (!s_victimSpoke && DistToPlayer(GetPedPosition(s_victimRef)) <= 12.0f)
                {
                    s_victimSpoke = true;
                    BottomMessage::SetMessage(GetTranslatedText("t_victim_thieves_on_bike"), 4500);
                }
                if (s_victimCleanupMs <= 0.0f && DistToPlayer(GetPedPosition(s_victimRef)) > 60.0f)
                    CleanupVictim();
            }
        }

        // Moto sumiu / suspeitos presos ou mortos => fim
        bool riderGone = true, passGone = true;
        if (s_riderRef > 0)
        {
            auto r = Peds::GetPed(s_riderRef);
            riderGone = !(r && Peds::IsValid(r) && ACTOR_DEFINED(s_riderRef) && Criminals::IsCriminal(r));
        }
        if (s_passengerRef > 0)
        {
            auto p = Peds::GetPed(s_passengerRef);
            passGone = !(p && Peds::IsValid(p) && ACTOR_DEFINED(s_passengerRef) && Criminals::IsCriminal(p));
        }

        Vehicle* bike = (s_bikeRef > 0) ? Vehicles::GetVehicle(s_bikeRef) : nullptr;
        bool bikeOk = bike && Vehicles::IsValid(bike) && CAR_DEFINED(s_bikeRef);

        if (riderGone && passGone)
        {
            CleanupBike(false);
            CleanupVictim();
            FinishEvent();
            return;
        }

        // Longe demais ou tempo esgotado => limpa com seguranca
        bool tooFar = bikeOk && false; // V198: nao some por distancia (FAR_DESPAWN_DISTANCE nao e mais usado aqui)
        if (tooFar || s_eventAgeMs > EVENT_MAX_AGE_MS)
        {
            CleanupBike(true);
            CleanupVictim();
            FinishEvent();
            return;
        }

        // V220: piloto ainda esta pilotando a moto? (se ele desceu / esta descendo, nao renova mais a fuga)
        bool riderDriving = false;
        if (bikeOk && s_riderRef > 0 && !riderGone && ACTOR_DEFINED(s_riderRef))
        {
            auto r = Peds::GetPed(s_riderRef);
            riderDriving = r && !r->isLeavingCar && IS_CHAR_IN_ANY_CAR(s_riderRef) && GetVehiclePedIsUsing(s_riderRef) == s_bikeRef;
        }

        // V220: piloto desceu (render / ordem de descer / queda) e o garupa continua na moto => garupa TEM que descer tambem
        if (bikeOk && !riderDriving && s_passengerRef > 0 && !passGone && !s_bikePassengerKicked && ACTOR_DEFINED(s_passengerRef)
            && IS_CHAR_IN_ANY_CAR(s_passengerRef))
        {
            s_bikePassengerCheckMs += dt;
            if (s_bikePassengerCheckMs >= 1200.0f)   // da tempo do piloto terminar de descer
            {
                s_bikePassengerKicked = true;
                bike->MakeAllOccupantsLeaveReliable();   // para a moto, manda descer, confere e remove do banco se precisar
            }
        }
        else
        {
            s_bikePassengerCheckMs = 0.0f;
        }

        // Renova o destino da moto de tempos em tempos (sempre se afastando do player)
        if (riderDriving)
        {
            s_bikeRedirectMs -= dt;
            if (s_bikeRedirectMs <= 0.0f)
            {
                s_bikeRedirectMs = BIKE_REDIRECT_MS;
                CVector bp = bike->GetPosition();
                ApplyBikeFlee(s_bikeRef);   // V220: reaplica velocidade maxima (travou / bateu / ficou lenta)
                float dx = bp.x - g_playerPosition->x;
                float dy = bp.y - g_playerPosition->y;
                float len = std::sqrt(dx * dx + dy * dy); if (len < 1.0f) len = 1.0f;
                // V220: destino sempre a 800 m+ de distancia, para nunca ficar curto (minimo 1000 m desde o inicio)
                CVector farNode = GET_CLOSEST_CAR_NODE(bp.x + dx / len * 800.0f + (float)getRandomNumber(-150, 150),
                                                   bp.y + dy / len * 800.0f + (float)getRandomNumber(-150, 150), bp.z);
                CAR_DRIVE_TO(s_bikeRef, farNode.x, farNode.y, farNode.z);
            }
        }
    }

    // ----------------------------------------------------------------------
    // EVENTOS 2 e 3: NPC a pe que reage quando a viatura se aproxima
    // ----------------------------------------------------------------------
    void StartPedEvent(EventType type)
    {
        // O NPC precisa estar a uma distancia em que a viatura ainda vai se aproximar
        Ped* ped = PickAmbientPed(45.0f, 120.0f);
        if (!ped) return;

        s_type = type;
        s_targetRef = ped->ref;
        s_triggered = false;
        s_eventAgeMs = 0.0f;
        s_reissueMs = 0.0f;
    }

    void UpdatePedEvent(float dt)
    {
        auto ped = (s_targetRef > 0) ? Peds::GetPed(s_targetRef) : nullptr;
        if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(s_targetRef) || ACTOR_DEAD(s_targetRef))
        {
            CleanupTarget(false);
            FinishEvent();
            return;
        }

        CVector pos = GetPedPosition(s_targetRef);
        float dist = DistToPlayer(pos);

        // Desiste: player nao se aproximou a tempo / ficou muito longe
        if (!s_triggered && (s_eventAgeMs > 3.0f * 60.0f * 1000.0f || dist > 200.0f))
        {
            CleanupTarget(false);
            FinishEvent();
            return;
        }

        if (s_type == EventType::PedRunsAway)
        {
            if (!s_triggered)
            {
                if (dist <= TRIGGER_RUN_DISTANCE && IsPlayerInPatrolCar() && !IS_CHAR_IN_ANY_CAR(s_targetRef))
                {
                    s_triggered = true;
                    MakeHostileCriminal(ped, false);
                    FLEE_FROM_ACTOR(s_targetRef, GetPlayerActor(), 150.0f, 30000);
                    BottomMessage::SetMessage(GetTranslatedText("t_suspect_started_running"), 3500);
                }
                return;
            }

            // Ja correndo: renova a fuga se o jogo cancelar a tarefa
            s_reissueMs -= dt;
            if (s_reissueMs <= 0.0f)
            {
                s_reissueMs = 4000.0f;
                if (!ped->flags.hasSurrended && !ped->flags.isHandcuffed)
                    FLEE_FROM_ACTOR(s_targetRef, GetPlayerActor(), 150.0f, 30000);
            }
        }
        else // PedShoots
        {
            if (!s_triggered)
            {
                if (dist <= TRIGGER_SHOOT_DISTANCE && IsPlayerInPatrolCar() && !IS_CHAR_IN_ANY_CAR(s_targetRef))
                {
                    s_triggered = true;
                    MakeHostileCriminal(ped, true);
                    static const int weapons[] = { 22, 24, 28, 30 }; // pistola, deagle, uzi, ak-47
                    int w = weapons[getRandomNumber(0, 3)];
                    GIVE_ACTOR_WEAPON(s_targetRef, w, 200);
                    SET_CURRENT_ACTOR_WEAPON(s_targetRef, w);
                    KILL_ACTOR(s_targetRef, GetPlayerActor());
                    s_reissueMs = 2500.0f;
                    BottomMessage::SetMessage(GetTranslatedText("t_suspect_shooting_at_car"), 3500);
                }
                return;
            }

            // Reemite o ataque (KILL_ACTOR unico se perde com o tempo)
            s_reissueMs -= dt;
            if (s_reissueMs <= 0.0f)
            {
                s_reissueMs = 2500.0f;
                if (!ped->flags.hasSurrended && !ped->flags.isHandcuffed)
                    KILL_ACTOR(s_targetRef, GetPlayerActor());
            }
        }

        // Fim: suspeito preso / removido da lista de criminosos / tempo esgotado
        if (s_triggered && (!Criminals::IsCriminal(ped) || s_eventAgeMs > EVENT_MAX_AGE_MS))  // V198: sem remocao por distancia
        {
            CleanupTarget(false);
            FinishEvent();
        }
    }
}

// ==========================================================================

void RandomEventsSystem::Initialize()
{
    s_type = EventType::None;
    s_loading = false;
    s_tryTimerMs = 0.0f;
    s_eventAgeMs = 0.0f;
    s_cooldownMs = 0.0f;
    s_bikeRef = s_riderRef = s_passengerRef = s_victimRef = -1;
    s_bikePassengerKicked = false;
    s_bikePassengerCheckMs = 0.0f;
    s_targetRef = -1;
    s_triggered = false;
    s_victimSpoke = false;
}

bool RandomEventsSystem::IsActive()
{
    return s_type != EventType::None;
}

void RandomEventsSystem::ClearActive(bool silent)
{
    if (s_type == EventType::BikeEscape)
    {
        CleanupBike(false);
        CleanupVictim();
    }
    else if (s_type != EventType::None)
    {
        CleanupTarget(false);
    }
    FinishEvent();
    s_cooldownMs = 0.0f;
    (void)silent;
}

void RandomEventsSystem::Update()
{
    float dt = menuSZK ? (float)menuSZK->deltaTime : 50.0f;

    // Fora de servico / modo resgate: nada de eventos
    if (g_workMode != 0 || !g_onService)
    {
        if (s_type != EventType::None && !s_loading) ClearActive(true);
        return;
    }

    if (s_cooldownMs > 0.0f) s_cooldownMs -= dt;

    if (s_type != EventType::None)
    {
        s_eventAgeMs += dt;
        if (s_type == EventType::BikeEscape) UpdateBikeEscape(dt);
        else UpdatePedEvent(dt);
        return;
    }

    if (RANDOM_EVENTS_ENABLED != 1) return;
    if (g_onACallout) return;               // nao empilha com ocorrencia formal
    if (s_cooldownMs > 0.0f) return;

    int intervalSec = RANDOM_EVENTS_INTERVAL_SECONDS;
    if (intervalSec < 10) intervalSec = 10;
    s_tryTimerMs += dt;
    if (s_tryTimerMs < (float)intervalSec * 1000.0f) return;
    s_tryTimerMs = 0.0f;

    float chance = (float)RANDOM_EVENTS_CHANCE;
    if (chance < 0.0f) chance = 0.0f;
    if (chance > 1.0f) chance = 1.0f;
    if (!calculateProbability(chance)) return;

    // Sorteia entre os 3 eventos (respeitando os habilitados no settings.ini)
    std::vector<EventType> pool;
    if (RANDOM_EVENT_BIKE_ENABLED == 1)  pool.push_back(EventType::BikeEscape);
    if (RANDOM_EVENT_RUN_ENABLED == 1)   pool.push_back(EventType::PedRunsAway);
    if (RANDOM_EVENT_SHOOT_ENABLED == 1) pool.push_back(EventType::PedShoots);
    if (pool.empty()) return;

    EventType pick = pool[getRandomNumber(0, (int)pool.size() - 1)];
    switch (pick)
    {
        case EventType::BikeEscape:  StartBikeEscape(); break;
        case EventType::PedRunsAway: StartPedEvent(EventType::PedRunsAway); break;
        case EventType::PedShoots:   StartPedEvent(EventType::PedShoots); break;
        default: break;
    }
}
