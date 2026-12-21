#include "AmbushPoliceCarCallout.h"
#include "simpleGta.h"
#include <algorithm>
#include "../AudioCollection.h"
#include "../BottomMessage.h"
#include "../CleoFunctions.h"
#include "../ScriptTask.h"
#include "../ModelLoader.h"
#include "../Peds.h"
#include "../Vehicles.h"
#include "../Criminals.h"
#include "../Callouts.h"
#include "../Chase.h"
#include "../DualPatrol.h"
#include "../TrafficControl.h"
#include <vector>
#include <memory>
#include <cmath>

extern bool g_onACallout;
extern bool g_calloutReached;
extern int g_calloutEndGraceMs;

// ---------------------------------------------------------------------------
// Configuracao da ocorrencia (valores da cena)
// ---------------------------------------------------------------------------
static const int AMBUSH_TRIGGER_DISTANCE   = 150;   // m — spawna a cena quando o player chega perto (igual carro-forte)
static const int AMBUSH_MIN_CRIMINALS      = 6;
static const int AMBUSH_MAX_CRIMINALS      = 8;
static const int AMBUSH_COP_HEALTH         = 700;   // guarnicao aguenta o tiroteio ate o apoio chegar
static const float AMBUSH_SELF_DEFENSE_DIST = 15.0f; // criminoso so vira pro player se ele chegar a essa distancia
static const int AMBUSH_CRIMINAL_HEALTH    = 100;   // V195: vida de NPC normal (antes 450: pareciam imortais)
static const int COP_EXIT_DELAY_MS         = 2500;  // guarnicao desembarca e reage depois do primeiro fogo
static const int REISSUE_MS                = 2000;  // reemite KILL_ACTOR (mesmo padrao do AICriminal)
static const int COPS_DOWN_BEFORE_RESCUE_MS = 4000; // guarnicao fora de combate ha X ms => resgatam o chefe
static const int RESCUE_TIMEOUT_MS         = 30000; // se nao conseguirem fugir nesse tempo, o chefe foge a pe

// Carros dos criminosos: mesma lista (4 portas) do roubo a carro-forte
static const int kAmbushCriminalCars[] = { 400, 507, 529, 551, 445, 585 };

// ---------------------------------------------------------------------------
// Estado compartilhado entre os lambdas da ocorrencia
// ---------------------------------------------------------------------------
struct AmbushState
{
    int copCar = -1;
    int blockCarA = -1; // fecha pela frente
    int blockCarB = -1; // fecha por tras
    std::vector<int> cops;
    std::vector<int> criminals;
    int chief = -1;

    int elapsed = 0;
    int reissueTimer = 0;
    int copsDownTimer = 0;
    bool copsExited = false;

    // 0 = tiroteio | 1 = criminais resgatando o chefe | 2 = encerrado (monitor sai)
    int phase = 0;
    int rescueElapsed = 0;
    int rescueOrderTimer = 0;
    int escapeCar = -1;
    int escapeDriver = -1;
    std::vector<int> escapeCrew; // parceiros que embarcam junto com o chefe (bancos de tras)

    // Gangue neutralizada: chefe desce da viatura, algemado, para o player prender
    bool chiefExitStarted = false;
    bool chiefPosed = false;
    int chiefExitTimer = 0;
    int chiefPoseTimer = 0;
    int chiefExitWaitMs = 0; // tempo esperando ele descer da viatura (fallback: tira ele a forca)

    int proofsTimer = 0;
    int driveTimer = 0;   // reemite CAR_DRIVE_TO da fuga
    int stuckTimer = 0;   // tempo com o carro de fuga parado (reemite destino)
    int lowSpeedTimer = 0; // tempo continuo parado/lento (carro encalhado)
    int flipTimer = 0;     // tempo com o carro capotado / de lado
    bool bailed = false;   // gangue desceu do carro de fuga e esta a pe
    int bailElapsed = 0;
    int bailAttackTimer = 0;
    int bailSoloTimer = 0;
    int bailFleeTimer = 0;
    bool trafficOnByAmbush = false; // o Controle de transito foi ligado pela emboscada (so ela desliga)
    int driverDownTimer = 0;       // motorista da fuga morto/caido (debounce)
    bool chiefFlees = false;       // na saida do carro o chefe foge a pe (em vez de lutar)
    std::vector<int> bailPeds;     // quem estava no carro de fuga quando a gangue desceu
    bool vehiclesReleased = false;
    bool fugitiveInit = false;
    int chiefBlip = -1; // blip NATIVO do GTA no chefe (aparece no radar/mapa mesmo se o desenho do mod falhar)

    float groundZ = 0.0f; // altura da rua na cena (base da viatura)
    int leashTimer = 0;
};

// Cor do marcador do chefe/prisioneiro (diferente dos criminosos, que sao vermelhos)
static const CRGBA kChiefBlipColor = CRGBA(190, 60, 255); // ROXO: diferente dos criminosos (vermelho) e da viatura (azul)
static const int kChiefNativeBlipColor = 5;               // blip nativo do GTA: 5 = roxo
static const int CHIEF_EXIT_FORCE_MS = 6000; // se nao desceu sozinho nesse tempo, tira da viatura

// Viatura e carros dos criminosos NAO explodem: imunes a bala, fogo, explosao, colisao e soco.
// Obs.: o opcode certo do GTA SA e o 02AC (SET_CAR_PROOFS). O antigo SET_CAR_IMMUNITIES (017A)
// nao existe no SA, por isso os carros nunca ficavam imunes e explodiam.
static void ProtectCar(int car)
{
    if (car <= 0 || !CAR_DEFINED(car)) return;
    SET_CAR_PROOFS(car, true, true, true, true, true);
    if (GET_CAR_HEALTH(car) < 900)
        SET_CAR_HEALTH(car, 1000);
}

// Carro de fuga (chefe resgatado): continua sem explodir, mas aceita bala p/ o player conseguir parar
static void ProtectEscapeCar(int car)
{
    if (car <= 0 || !CAR_DEFINED(car)) return;
    SET_CAR_PROOFS(car, false, true, true, true, true);
    if (GET_CAR_HEALTH(car) < 600)
        SET_CAR_HEALTH(car, 800);
}

// Fim da ocorrencia: devolve os carros ao comportamento normal para o mundo poder limpa-los
static void ReleaseCars(AmbushState& st)
{
    if (st.vehiclesReleased) return;
    st.vehiclesReleased = true;
    int cars[4] = { st.copCar, st.blockCarA, st.blockCarB, st.escapeCar };
    for (int c : cars)
        if (c > 0 && CAR_DEFINED(c))
            SET_CAR_PROOFS(c, false, false, false, false, false);
}

// Chefe algemado: vida alta enquanto ha tiroteio (sobrevive a bala perdida), vida normal depois.
// NAO usa SET_CHAR_PROOFS: ninguem fica imortal (o chefe sempre pode morrer).
static void SetChiefProtected(int chief, bool on)
{
    if (chief <= 0 || !ACTOR_DEFINED(chief) || ACTOR_DEAD(chief)) return;
    SET_ACTOR_HEALTH(chief, on ? 600 : 150);
}

static void RemoveChiefBlip(AmbushState& st)
{
    if (st.chiefBlip > 0)
    {
        DISABLE_MARKER(st.chiefBlip);
        st.chiefBlip = -1;
    }
}



// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static CVector GetAmbushRoadNode()
{
    auto player = GetPlayerPosition();
    float minD = 500.0f;
    float maxD = g_acceptCalloutsOtherCities ? 4500.0f : 1500.0f;

    std::vector<CVector> ok;
    for (int i = 0; i < 28; i++)
    {
        float ang = (float)getRandomNumber(0, 359) * 0.017453292f;
        float dist = (float)getRandomNumber((int)minD, (int)maxD);
        float tx = player.x + cosf(ang) * dist;
        float ty = player.y + sinf(ang) * dist;
        auto node = GET_CLOSEST_CAR_NODE(tx, ty, player.z);
        if (node.x == 0.0f && node.y == 0.0f) continue;
        if (node.z < -20.0f || node.z > 600.0f) continue;
        float d = (float)distanceBetweenPoints(player, node);
        if (d >= minD && d <= maxD)
            ok.push_back(node);
    }
    if (!ok.empty())
        return ok[getRandomNumber(0, (int)ok.size() - 1)];
    return GET_CLOSEST_CAR_NODE(player.x + 800.0f, player.y + 800.0f, player.z);
}

static float WrapAngle(float a)
{
    while (a >= 360.0f) a -= 360.0f;
    while (a < 0.0f) a += 360.0f;
    return a;
}

static double Dist2D(CVector a, CVector b)
{
    double dx = (double)a.x - b.x, dy = (double)a.y - b.y;
    return sqrt(dx * dx + dy * dy);
}

static bool IsZeroNode(CVector n)
{
    return n.x == 0.0f && n.y == 0.0f;
}

// true se ha no de PEDESTRE (calcada / faixa) colado nesse ponto: sinal de que o ponto NAO eh meio de rua
static bool NearPedNode(CVector p, float r)
{
    auto n = STORE_PED_PATH_COORDS_CLOSEST_TO(p.x, p.y, p.z);
    if (IsZeroNode(n)) return false;
    return Dist2D(n, p) < r && fabsf(n.z - p.z) < 3.0f;
}

// Trecho de rua onde a cena nasce
struct RoadSite
{
    bool ok = false;
    CVector base;           // no de carro onde a viatura nasce
    float heading = 0.0f;   // direcao da rua (graus, padrao do GTA)
    CVector posA, posB;     // onde os 2 carros dos criminosos fecham a rua
};

// Avalia se 'base' eh um trecho RETO de rua: precisa de no de carro vizinho dos DOIS lados (sentidos opostos),
// nenhum deles colado em calcada/faixa de pedestre. Os carros dos criminosos ficam SOBRE a linha entre nos
// vizinhos (nunca alem do no), entao sempre caem na rua — nada de extrapolar para calcada/casa.
static bool EvalRoadSite(CVector base, RoadSite& out)
{
    if (IsZeroNode(base)) return false;
    if (NearPedNode(base, 1.5f)) return false;

    struct Nb { CVector n; float ux, uy; float d; };
    std::vector<Nb> nbs;
    const float radii[2] = { 10.0f, 22.0f };
    for (float r : radii)
    {
        for (int a = 0; a < 360; a += 45)
        {
            float ang = (float)a * 0.017453292f;
            auto n = GET_CLOSEST_CAR_NODE(base.x + cosf(ang) * r, base.y + sinf(ang) * r, base.z);
            if (IsZeroNode(n)) continue;
            double d = Dist2D(n, base);
            if (d < 6.0 || d > 45.0) continue;
            if (fabsf(n.z - base.z) > 4.0f) continue;
            if (NearPedNode(n, 1.5f)) continue;
            nbs.push_back({ n, (float)((n.x - base.x) / d), (float)((n.y - base.y) / d), (float)d });
        }
    }
    if (nbs.empty()) return false;

    size_t i1 = 0;
    for (size_t i = 1; i < nbs.size(); i++)
        if (nbs[i].d < nbs[i1].d) i1 = i;

    int i2 = -1;
    for (size_t i = 0; i < nbs.size(); i++)
    {
        float dot = nbs[i].ux * nbs[i1].ux + nbs[i].uy * nbs[i1].uy;
        if (dot > -0.8f) continue; // so sentido (quase) oposto = rua reta
        if (i2 < 0 || nbs[i].d < nbs[i2].d) i2 = (int)i;
    }
    if (i2 < 0) return false;

    // Direcao da rua: do vizinho de tras para o da frente
    float ux = nbs[i1].ux - nbs[i2].ux;
    float uy = nbs[i1].uy - nbs[i2].uy;
    float len = sqrtf(ux * ux + uy * uy);
    if (len < 0.01f) return false;
    ux /= len; uy /= len;

    auto alongSegment = [&](const Nb& nb) {
        double t = std::min(1.0, 8.0 / nb.d); // 8 m na linha base->vizinho (ou o proprio no, se estiver mais perto)
        return CVector(base.x + (nb.n.x - base.x) * (float)t,
                       base.y + (nb.n.y - base.y) * (float)t,
                       base.z + (nb.n.z - base.z) * (float)t);
    };
    CVector pA = alongSegment(nbs[i1]);
    CVector pB = alongSegment(nbs[(size_t)i2]);
    if (NearPedNode(pA, 1.3f) || NearPedNode(pB, 1.3f)) return false;

    out.ok = true;
    out.base = base;
    out.heading = WrapAngle(atan2f(-ux, uy) * 57.29578f);
    out.posA = pA;
    out.posB = pB;
    return true;
}

// Procura um trecho reto: primeiro o proprio ponto do marcador, depois nos de carro em aneis ao redor (ate ~55 m)
static RoadSite FindRoadSite(CVector base)
{
    RoadSite s;
    if (EvalRoadSite(base, s)) return s;

    const float rings[3] = { 20.0f, 35.0f, 55.0f };
    for (float r : rings)
    {
        for (int a = 0; a < 360; a += 45)
        {
            float ang = (float)a * 0.017453292f;
            auto cand = GET_CLOSEST_CAR_NODE(base.x + cosf(ang) * r, base.y + sinf(ang) * r, base.z);
            if (IsZeroNode(cand)) continue;
            if (Dist2D(cand, base) > 70.0 || fabsf(cand.z - base.z) > 6.0f) continue;
            if (EvalRoadSite(cand, s)) return s;
        }
    }

    RoadSite none;
    none.ok = false;
    none.base = base;
    return none;
}

// Ponto a pe a partir da viatura (offset local). So vale se estiver NA RUA (no de carro <= 4 m) ou NA CALCADA
// (no de pedestre <= 4 m). Se cair em casa/parede, aproxima do eixo da rua. Altura = chao + folga (evita nascer
// dentro do terreno em ladeira e cair para fora do mapa).
static CVector WalkSpotAtCar(int carRef, float ox, float oy, float groundZ)
{
    const float scales[3] = { 1.0f, 0.5f, 0.0f };
    CVector result(0.0f, 0.0f, groundZ);
    for (float k : scales)
    {
        float x = 0, y = 0, z = 0;
        STORE_COORDS_FROM_CAR_WITH_OFFSET(carRef, ox * k, oy, 0.0f, &x, &y, &z);
        CVector flat(x, y, groundZ);
        float zz = groundZ;
        bool valid = false;

        auto cn = GET_CLOSEST_CAR_NODE(x, y, groundZ);
        if (!IsZeroNode(cn) && Dist2D(cn, flat) <= 4.0 && fabsf(cn.z - groundZ) < 6.0f)
            valid = true;

        auto pn = STORE_PED_PATH_COORDS_CLOSEST_TO(x, y, groundZ);
        if (!IsZeroNode(pn) && Dist2D(pn, flat) <= 4.0 && fabsf(pn.z - groundZ) < 6.0f)
        {
            valid = true;
            if (pn.z > zz) zz = pn.z; // calcada/terreno mais alto que a rua
        }

        result = CVector(x, y, zz);
        if (valid) break; // ultima tentativa (k = 0) = ponto sobre o eixo, aceito sem validar
    }
    result.z += 0.5f;
    return result;
}

// Ponto a pe EXATO a partir do carro (offset local) — usado so para o prisioneiro, ao lado da porta
static CVector SpotAtCar(int carRef, float ox, float oy, float groundZ)
{
    float x = 0, y = 0, z = 0;
    STORE_COORDS_FROM_CAR_WITH_OFFSET(carRef, ox, oy, 0.0f, &x, &y, &z);
    return CVector(x, y, groundZ + 0.3f);
}

// Fora de combate: inexistente, morto ou inconsciente
static bool IsDown(int ref)
{
    if (ref <= 0 || !ACTOR_DEFINED(ref) || ACTOR_DEAD(ref)) return true;
    auto ped = Peds::GetPed(ref);
    if (ped && ped->flags.isInconcious) return true;
    return false;
}

// Criminoso ainda hostil (de pe ou em carro, nao rendido/algemado)
static bool IsHostileAlive(int ref)
{
    if (IsDown(ref)) return false;
    auto ped = Peds::GetPed(ref);
    if (ped && (ped->flags.hasSurrended || ped->flags.isHandcuffed)) return false;
    return true;
}

// Mais proximo dentro de maxDist entre refs (ignora quem esta fora de combate / nao hostil conforme hostileOnly)
static int NearestOf(const std::vector<int>& refs, CVector from, float maxDist, bool hostileOnly)
{
    int best = -1;
    double bestD = maxDist;
    for (int r : refs)
    {
        if (hostileOnly ? !IsHostileAlive(r) : IsDown(r)) continue;
        double d = distanceBetweenPoints(from, GetPedPosition(r));
        if (d < bestD)
        {
            bestD = d;
            best = r;
        }
    }
    return best;
}

static void SetupCriminal(int ref, int weapon)
{
    auto ped = Peds::RegisterPed(ref);
    if (!ped) return;

    Criminals::AddCriminal(ped);
    ped->ShowBlip(COLOR_CRIMINAL);
    ped->flags.willSurrender = false;
    ped->flags.willKillCops = true;
    ped->flags.calloutControlsTarget = true; // fica trocando tiro com a guarnicao (alvo vem do monitor da ocorrencia)
    ped->flags.showWidget = false; // mao so aparece ao render / cair / abordar (fluxo normal do mod)
    SET_ACTOR_HEALTH(ref, AMBUSH_CRIMINAL_HEALTH);

    int ammo = (weapon == 30) ? 300 : 200;
    GIVE_ACTOR_WEAPON(ref, weapon, ammo);
    SET_CURRENT_ACTOR_WEAPON(ref, weapon);
}

// Reemite o combate: guarnicao x criminosos (e criminosos x guarnicao/player)
static void CommandCombat(AmbushState& st)
{
    // Guarnicao revida em quem estiver mais perto
    if (st.copsExited)
    {
        for (int cop : st.cops)
        {
            if (IsDown(cop)) continue;
            if (IS_CHAR_IN_ANY_CAR(cop)) continue;
            auto cp = Peds::GetPed(cop);
            if (cp && cp->isLeavingCar) continue;

            int target = NearestOf(st.criminals, GetPedPosition(cop), 120.0f, true);
            if (target > 0)
                KILL_ACTOR(cop, target);
        }
    }

    // Criminosos: prioridade na guarnicao; se acabou, player
    auto playerRef = GetPlayerActor();
    for (int crim : st.criminals)
    {
        if (!IsHostileAlive(crim)) continue;
        if (IS_CHAR_IN_ANY_CAR(crim)) continue;
        if (st.phase == 1 && crim == st.escapeDriver) continue; // esta indo pro carro de fuga
        if (st.phase == 1 && std::find(st.escapeCrew.begin(), st.escapeCrew.end(), crim) != st.escapeCrew.end())
            continue; // parceiro embarcando no carro de fuga

        auto pos = GetPedPosition(crim);
        bool playerOk = ACTOR_DEFINED(playerRef) && !ACTOR_DEAD(playerRef);
        int target = -1;
        // Legitima defesa: so mira no player se ele chegar bem perto
        if (playerOk && distanceBetweenPoints(pos, GetPlayerPosition()) < (double)AMBUSH_SELF_DEFENSE_DIST)
            target = playerRef;
        // Senao continua no tiroteio com a guarnicao encurralada
        if (target <= 0)
            target = NearestOf(st.cops, pos, 90.0f, false);
        // Guarnicao toda caida: parte pra cima do player
        if (target <= 0 && playerOk)
            target = playerRef;
        if (target > 0)
            KILL_ACTOR(crim, target);
    }
}

// Remove um carro (e, se for a viatura, os policiais) quando o player se afasta mais de 'dist' m.
static void ScheduleCarCleanup(int car, std::vector<int> cops, float dist, const char* name)
{
    if (car <= 0) return;
    ScriptTask* t = new ScriptTask(name);
    t->onBegin = []() {};
    t->onExecute = [car, dist]() -> int {
        if (!CAR_DEFINED(car)) return SCRIPT_SUCCESS;
        if (distanceBetweenPoints(GetCarPosition(car), GetPlayerPosition()) < (double)dist)
            return SCRIPT_KEEP_GOING;
        return SCRIPT_SUCCESS;
    };
    t->onComplete = [car, cops]() {
        if (CAR_DEFINED(car))
        {
            auto v = Vehicles::GetVehicle(car);
            if (v && !v->IsPlayerInside())
            {
                v->HideBlip();
                v->QueueDestroy(false);
            }
        }
        for (int cop : cops)
        {
            auto p = Peds::GetPed(cop);
            if (p && Peds::IsValid(p)) p->QueueDestroy();
        }
    };
    t->Start();
}

// Policiais sobreviventes pegam a viatura e vao embora; somem quando a viatura se afasta.
static void CopsDriveAway(AmbushState& st)
{
    int car = st.copCar;
    if (car <= 0 || !CAR_DEFINED(car) || IS_CAR_DEAD(car)) return;

    std::vector<int> alive;
    for (int cop : st.cops)
        if (!IsDown(cop)) alive.push_back(cop);
    if (alive.empty()) return;

    ScriptTask* t = new ScriptTask("ambush_cops_leave");
    auto elapsed = std::make_shared<int>(0);
    t->onBegin = [car, alive]() {
        SET_CAR_ENGINE_OPERATION(car, true);
        auto v = Vehicles::GetVehicle(car);
        if (v) v->HideBlip();
        for (size_t i = 0; i < alive.size(); i++)
        {
            int cop = alive[i];
            auto p = Peds::GetPed(cop);
            if (p) p->HideBlip();
            CLEAR_ACTOR_TASK(cop);
            FREEZE_CHAR_POSITION(cop, false);
            if (i == 0)
                ENTER_CAR_AS_DRIVER_AS_ACTOR(cop, car, 15000);
            else
                ACTOR_ENTER_CAR_PASSENGER_SEAT(cop, car, 15000, (int)i - 1);
        }
    };
    auto reissue = std::make_shared<int>(0);
    t->onExecute = [car, alive, elapsed, reissue]() -> int {
        if (!CAR_DEFINED(car)) return SCRIPT_CANCEL;
        int dt = menuSZK ? menuSZK->deltaTime : 50;
        *elapsed += dt;
        *reissue += dt;
        auto v = Vehicles::GetVehicle(car);
        bool driverIn = v && v->GetCurrentDriver() > 0;
        if (driverIn) return SCRIPT_SUCCESS; // parte assim que o motorista senta (nao espera os outros)

        // Ainda nao sentou: reemite a ordem de embarque a cada 5 s
        if (*reissue >= 5000)
        {
            *reissue = 0;
            for (size_t i = 0; i < alive.size(); i++)
            {
                int cop = alive[i];
                if (IsDown(cop) || IS_CHAR_IN_ANY_CAR(cop)) continue;
                CLEAR_ACTOR_TASK(cop);
                if (i == 0)
                    ENTER_CAR_AS_DRIVER_AS_ACTOR(cop, car, 15000);
                else
                    ACTOR_ENTER_CAR_PASSENGER_SEAT(cop, car, 15000, (int)i - 1);
            }
        }
        if (*elapsed >= 25000) return SCRIPT_SUCCESS;
        return SCRIPT_KEEP_GOING;
    };
    t->onComplete = [car]() {
        if (!CAR_DEFINED(car)) return;
        auto v = Vehicles::GetVehicle(car);
        if (!v || v->GetCurrentDriver() <= 0) return;
        ScriptTask::DriveAwayFast(car, 60000); // sai rapido; se nao sumir em 60 s e estiver longe, e removida
    };
    t->Start();
}

static void FinishAmbush(AmbushState& st)
{
    ReleaseCars(st);
    RemoveChiefBlip(st);

    // Policiais vivos vao embora na viatura; os carros dos criminosos somem quando o player se afasta
    CopsDriveAway(st);
    ScheduleCarCleanup(st.copCar, st.cops, 140.0f, "ambush_cleanup_copcar");
    ScheduleCarCleanup(st.blockCarA, {}, 150.0f, "ambush_cleanup_a");
    ScheduleCarCleanup(st.blockCarB, {}, 150.0f, "ambush_cleanup_b");
}


// Devolve o transito ao normal (so se foi a emboscada que o ligou)
static void ReleaseTraffic(AmbushState& st)
{
    if (!st.trafficOnByAmbush) return;
    st.trafficOnByAmbush = false;
    if (TrafficControl::IsEnabled())
        TrafficControl::SetEnabled(false);
}

// Motorista da fuga morto: o carro nao pode continuar ligado "querendo andar"
static void StopDriverlessCar(AmbushState& st)
{
    if (st.escapeCar <= 0 || !CAR_DEFINED(st.escapeCar)) return;
    auto ev = Vehicles::GetVehicle(st.escapeCar);
    int d = ev ? ev->GetCurrentDriver() : -1;
    if (d > 0 && !IsDown(d)) return; // ainda tem motorista vivo
    SET_CAR_ENGINE_OPERATION(st.escapeCar, false);
    SET_CAR_MAX_SPEED(st.escapeCar, 0.0f);
}

// Ainda ha alguem da gangue (fora o chefe) hostil e vivo?
static bool AnyGangHostile(const AmbushState& st)
{
    std::vector<int> all(st.criminals);
    all.push_back(st.escapeDriver);
    for (int c : st.escapeCrew) all.push_back(c);
    for (int c : st.bailPeds) all.push_back(c);
    for (int r : all)
        if (r > 0 && r != st.chief && IsHostileAlive(r)) return true;
    return false;
}

// Carro de fuga capotou / pegou fogo / foi destruido / encalhou: a gangue desce e troca tiro a pe
static void BailOutEscape(AmbushState& st, bool chiefFlees)
{
    st.bailed = true;
    st.chiefFlees = chiefFlees;
    st.bailFleeTimer = 3000; // ordena fuga do chefe ja no proximo tick
    st.bailElapsed = 0;
    st.bailAttackTimer = REISSUE_MS; // ja ataca no proximo tick

    std::vector<int> who;
    who.push_back(st.chief);
    who.push_back(st.escapeDriver);
    for (int c : st.escapeCrew) who.push_back(c);
    if (st.escapeCar > 0 && CAR_DEFINED(st.escapeCar))
    {
        auto ev = Vehicles::GetVehicle(st.escapeCar);
        if (ev)
            for (int o : ev->GetCurrentOccupants()) who.push_back(o);
    }

    st.bailPeds = who;

    for (int r : who)
    {
        if (r <= 0 || IsDown(r)) continue;
        auto ped = Peds::GetPed(r);
        if (!ped) continue;
        ped->flags.forceStayInVehicle = false;
        if (r == st.chief && chiefFlees)
        {
            // Chefe: desce e tenta fugir a pe; a IA de criminoso o faz se render se o player chegar perto
            ped->flags.calloutControlsTarget = false;
            ped->flags.willSurrender = false;
            ped->flags.willKillCops = false;
        }
        else
        {
            ped->flags.calloutControlsTarget = true; // a ocorrencia comanda o tiroteio (reemite KILL_ACTOR)
            ped->flags.willSurrender = false;
            ped->flags.willKillCops = true;
        }
        ped->flags.hasSurrended = false;
        ped->flags.isFleeing = false;
        ped->flags.showWidget = false;
        if (IS_CHAR_IN_ANY_CAR(r)) ped->LeaveCar();
    }
}

// Enquanto a gangue esta a pe depois da fuga: forca saida do carro, ataca o player e,
// se o chefe ficar sozinho, ele se rende (pra o player poder prende-lo)
static void UpdateBailedOut(AmbushState& st, int dt)
{
    st.bailElapsed += dt;
    st.bailAttackTimer += dt;

    std::vector<int> who;
    who.push_back(st.chief);
    for (int c : st.criminals) who.push_back(c);
    who.push_back(st.escapeDriver);
    for (int c : st.escapeCrew) who.push_back(c);
    for (int c : st.bailPeds) who.push_back(c);

    const int playerRef = GetPlayerActor();
    const bool playerOk = ACTOR_DEFINED(playerRef) && !ACTOR_DEAD(playerRef);

    // Quem continua preso no carro apos 3 s (capotado: a porta nao abre) e retirado a forca
    if (st.bailElapsed >= 3000 && st.escapeCar > 0 && CAR_DEFINED(st.escapeCar))
    {
        for (int r : who)
        {
            if (r <= 0 || IsDown(r)) continue;
            if (GetVehiclePedIsUsing(r) != st.escapeCar) continue;
            REMOVE_CHAR_FROM_CAR_MAINTAIN_POSITION(r, st.escapeCar);
        }
    }

    // Ataque reemitido a cada 2 s (KILL_ACTOR unico se perde)
    if (st.bailAttackTimer >= REISSUE_MS)
    {
        st.bailAttackTimer = 0;
        for (int r : who)
        {
            if (!IsHostileAlive(r)) continue;
            if (IS_CHAR_IN_ANY_CAR(r)) continue;
            auto ped = Peds::GetPed(r);
            if (!ped || ped->flags.hasSurrended) continue;
            if (r == st.chief && st.chiefFlees) continue; // chefe foge, nao ataca
            if (playerOk) KILL_ACTOR(r, playerRef);
        }
        StopDriverlessCar(st);
    }

    // Chefe fugindo a pe: reemite a fuga a cada 3 s
    st.bailFleeTimer += dt;
    if (st.chiefFlees && st.bailFleeTimer >= 3000)
    {
        st.bailFleeTimer = 0;
        auto chiefP = Peds::GetPed(st.chief);
        if (chiefP && IsHostileAlive(st.chief) && !IS_CHAR_IN_ANY_CAR(st.chief) && playerOk)
            FLEE_FROM_ACTOR(st.chief, playerRef, 150.0f, -1);
    }

    // Chefe sozinho (todos os outros caidos): rende-se
    auto cp = Peds::GetPed(st.chief);
    if (!cp || IsDown(st.chief) || IS_CHAR_IN_ANY_CAR(st.chief)) { st.bailSoloTimer = 0; return; }
    bool othersAlive = false;
    for (int r : who)
    {
        if (r == st.chief || r <= 0) continue;
        if (IsHostileAlive(r)) { othersAlive = true; break; }
    }
    if (othersAlive) { st.bailSoloTimer = 0; return; }
    st.bailSoloTimer += dt;
    if (st.bailSoloTimer >= 2500)
    {
        cp->flags.calloutControlsTarget = true;
        cp->flags.willKillCops = false;
        cp->flags.hasSurrended = true;
        cp->flags.showWidget = true; // mao: Conduzir / Levar / Chamar viatura
        cp->SetCanDoHandsup();
    }
}

// Fase 2: chefe fugindo. Mantem a marcacao vermelha (nativa + mod) ate ele ser recuperado/neutralizado.
// Retorna true quando o chefe foi recuperado / morreu / sumiu.
static bool UpdateFugitive(AmbushState& st, int dt)
{
    auto cp = (st.chief > 0) ? Peds::GetPed(st.chief) : nullptr;
    if (st.chief <= 0 || IsDown(st.chief) || !cp)
    {
        // Chefe caiu (morto / inconsciente). Quem sobrou da gangue (inclusive dentro do carro) desce e luta ate cair;
        // so depois a ocorrencia segue.
        if (!st.bailed && AnyGangHostile(st)) BailOutEscape(st, false);
        if (st.bailed)
        {
            UpdateBailedOut(st, dt);
            if (AnyGangHostile(st)) return false;
        }
        return true;
    }
    if (cp->flags.isHandcuffed || cp->flags.hasSurrended) return true; // recuperado

    if (!st.fugitiveInit)
    {
        st.fugitiveInit = true;
        if (!st.bailed)
        {
        // A ocorrencia solta o comando: a IA normal de criminoso volta a controlar quem sobrou
        for (int c : st.criminals)
        {
            auto ped = Peds::GetPed(c);
            if (ped) ped->flags.calloutControlsTarget = false;
        }
        if (!IS_CHAR_IN_ANY_CAR(st.chief))
        {
            cp->flags.calloutControlsTarget = false; // a pe: IA normal (foge / pode se render a abordagem)
            FLEE_FROM_ACTOR(st.chief, GetPlayerActor(), 120.0f, -1);
        }
        else
            cp->flags.calloutControlsTarget = true; // no carro: IA nao o faz levantar a mao
        }
    }

    // Mao nunca aparece no chefe/carro durante a fuga (so ao render / ser abordado a pe)
    if (cp->flags.calloutControlsTarget)
    {
        cp->flags.showWidget = false;
        if (cp->IsPerformingAnimation("handsup")) cp->ClearAnim();
    }
    // Carro de fuga inutilizado (destruido / fogo / capotado / encalhado): a gangue desce e luta
    if (!st.bailed && st.escapeCar > 0)
    {
        bool disabled = false;
        if (!CAR_DEFINED(st.escapeCar) || IS_CAR_DEAD(st.escapeCar) || IS_CAR_ON_FIRE(st.escapeCar))
            disabled = true;
        else
        {
            auto ev = Vehicles::GetVehicle(st.escapeCar);
            if (ev && ev->ptr)
            {
                CMatrix* mat = SZK_GetMatrix((CVehicle*)ev->ptr);
                if (mat && mat->at.z < 0.4f) st.flipTimer += dt; else st.flipTimer = 0; // 'at' = eixo de cima do carro
            }
            if (st.flipTimer >= 1500) disabled = true;

            if (CAR_SPEED(st.escapeCar) < 2.0f) st.lowSpeedTimer += dt; else st.lowSpeedTimer = 0;
            if (st.lowSpeedTimer >= 10000) disabled = true;
        }
        if (disabled) BailOutEscape(st, false);
        else
        {
            // Motorista morto/caido com gente no carro: a gangue desce para proteger o chefe, que foge a pe
            auto ev2 = Vehicles::GetVehicle(st.escapeCar);
            int drv = ev2 ? ev2->GetCurrentDriver() : -1;
            bool driverDown = (drv <= 0 || IsDown(drv)) && GetVehiclePedIsUsing(st.chief) == st.escapeCar;
            if (driverDown) st.driverDownTimer += dt; else st.driverDownTimer = 0;
            if (st.driverDownTimer >= 1000)
            {
                BailOutEscape(st, true);
                StopDriverlessCar(st);
            }
        }
    }
    if (st.bailed) UpdateBailedOut(st, dt);

    if (!st.bailed && st.escapeCar > 0 && GetVehiclePedIsUsing(st.chief) == st.escapeCar)
    {
        auto ev = Vehicles::GetVehicle(st.escapeCar);
        if (ev) ev->flags.showWidget = false;

        // Mantem o carro andando: reemite destino periodicamente e se ficar parado
        st.driveTimer += dt;
        float spd = CAR_SPEED(st.escapeCar);
        if (spd < 2.0f) st.stuckTimer += dt; else st.stuckTimer = 0;
        if (st.driveTimer >= 10000 || st.stuckTimer >= 3000)
        {
            st.driveTimer = 0;
            st.stuckTimer = 0;
            SET_CAR_ENGINE_OPERATION(st.escapeCar, true);
            auto player = GetPlayerPosition();
            auto carPos = GetCarPosition(st.escapeCar);
            // destino longe, no sentido oposto ao jogador
            float ax = carPos.x - player.x, ay = carPos.y - player.y;
            float base = atan2f(ay, ax) + ((float)getRandomNumber(-60, 60)) * 0.017453292f;
            auto far = GET_CLOSEST_CAR_NODE(carPos.x + cosf(base) * 500.0f, carPos.y + sinf(base) * 500.0f, carPos.z);
            CAR_DRIVE_TO(st.escapeCar, far.x, far.y, far.z);
        }
    }

    // Aguia acompanha o fugitivo: o centro da orbita segue o carro de fuga (ou o chefe, se estiver a pe)
    if (g_bankRobberyHeliActive)
    {
        int carNow = GetVehiclePedIsUsing(st.chief);
        if (carNow > 0 && CAR_DEFINED(carNow))
            DualPatrol::SetBankHeliOrbitCenter(GetCarPosition(carNow));
        else
            DualPatrol::SetBankHeliOrbitCenter(GetPedPosition(st.chief));
    }

    st.proofsTimer += dt;
    if (st.proofsTimer >= 1000)
    {
        st.proofsTimer = 0;
        cp->ShowBlip(kChiefBlipColor); // chefe roxo: diferente dos aliados (vermelhos)
        if (st.chiefBlip <= 0)
        {
            st.chiefBlip = ADD_BLIP_FOR_CHAR(st.chief);
            if (st.chiefBlip > 0) SET_MARKER_COLOR_TO(st.chiefBlip, kChiefNativeBlipColor);
        }
        int car = GetVehiclePedIsUsing(st.chief);
        if (car > 0)
        {
            auto v = Vehicles::GetVehicle(car);
            if (v) v->ShowBlip(COLOR_CRIMINAL); // carro da fuga sempre marcado
            if (car == st.escapeCar) ProtectEscapeCar(car);
        }
    }
    return false;
}

// Criminosos libertam o chefe e tentam fugir no carro
static void StartRescue(AmbushState& st)
{
    st.phase = 1;
    st.rescueElapsed = 0;
    st.rescueOrderTimer = REISSUE_MS; // ordena ja no proximo tick

    // Carro de fuga: o primeiro dos carros dos criminosos que ainda esta inteiro
    auto carOk = [](int c) { return c > 0 && CAR_DEFINED(c) && !IS_CAR_DEAD(c); };
    st.escapeCar = carOk(st.blockCarA) ? st.blockCarA : (carOk(st.blockCarB) ? st.blockCarB : -1);

    // Motorista da fuga: criminoso hostil mais perto do carro
    if (st.escapeCar > 0)
        st.escapeDriver = NearestOf(st.criminals, GetCarPosition(st.escapeCar), 1000.0f, true);

    // Carro de fuga continua sem explodir, mas passa a aceitar bala (player precisa conseguir pará-lo)
    ProtectEscapeCar(st.escapeCar);
    SetChiefProtected(st.chief, false); // livre e hostil: vida normal, pode morrer
    // Marcacao NUNCA some durante a fuga: blip nativo do chefe passa a vermelho e o carro de fuga e marcado
    if (st.chiefBlip > 0) SET_MARKER_COLOR_TO(st.chiefBlip, kChiefNativeBlipColor); // chefe continua roxo
    if (st.escapeCar > 0)
    {
        auto ev = Vehicles::GetVehicle(st.escapeCar);
        if (ev) ev->ShowBlip(COLOR_CRIMINAL);
    }

    auto chiefPed = Peds::GetPed(st.chief);
    if (chiefPed)
    {
        chiefPed->flags.isHandcuffed = false; // libertado
        chiefPed->flags.calloutControlsTarget = true; // a ocorrencia comanda (IA nao o faz levantar a mao nem cancelar o embarque)
        chiefPed->flags.hasSurrended = false;
        chiefPed->ClearAnim();
        FREEZE_CHAR_POSITION(st.chief, false);
        CLEAR_ACTOR_TASK(st.chief);
        chiefPed->flags.willSurrender = false;
        chiefPed->flags.willKillCops = false;
        chiefPed->flags.showWidget = false; // livre e fugindo: mao so aparece se ele render
        chiefPed->ShowBlip(kChiefBlipColor);
        Criminals::AddCriminal(chiefPed); // ocorrencia so termina quando ele for neutralizado
        chiefPed->LeaveCar();
    }

    if (st.escapeDriver > 0)
    {
        auto drv = Peds::GetPed(st.escapeDriver);
        if (drv) drv->flags.forceStayInVehicle = true; // nao desce do carro de fuga (IA do criminoso respeita)
    }

    // Parceiros que vao junto: ate 2 (bancos de tras), os mais perto do carro. Os outros ficam atirando.
    st.escapeCrew.clear();
    if (st.escapeCar > 0)
    {
        std::vector<int> pool;
        for (int c : st.criminals)
            if (c != st.escapeDriver && IsHostileAlive(c)) pool.push_back(c);
        for (int n = 0; n < 2; n++)
        {
            int pick = NearestOf(pool, GetCarPosition(st.escapeCar), 60.0f, true);
            if (pick <= 0) break;
            st.escapeCrew.push_back(pick);
            pool.erase(std::remove(pool.begin(), pool.end(), pick), pool.end());
            auto cp = Peds::GetPed(pick);
            if (cp) cp->flags.forceStayInVehicle = true;
        }
    }

    g_customCalloutEndMessage.clear();
    BottomMessage::SetMessage(GetTranslatedText("t_ambush_boss_freed"), 4500);
}

// Retorna true quando a fuga comecou (ou a fase terminou) e o monitor pode sair
static bool UpdateRescue(AmbushState& st, int dt)
{
    st.rescueElapsed += dt;
    st.rescueOrderTimer += dt;

    auto carOk = [](int c) { return c > 0 && CAR_DEFINED(c) && !IS_CAR_DEAD(c); };

    // Sem carro / chefe caiu / tempo esgotado: fim da fase (chefe foge a pe pela IA do criminoso)
    if (!carOk(st.escapeCar) || IsDown(st.chief) || st.rescueElapsed >= RESCUE_TIMEOUT_MS)
    {
        st.phase = 2;
        return true;
    }

    // Motorista morto com gente ja dentro do carro: a gangue desce para proteger o chefe (que foge a pe)
    if (st.escapeDriver > 0 && IsDown(st.escapeDriver))
    {
        bool someoneIn = GetVehiclePedIsUsing(st.chief) == st.escapeCar
                         || GetVehiclePedIsUsing(st.escapeDriver) == st.escapeCar;
        for (int c : st.escapeCrew)
            if (GetVehiclePedIsUsing(c) == st.escapeCar) { someoneIn = true; break; }
        if (someoneIn)
        {
            BailOutEscape(st, true);
            StopDriverlessCar(st);
            st.phase = 2;
            return true;
        }
    }

    // Motorista morreu/caiu antes de embarcar: escolhe outro
    if (IsDown(st.escapeDriver) || !IsHostileAlive(st.escapeDriver))
    {
        st.escapeDriver = NearestOf(st.criminals, GetCarPosition(st.escapeCar), 1000.0f, true);
        if (st.escapeDriver > 0)
        {
            auto drv = Peds::GetPed(st.escapeDriver);
            if (drv) drv->flags.forceStayInVehicle = true;
        }
    }

    auto escapeVeh = Vehicles::GetVehicle(st.escapeCar);
    if (!escapeVeh) { st.phase = 2; return true; }

    {
        auto chiefP = Peds::GetPed(st.chief);
        if (chiefP)
        {
            chiefP->flags.showWidget = false;
            if (chiefP->IsPerformingAnimation("handsup")) { chiefP->ClearAnim(); CLEAR_ACTOR_TASK(st.chief); st.rescueOrderTimer = REISSUE_MS; }
        }
    }

    bool driverIn = st.escapeDriver > 0 && GetVehiclePedIsUsing(st.escapeDriver) == st.escapeCar
                    && escapeVeh->GetCurrentDriver() == st.escapeDriver;
    bool chiefIn = GetVehiclePedIsUsing(st.chief) == st.escapeCar;

    // Parceiros: quem caiu sai da lista; os demais precisam embarcar (ou o carro sai sem eles apos um tempo)
    st.escapeCrew.erase(std::remove_if(st.escapeCrew.begin(), st.escapeCrew.end(),
                        [](int c) { return !IsHostileAlive(c); }), st.escapeCrew.end());
    bool crewIn = true;
    for (int c : st.escapeCrew)
        if (GetVehiclePedIsUsing(c) != st.escapeCar) { crewIn = false; break; }
    const bool boardTimeUp = st.rescueElapsed >= 15000;

    if (driverIn && chiefIn && (crewIn || boardTimeUp))
    {
        // Quem nao conseguiu embarcar fica no tiroteio (IA normal de criminoso)
        for (int c : st.escapeCrew)
        {
            if (GetVehiclePedIsUsing(c) == st.escapeCar) continue;
            auto cp = Peds::GetPed(c);
            if (cp) cp->flags.forceStayInVehicle = false;
        }

        // Fuga: usa o proprio sistema de perseguicao do mod (igual PursuitCallout)
        SET_CAR_ENGINE_OPERATION(st.escapeCar, true);
        Chase::StartChaseWithVehicle(escapeVeh);
        escapeVeh->flags.showWidget = false; // sem icone de mao no carro de fuga
        ReleaseTraffic(st); // gangue fugiu com o chefe: o transito volta ao normal
        {
            auto chiefP = Peds::GetPed(st.chief);
            if (chiefP) { chiefP->flags.showWidget = false; chiefP->flags.calloutControlsTarget = true; }
        }

        auto player = GetPlayerPosition();
        float ang = (float)getRandomNumber(0, 359) * 0.017453292f;
        auto far = GET_CLOSEST_CAR_NODE(player.x + cosf(ang) * 700.0f, player.y + sinf(ang) * 700.0f, player.z);
        CAR_DRIVE_TO(st.escapeCar, far.x, far.y, far.z);

        BottomMessage::SetMessage(GetTranslatedText("t_ambush_boss_fleeing"), 4500);
        st.phase = 2;
        return true;
    }

    // Reemite as ordens de embarque
    if (st.rescueOrderTimer >= REISSUE_MS)
    {
        st.rescueOrderTimer = 0;

        if (!driverIn && st.escapeDriver > 0 && !IS_CHAR_IN_ANY_CAR(st.escapeDriver))
            ENTER_CAR_AS_DRIVER_AS_ACTOR(st.escapeDriver, st.escapeCar, 10000);

        int chiefCar = GetVehiclePedIsUsing(st.chief);
        if (!chiefIn && chiefCar == 0) // ja desceu da viatura: banco da frente (passageiro)
            ACTOR_ENTER_CAR_PASSENGER_SEAT(st.chief, st.escapeCar, 10000, 0);

        // Parceiros entram nos bancos de tras (1 e 2)
        for (size_t i = 0; i < st.escapeCrew.size(); i++)
        {
            int c = st.escapeCrew[i];
            if (GetVehiclePedIsUsing(c) == st.escapeCar) continue;
            if (!IS_CHAR_IN_ANY_CAR(c))
                ACTOR_ENTER_CAR_PASSENGER_SEAT(c, st.escapeCar, 10000, (int)i + 1);
        }
    }

    return false;
}

// ---------------------------------------------------------------------------
// Callout
// ---------------------------------------------------------------------------
std::string AmbushPoliceCarCallout::GetBroadcastMessage()
{
    return GetTranslatedText("callout_ambush_police_car");
}

AudioVariationGroup* AmbushPoliceCarCallout::GetBroadcastAudio()
{
    return audioCalloutAmbushPoliceCar;
}

void AmbushPoliceCarCallout::OnAccept()
{
    BottomMessage::SetMessage(GetTranslatedText("t_go_to_the_location_on_map"), 3000);

    CVector position = GetAmbushRoadNode();
    int marker = CreateMarker(position.x, position.y, position.z, 0, 3, 3);

    ScriptTask* taskApproach = new ScriptTask("ambush_police_car_approach");
    taskApproach->onBegin = []() {};
    taskApproach->onExecute = [position]() {
        if (distanceBetweenPoints(GetPlayerPosition(), position) > (double)AMBUSH_TRIGGER_DISTANCE)
            return SCRIPT_KEEP_GOING;
        return SCRIPT_SUCCESS;
    };
    taskApproach->onComplete = [marker, position]() {
        DISABLE_MARKER(marker);
        g_calloutReached = true;

        BottomMessage::SetMessage(GetTranslatedText("t_ambush_police_car_immediate_backup"), 4500);

        // Modelos: viatura 596/597/598 + policial 280 (mesmos da conducao de detido)
        const int policeModels[3] = { 596, 597, 598 };
        const int policeCarModel = policeModels[getRandomNumber(0, 2)];
        const int copSkin = 280;
        const int chiefSkin = GetRandomCriminalSkin();
        const int critCarModelA = kAmbushCriminalCars[getRandomNumber(0, 5)];
        const int critCarModelB = kAmbushCriminalCars[getRandomNumber(0, 5)];

        const int crimCount = getRandomNumber(AMBUSH_MIN_CRIMINALS, AMBUSH_MAX_CRIMINALS);
        std::vector<int> crimSkins;
        crimSkins.reserve(crimCount);
        for (int i = 0; i < crimCount; i++)
            crimSkins.push_back(GetRandomCriminalSkin());

        ModelLoader::AddModelToLoad(policeCarModel, true);
        ModelLoader::AddModelToLoad(copSkin, true);
        ModelLoader::AddModelToLoad(critCarModelA);
        ModelLoader::AddModelToLoad(critCarModelB);
        ModelLoader::AddModelToLoad(chiefSkin);
        for (int s : crimSkins)
            ModelLoader::AddModelToLoad(s);
        ModelLoader::AddModelToLoad(346); // colt
        ModelLoader::AddModelToLoad(352); // uzi
        ModelLoader::AddModelToLoad(355); // ak

        ModelLoader::LoadAll([position, policeCarModel, chiefSkin, critCarModelA, critCarModelB, crimSkins]() {
            auto failScene = [](const char* key) {
                BottomMessage::SetMessage(GetTranslatedText(key), 3000);
                g_onACallout = false;
                g_calloutReached = false;
                ClearActiveCalloutMarker();
            };

            if (!HAS_MODEL_LOADED(policeCarModel) || !HAS_MODEL_LOADED(copSkin))
            {
                failScene("t_police_car_model_not_loaded");
                return;
            }

            auto st = std::make_shared<AmbushState>();

            // ---------------- Viatura da PM (fechada) ----------------
            // Escolhe um trecho RETO de rua (no de carro dos dois lados, longe de calcada/faixa de pedestre).
            // Viatura e carros dos criminosos nascem SOBRE nos de rua; o heading vem da direcao da rua.
            CVector base0 = GET_CLOSEST_CAR_NODE(position.x, position.y, position.z);
            RoadSite site = FindRoadSite(base0);
            CVector base = site.base;
            float heading = site.ok ? site.heading : (float)getRandomNumber(0, 359);
            if (!site.ok)
                fileLog->Log("Emboscada: nenhum trecho reto de rua validado perto do ponto; cena sem carros bloqueadores");
            else if (Dist2D(site.base, base0) > 1.0)
                fileLog->Log("Emboscada: cena deslocada " + std::to_string((int)Dist2D(site.base, base0)) + " m para um trecho reto de rua");

            int copCar = CREATE_CAR_AT(policeCarModel, base.x, base.y, base.z);
            if (!CAR_DEFINED(copCar))
            {
                failScene("t_failed_to_create_police_car");
                return;
            }
            SET_CAR_Z_ANGLE(copCar, heading);
            st->copCar = copCar;
            st->groundZ = base.z;

            auto copVeh = Vehicles::RegisterVehicle(copCar);
            // Viatura nao pode explodir: imune a bala, fogo, explosao e colisao (opcode 02AC)
            ProtectCar(copCar);
            if (copVeh)
            {
                copVeh->ShowBlip(COLOR_POLICE);
                // So giroflex (sem sirene) — mesmo bit usado na conducao de detido.
                // Nao usa RegisterStaticGiroflexCar para a viatura nao ser "dispensada" no meio da ocorrencia.
                ENABLE_CAR_SIREN(copCar, false);
                if (copVeh->ptr)
                {
                    uint8_t* flags = (uint8_t*)((uintptr_t)copVeh->ptr + 0x42D + 4);
                    *flags |= 0x80;
                }
            }

            // Guarnicao: motorista + passageiro da frente
            auto setupCop = [](int ref) {
                if (ref <= 0) return;
                auto cp = Peds::RegisterPed(ref);
                if (cp) cp->ShowBlip(COLOR_POLICE);
                SET_ACTOR_HEALTH(ref, AMBUSH_COP_HEALTH);
                GIVE_ACTOR_WEAPON(ref, 22, 200);
                SET_CURRENT_ACTOR_WEAPON(ref, 22);
            };
            int copDriver = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(copCar, PedType::CivMale, copSkin);
            setupCop(copDriver);
            int copPass = CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT(copCar, PedType::CivMale, copSkin, 0);
            setupCop(copPass);
            if (copDriver > 0) st->cops.push_back(copDriver);
            if (copPass > 0) st->cops.push_back(copPass);

            // Chefe do trafico: PRISIONEIRO algemado em pe ao lado da viatura (maos para tras).
            // Antes ficava no banco de tras: la o mod nao desenha blip nem icone de interacao
            // (blip de ped so aparece fora de carro) e ele nao era identificavel.
            {
                int chiefModel = chiefSkin;
                if (!HAS_MODEL_LOADED(chiefModel))
                {
                    chiefModel = -1;
                    for (int sk : crimSkins)
                        if (HAS_MODEL_LOADED(sk)) { chiefModel = sk; break; }
                }
                if (chiefModel <= 0)
                    fileLog->Error("Emboscada: nenhum skin carregado para o chefe/prisioneiro");
                else
                {
                    // Ponto FIXO ao lado da porta de tras (lado esquerdo) da viatura — nada de no de calcada distante
                    // z = nivel da rua (antes usava o centro do carro + 0.6 e ele ficava flutuando)
                    CVector chiefPos = SpotAtCar(copCar, -1.9f, -1.0f, base.z);
                    int chief = CREATE_ACTOR_PEDTYPE(PedType::CivMale, chiefModel, chiefPos.x, chiefPos.y, chiefPos.z);
                    if (!ACTOR_DEFINED(chief))
                        fileLog->Error("Emboscada: falha ao criar o chefe/prisioneiro");
                    else
                    {
                        SET_CHAR_HEADING(chief, WrapAngle(heading + 90.0f));
                        auto cp = Peds::RegisterPed(chief);
                        if (cp)
                        {
                            cp->flags.isHandcuffed = true;
                            cp->flags.showWidget = true; // icone da mao: Conduzir / Levar / Chamar viatura
                            cp->flags.willSurrender = true;
                            cp->flags.willKillCops = false;
                            cp->flags.calloutControlsTarget = true; // IA do criminoso nao o faz fugir; a ocorrencia comanda
                            // Conta como criminoso: a ocorrencia so termina quando ele for preso/neutralizado
                            Criminals::AddCriminal(cp);
                            cp->ShowBlip(kChiefBlipColor);
                            cp->SetAnim("bomber", "PED");
                            cp->PerformAnims();
                            // So congela depois que ele assentou no chao (congelar na hora o deixava no ar)
                            WAIT(1500, [chief]() {
                                if (!ACTOR_DEFINED(chief) || ACTOR_DEAD(chief)) return;
                                auto p = Peds::GetPed(chief);
                                if (p && p->flags.isHandcuffed)
                                    FREEZE_CHAR_POSITION(chief, true);
                            });
                        }
                        // Nao morre por bala perdida durante o tiroteio (senao nao sobra prisioneiro)
                        SetChiefProtected(chief, true);
                        st->chief = chief;
                        // Marcacao NATIVA roxa (radar/mapa) — independente do blip desenhado pelo mod
                        st->chiefBlip = ADD_BLIP_FOR_CHAR(chief);
                        if (st->chiefBlip > 0)
                            SET_MARKER_COLOR_TO(st->chiefBlip, kChiefNativeBlipColor);
                        fileLog->Log("Emboscada: prisioneiro criado ref=" + std::to_string(chief));
                    }
                }
            }

            if (copVeh)
                copVeh->SetOwners();

            // ---------------- Carros que fecharam a viatura ----------------
            // Posicoes sempre sobre a rua (linha entre nos de carro, validada por no a <= 4 m)
            auto spawnBlockerAt = [heading](int model, CVector p, float angleOffset) -> int {
                if (!HAS_MODEL_LOADED(model)) return -1;
                int car = CREATE_CAR_AT(model, p.x, p.y, p.z);
                if (!CAR_DEFINED(car)) return -1;
                SET_CAR_Z_ANGLE(car, WrapAngle(heading + angleOffset));
                ProtectCar(car); // carros dos criminosos tambem nao explodem
                Vehicles::RegisterVehicle(car);
                return car;
            };

            // A: atravessado na frente | B: atras, meio torto (viatura imprensada)
            // Posicoes ja validadas em EvalRoadSite (sobre a linha entre nos de rua).
            if (site.ok)
            {
                st->blockCarA = spawnBlockerAt(critCarModelA, site.posA, 90.0f);
                st->blockCarB = spawnBlockerAt(critCarModelB, site.posB, -50.0f);
            }

            // ---------------- Criminosos (a pe, usando os carros como cobertura) ----------------
            // Pontos EXATOS por tras dos carros bloqueadores (~11 m a frente/atras) e nos flancos da viatura
            struct Spot { int car; float ox; float oy; };
            std::vector<Spot> spots;
            for (int i = 0; i < (int)crimSkins.size(); i++)
            {
                int slot = i % 4;
                float side = (getRandomNumber(0, 1) ? 1.0f : -1.0f);
                float jitter = (float)getRandomNumber(0, 10) / 10.0f; // 0..1m
                switch (slot)
                {
                    case 0: spots.push_back({ copCar,  side * (2.0f + jitter),  11.5f + jitter }); break; // atras do carro A
                    case 1: spots.push_back({ copCar,  side * (2.0f + jitter), -11.5f - jitter }); break; // atras do carro B
                    case 2: spots.push_back({ copCar,  6.5f + jitter,  1.5f }); break;                    // flanco direito
                    default: spots.push_back({ copCar, -6.5f - jitter, -1.0f }); break;                   // flanco esquerdo
                }
            }

            for (int i = 0; i < (int)crimSkins.size(); i++)
            {
                int skin = crimSkins[i];
                if (!HAS_MODEL_LOADED(skin)) continue;

                auto pos = WalkSpotAtCar(spots[i].car, spots[i].ox, spots[i].oy, base.z);
                int ref = CREATE_ACTOR_PEDTYPE(PedType::CivMale, skin, pos.x, pos.y, pos.z);
                if (!ACTOR_DEFINED(ref)) continue;

                // 2 de cada 4 com AK, 1 Uzi, 1 pistola (igual ao tiroteio da favela)
                int weapon = (i % 4 == 0 || i % 4 == 1) ? 30 : ((i % 4 == 2) ? 28 : 22);
                SetupCriminal(ref, weapon);
                st->criminals.push_back(ref);
            }

            g_customCalloutEndMessage.clear(); // mensagem padrao "Ocorrencia encerrada" (igual as outras ocorrencias)
            g_calloutEndGraceMs = 20000;

            if (st->chief > 0)
                BottomMessage::AddMessage(GetTranslatedText("t_ambush_boss_in_police_car"), 5000);

            // Aguia sobrevoando desde o inicio (igual ao assalto a banco; mesma opcao aguia_no_banco do settings.ini).
            // Ao encerrar a ocorrencia o Callouts.cpp faz ela subir e ir embora.
            if (g_aguiaNoBanco == 1)
                DualPatrol::SpawnOrbitLockHeliAt(base, 497, 80, 60, 1003, 50, true);

            // Primeiros disparos: atrasa um pouco p/ anim/arma estabilizar (igual a favela)
            WAIT(500, [st]() {
                CommandCombat(*st);
            });

            // ---------------- Monitor da ocorrencia ----------------
            // Transito comum nao enlouquece com o tiroteio: usa o 'Controle de transito' do mod
            // (sem carros novos + carros comuns parados) durante a ocorrencia, poupando os carros da propria emboscada.
            TrafficControl::ClearExemptVehicles();
            TrafficControl::AddExemptVehicle(st->copCar);
            TrafficControl::AddExemptVehicle(st->blockCarA);
            TrafficControl::AddExemptVehicle(st->blockCarB);
            if (!TrafficControl::IsEnabled())
            {
                TrafficControl::SetEnabled(true);
                st->trafficOnByAmbush = true;
            }
            {
                ScriptTask* trafficRestore = new ScriptTask("ambush_traffic_restore");
                trafficRestore->onBegin = []() {};
                trafficRestore->onExecute = []() -> int {
                    return Callouts::IsInCallout() ? SCRIPT_KEEP_GOING : SCRIPT_SUCCESS;
                };
                trafficRestore->onComplete = [st]() {
                    // So desliga se foi a emboscada que ligou (se o jogador ligou/desligou na mao, respeita)
                    ReleaseTraffic(*st);
                    TrafficControl::ClearExemptVehicles();
                };
                trafficRestore->Start();
            }

            ScriptTask* monitor = new ScriptTask("ambush_police_car_monitor");
            monitor->onBegin = []() {};
            monitor->onExecute = [st]() -> int {
                if (!Callouts::IsInCallout()) { FinishAmbush(*st); return SCRIPT_CANCEL; } // terminou / cancelada

                int dt = menuSZK ? menuSZK->deltaTime : 50;

                // Fase 2 (chefe fugindo): so acompanha/marca ate ele ser recuperado
                if (st->phase >= 2)
                {
                    if (UpdateFugitive(*st, dt)) { FinishAmbush(*st); return SCRIPT_CANCEL; }
                    return SCRIPT_KEEP_GOING;
                }
                st->elapsed += dt;

                // Reforca a imunidade dos carros (nada de explodir durante a ocorrencia)
                st->proofsTimer += dt;
                if (st->proofsTimer >= 1000)
                {
                    st->proofsTimer = 0;
                    ProtectCar(st->copCar);
                    // Prisioneiro: recompoe a vida se o fogo cruzado baixar muito (continua podendo morrer se for alvo direto)
                    if (st->chief > 0 && !st->chiefPosed && ACTOR_DEFINED(st->chief) && !ACTOR_DEAD(st->chief)
                        && ACTOR_HEALTH(st->chief) < 300)
                        SetChiefProtected(st->chief, true);
                    // Carro de fuga (fase 1) aceita bala p/ o player poder parar; so nao explode
                    if (st->phase == 1 && st->escapeCar > 0)
                        ProtectEscapeCar(st->escapeCar);
                    if (!(st->phase == 1 && st->escapeCar == st->blockCarA)) ProtectCar(st->blockCarA);
                    if (!(st->phase == 1 && st->escapeCar == st->blockCarB)) ProtectCar(st->blockCarB);
                }

                // Guarnicao desembarca e reage
                if (!st->copsExited && st->elapsed >= COP_EXIT_DELAY_MS)
                {
                    st->copsExited = true;
                    for (int cop : st->cops)
                    {
                        if (IsDown(cop)) continue;
                        auto cp = Peds::GetPed(cop);
                        if (cp) cp->LeaveCar();
                    }
                }

                // Reemite o combate
                st->reissueTimer += dt;
                if (st->reissueTimer >= REISSUE_MS)
                {
                    st->reissueTimer = 0;
                    CommandCombat(*st);
                }

                // Trava de seguranca: enquanto a guarnicao ainda resiste, criminoso que ficar longe da cena
                // (> 70 m da viatura) volta para perto dela — nada de gangue separada a 100-150 m.
                st->leashTimer += dt;
                if (st->phase == 0 && st->leashTimer >= 3000 && st->copCar > 0 && CAR_DEFINED(st->copCar))
                {
                    st->leashTimer = 0;
                    bool copAlive = false;
                    for (int cop : st->cops)
                        if (!IsDown(cop)) { copAlive = true; break; }
                    if (copAlive)
                    {
                        auto carPos = GetCarPosition(st->copCar);
                        for (int crim : st->criminals)
                        {
                            if (!IsHostileAlive(crim) || IS_CHAR_IN_ANY_CAR(crim)) continue;
                            if (distanceBetweenPoints(GetPedPosition(crim), carPos) <= 70.0) continue;
                            float side = getRandomNumber(0, 1) ? 1.0f : -1.0f;
                            auto back = WalkSpotAtCar(st->copCar, side * 3.0f, getRandomNumber(0, 1) ? 14.0f : -14.0f, st->groundZ);
                            SET_CHAR_COORDINATES(crim, back.x, back.y, back.z);
                            fileLog->Log("Emboscada: criminoso longe da cena foi trazido de volta");
                        }
                    }
                }

                // Gangue neutralizada: libera o prisioneiro para o player prender (ele ja esta visivel desde o inicio)
                if (st->phase == 0 && st->chief > 0 && !IsDown(st->chief) && !st->chiefPosed)
                {
                    bool anyHostile = false;
                    for (int c : st->criminals)
                        if (IsHostileAlive(c)) { anyHostile = true; break; }

                    if (!anyHostile)
                    {
                        st->chiefExitTimer += dt;
                        if (st->chiefExitTimer >= 1500)
                        {
                            st->chiefPosed = true; // "neutralizada": a partir daqui nao ha mais resgate
                            SetChiefProtected(st->chief, false);
                            auto chiefPed = Peds::GetPed(st->chief);
                            if (chiefPed)
                            {
                                chiefPed->flags.showWidget = true;
                                chiefPed->ShowBlip(kChiefBlipColor);
                            }
                            BottomMessage::SetMessage(GetTranslatedText("t_ambush_arrest_the_boss"), 4000);
                        }
                    }
                    else
                        st->chiefExitTimer = 0;
                }

                // Prisioneiro levado (porta-malas da viatura de conducao / dentro de um carro): conta como preso
                if (st->phase == 0 && st->chiefPosed && st->chief > 0 && ACTOR_DEFINED(st->chief))
                {
                    auto cp = Peds::GetPed(st->chief);
                    if (cp && Criminals::IsCriminal(cp))
                    {
                        bool taken = IS_CHAR_IN_ANY_CAR(st->chief);
                        if (!taken)
                        {
                            for (auto& kv : Vehicles::GetVehiclesMap())
                            {
                                auto v = kv.second;
                                if (!v || !v->trunk || !v->trunk->HasPedsInside()) continue;
                                for (int r : v->trunk->GetPedsInTrunk())
                                    if (r == st->chief) { taken = true; break; }
                                if (taken) break;
                            }
                        }
                        if (taken)
                        {
                            Criminals::RemoveCriminal(cp);
                            cp->HideBlip();
                            RemoveChiefBlip(*st);
                        }
                    }
                }

                if (st->phase == 0)
                {
                    // Guarnicao toda fora de combate => criminosos libertam o chefe
                    bool copsDown = true;
                    for (int cop : st->cops)
                        if (!IsDown(cop)) { copsDown = false; break; }

                    if (copsDown) st->copsDownTimer += dt; else st->copsDownTimer = 0;

                    if (copsDown && st->copsDownTimer >= COPS_DOWN_BEFORE_RESCUE_MS
                        && st->chief > 0 && !IsDown(st->chief) && !st->chiefPosed
                        && distanceBetweenPoints(GetPedPosition(st->chief), GetCarPosition(st->copCar)) < 15.0)
                    {
                        bool anyHostile = false;
                        for (int c : st->criminals)
                            if (IsHostileAlive(c)) { anyHostile = true; break; }

                        if (anyHostile)
                            StartRescue(*st);
                    }
                }
                else if (st->phase == 1)
                {
                    UpdateRescue(*st, dt); // ao terminar vira fase 2 (fugitivo) e o monitor segue acompanhando
                }

                return SCRIPT_KEEP_GOING;
            };
            monitor->onComplete = []() {};
            monitor->Start();
        });
    };
    taskApproach->Start();
}
