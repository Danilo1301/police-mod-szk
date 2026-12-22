#include "Partners.h"
#include "DualPatrol.h"
#include "PartnersWidgetSystem.h"
#include "WorldWidgets.h"

#include "BottomMessage.h"
#include "Weapons.h"
#include "Skins.h"
#include "CleoFunctions.h"
#include "Peds.h"
#include "ModelLoader.h"
#include "OptionsWindow.h"
#include "ModData.h"
#include "Criminals.h"
#include "Vehicles.h"
#include "Chase.h"
#include "GpsAutoRoute.h"
#include "PassengerTouch.h"
#include "IMultiRemap.h"
#include <set>
#include <map>
#include <algorithm>
extern bool g_partnersWaiting;
extern IMultiRemap* multiRemap;

int g_currentSelectedSkinIndex = 0;
int g_currentSelectedWeaponIndex = 0;

std::vector<Ped*> g_allPartners;

// --- Skin salva + remap do parceiro ---
// Remap: 0 = Padrao (aleatorio); 1..N = remaps[i-1] da skin escolhida. NAO persiste: ao abrir o jogo volta sempre em Padrao.
// V85: valor da opcao Remap: 0 = Padrao (nao aplica remap), 1 = Aleatorio ("random"), 2+ = s_shownRemaps[valor-2].
// O menu NAO fecha mais ao trocar a skin: a lista de remaps so cresce (o MenuSZK v2 nao tem como limpar uma opcao),
// a escolha volta para Padrao e no spawn o nome escolhido e conferido contra os remaps da skin que vai nascer.
static int s_partnerRemapIndex = 0;
static int s_partnerRemapSkinId = -1;            // skin para a qual s_partnerRemapIndex vale
static std::vector<std::string> s_shownRemaps;   // nomes (na ordem das opcoes 2+) que o menu aberto esta mostrando
static mszk::IWindow* s_spawnMenuWindow = nullptr;     // menu de parceiros aberto
static mszk::IMenuItem* s_remapOptions = nullptr; // opcao Remap do menu aberto

// Atribuir funcao: ref do parceiro -> 2 (P2), 3 (P3) ou 4 (P4). Atribuida na ordem em que os parceiros sao criados.
static std::map<int, int> s_partnerRole;
static int s_roleBoardToken = 0;
// V85: parceiro com funcao que foi tirado do grupo na hora em que o jogador chegou perto da viatura
// (assim o grupo do jogo nao escolhe o banco sozinho). Volta ao grupo ao sentar / ao jogador se afastar.
static std::map<int, bool> s_roleDetached;
// V86: relogio (ms) + "ate quando ja esta embarcando" por parceiro, para o embarque automatico nao reiniciar quem ja esta indo
static int s_roleClock = 0;
static std::map<int, int> s_roleBoardUntil;

// Indice da skin salva (por ID do ped; o indice salvo so desempata se houver IDs repetidos no backup_peds.ini)
static int ResolveSavedSkinIndex()
{
    if (g_policeSkins.empty()) return 0;
    if (g_partnerSavedSkinId <= 0) return 0;
    int si = g_partnerSavedSkinIndex;
    if (si >= 0 && si < (int)g_policeSkins.size() && g_policeSkins[si].id == g_partnerSavedSkinId)
        return si;
    for (size_t i = 0; i < g_policeSkins.size(); i++)
        if (g_policeSkins[i].id == g_partnerSavedSkinId)
            return (int)i;
    return 0;
}

static std::vector<std::string> GetSkinRemapList(int skinId)
{
    std::vector<std::string> out;
    if (!multiRemap || skinId <= 0) return out;
    out = multiRemap->GetModelInfoRemaps(skinId);
    return out;
}

static void ApplyPartnerRemap(int pedRef, const std::string& remapName)
{
    if (!multiRemap || remapName.empty() || pedRef <= 0 || !ACTOR_DEFINED(pedRef)) return;
    // SEMPRE aplica via SetPedRemap (MultiRemap64 com API de ped). Menu Parceiros -> Remap.
    multiRemap->SetPedRemap(pedRef, remapName);
}

// Auto-mira
static int s_aimTargetRef = -1;
static int s_aimUntilMs = 0;       // mira por tempo (5s na parada)
static bool s_friskAim = false;    // mira enquanto revista
static int s_friskPartnerRef = -1;
static int s_pulseMs = 0;
static int s_pendingAutoAim = -1;  // -1 = sem mudanca pendente; 0/1 = valor ao sair do menu

// Parceiro dirige veiculo e segue ate a delegacia
static int s_drivePartnerRef = -1;
static int s_driveVehicleRef = -1;
static int s_driveFollowAccum = 0;
static bool s_vehicleStopAim = false;
static int s_driveEnterCooldownMs = 0; // evita spam ENTER_CAR (trava)

static bool SafeActor(int ref)
{
    return ref > 0 && ACTOR_DEFINED(ref);
}

// V134: parceiro MOTORISTA da patrulha (ver UpdatePartnerPatrolDriver). Enquanto ele dirige, o seguir/grupo/postura NAO mexem nele.
static int s_patrolDriverRef = -1;

// Parceiro que esta conduzindo um veiculo (custodia ou patrulha): os outros sistemas (seguir, postura, combate...) o ignoram
static bool IsDrivePartner(int r)
{
    return r > 0 && ((s_drivePartnerRef > 0 && r == s_drivePartnerRef) || (s_patrolDriverRef > 0 && r == s_patrolDriverRef));
}

// V86: o MultiRemap pode sortear o remap do ped por conta propria DEPOIS do spawn e sobrescrever o escolhido.
// Aplica o escolhido e confere (GetPedRemap) algumas vezes nos primeiros segundos; se mudou, aplica de novo.
// Poucas rechecagens (MultiRemap pode sincronizar o ped com atraso). Antes eram 6 WAIT e travava.
static void PartnerRemapCheck(int pedRef, std::string name, int step)
{
    static const int kDelays[3] = {200, 800, 1800};
    if (step < 0 || step >= 3) return;
    WAIT(kDelays[step], [pedRef, name, step]() {
        if (!SafeActor(pedRef) || ACTOR_DEAD(pedRef)) return;
        if (!multiRemap) return;
        std::string cur = multiRemap->GetPedRemap(pedRef);
        if (cur == name) return; // ja certo: nao agenda mais nada
        multiRemap->SetPedRemap(pedRef, name);
        PartnerRemapCheck(pedRef, name, step + 1);
    });
}

static void ApplyPartnerRemapVerified(int pedRef, const std::string& remapName)
{
    ApplyPartnerRemap(pedRef, remapName);
    if (multiRemap && !remapName.empty() && remapName != "random")
        PartnerRemapCheck(pedRef, remapName, 0);
}

static bool PartnerIsInCombat(int r);   // V220: definida depois de s_combatTarget
static void AimFootPartnersAt(int targetRef, int excludeRef)
{
    if (!g_partnerAutoAimEnabled)
        return;
    if (!SafeActor(targetRef))
        return;
    for (auto* ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref))
            continue;
        if (IS_CHAR_IN_ANY_CAR(ped->ref))
            continue;
        if (excludeRef > 0 && ped->ref == excludeRef)
            continue;
        if (g_partnerAggressive && PartnerIsInCombat(ped->ref))
            continue;   // V220: quem esta atirando em quem atirou em mim nao pode ser mandado mirar de novo (cancelava o tiro)
        AIM_AT_ACTOR(ped->ref, targetRef, 3000);
    }
}

void Partners::StopAim()
{
    s_aimTargetRef = -1;
    s_aimUntilMs = 0;
    s_friskAim = false;
    s_friskPartnerRef = -1;
    s_vehicleStopAim = false;
}

void Partners::OnTargetStopped(int pedRef)
{
    if (!g_partnerAutoAimEnabled)
        return;
    if (!SafeActor(pedRef))
        return;
    auto* p = Peds::GetPed(pedRef);
    if (!p || !Peds::IsValid(p))
        return;
    if (p->flags.isFleeing)
        return;
    if (p->flags.isInconcious || ACTOR_DEAD(pedRef))
        return;

    s_aimTargetRef = pedRef;
    // Dentro do veiculo: mira continua (parceiro a pe) ate descer ou fugir
    if (p->IsInAnyCar())
    {
        s_vehicleStopAim = true;
        s_aimUntilMs = 0;
    }
    else
    {
        s_vehicleStopAim = false;
        s_aimUntilMs = 5000;
    }
    AimFootPartnersAt(pedRef, -1);
}

void Partners::OnFriskStarted(int partnerRef, int targetRef)
{
    if (!g_partnerAutoAimEnabled)
        return;
    if (!SafeActor(targetRef))
        return;
    s_aimTargetRef = targetRef;
    s_friskAim = true;
    s_friskPartnerRef = partnerRef;
    s_aimUntilMs = 0;
    AimFootPartnersAt(targetRef, partnerRef > 0 ? partnerRef : -1);
}

void Partners::OnFriskEnded()
{
    s_friskAim = false;
    s_friskPartnerRef = -1;
    // Se ainda tiver timer de parada, deixa; senao para
    if (s_aimUntilMs <= 0)
        StopAim();
}

// --- Postura militar dos parceiros (animacao IDLE_armed do ped.ifp, arma para baixo) --- NOVA (V83)
// Regras:
//  - Parceiro PARADO fica em IDLE_armed em loop, mesmo perto do jogador.
//  - Seguindo: so com o jogador a pe e parado (ao andar, o parceiro volta a seguir).
//  - Esperando (maozinha): a postura vale enquanto esperam, mesmo com o jogador andando ou longe.
//  - NAO vale: dentro/entrando no carro, a menos de 8 m da ultima viatura do jogador (so quem esta seguindo), mirando,
//    revistando, dirigindo, ou com outra acao assumindo o parceiro.
//  - Dono unico: enquanto o parceiro esta na postura, o "seguir" nao manda nada para ele.
//  - Nunca CLEAR_ACTOR_TASK em parceiro dentro do carro; a postura e sempre solta ainda com o parceiro a pe.
static std::map<int, CVector> s_postureLastPos;   // posicao do parceiro na ultima janela
static std::map<int, int> s_postureStillMs;       // ha quanto tempo o parceiro esta parado
static std::map<int, bool> s_postureOutOfGroup;   // a postura tirou este parceiro do grupo (precisa devolver)
static std::map<int, int> s_followCooldownMs; // evita reiniciar a tarefa toda hora (gagueira)
static std::set<int> s_holdStill;                 // V98: ficou parado de proposito (depois de revistar): nao volta a seguir ate mandar seguir
static std::map<int, int> s_combatTarget;         // V98: parceiro -> individuo hostil que ele esta combatendo (ate morrer)
static std::map<int, int> s_combatReissueMs;      // V98: ms desde o ultimo KILL_ACTOR reenviado
// V195: quem recebeu ordem de atirar no JOGADOR (ou em um parceiro): atirador -> ms restantes (renovado a cada KILL_ACTOR, ~2 s)
static std::map<int, int> s_attackersOfMe;
static bool PartnerRefIsPartner(int r)
{
    for (auto* p : g_allPartners) if (p && p->ref == r) return true;
    return false;
}
static void PartnersOnKillActor(int killer, int target)
{
    if (killer <= 0 || target <= 0 || killer == target) return;
    if (PartnerRefIsPartner(killer)) return;                       // ordem do proprio parceiro: ignora
    const int pl = GET_PLAYER_ACTOR(0);
    if (target != pl && !PartnerRefIsPartner(target)) return;      // so quem ataca o jogador / um parceiro
    if (killer == pl) return;
    s_attackersOfMe[killer] = 6000;
}
static const bool s_killHookInstalled = (g_killActorHook = &PartnersOnKillActor, true);
static bool PartnerIsInCombat(int r) { return s_combatTarget.count(r) > 0; }
static void ApplyWaitPose(int r);                 // definida mais abaixo
static std::map<int, int> s_postureSuspendMs;     // outra acao (revistar/algemar) assumiu o parceiro: sem postura ate zerar
static CVector s_posturePlayerLast;
static bool s_postureInit = false;
static int s_postureWinMs = 0;
static int s_posturePlayerStillMs = 0;
static std::map<int, bool> s_posturePlaying;      // o parceiro esta na postura (a postura e a dona dele)
static std::map<int, int> s_postureCheckMs;       // tempo desde a ultima conferencia da animacao

static int s_lastPlayerCarRef = -1;          // ultima viatura usada pelo jogador (atualizada em TrackPlayerCarAndBoard)
static std::map<int, int> s_exitSettleMs;    // V170: parceiro descendo da viatura: ninguem mexe nele ate terminar a animacao de sair

static bool IsInPosture(int r)
{
    auto it = s_posturePlaying.find(r);
    return it != s_posturePlaying.end() && it->second;
}

// hardStop = true: o parceiro esta a pe e livre, entao para a animacao em loop (CLEAR_ACTOR_TASK + hndshkfa_swt, que nao
// faz nada dentro do carro). hardStop = false: outro codigo (revista, mira, dirigir, entrar no carro) assume o parceiro
// e da a propria tarefa; so deixamos de ser donos dele.
static void PostureStop(Ped* ped, bool hardStop)
{
    if (!ped) return;
    int r = ped->ref;
    if (!IsInPosture(r)) return;
    s_posturePlaying[r] = false;
    if (hardStop && SafeActor(r) && !IS_CHAR_IN_ANY_CAR(r))
        ClearPedAnimations(r);
}

static void PostureStart(Ped* ped, bool waiting)
{
    int r = ped->ref;
    if (!waiting)
    {
        // No grupo, o jogo reaplica a tarefa de seguir/formacao por cima da animacao: sai do grupo enquanto faz a postura
        REMOVE_ACTOR_FROM_GROUP(r);
        s_postureOutOfGroup[r] = true;
    }
    CLEAR_ACTOR_TASK(r); // sempre a pe aqui (quem esta no carro nunca chega ate esta funcao)
    PERFORM_ANIMATION_AS_ACTOR(r, "IDLE_armed", "PED", 4.0f, 1, 0, 0, 0, -1);
    s_posturePlaying[r] = true;
    s_postureCheckMs[r] = 0;
}

static void UpdatePartnerPosture()
{
    if (g_allPartners.empty()) return;

    int dt = menuSZK ? g_deltaTime : 50;
    int playerActor = GET_PLAYER_ACTOR(0);
    bool playerOnFoot = playerActor > 0 && ACTOR_DEFINED(playerActor) && !IS_CHAR_IN_ANY_CAR(playerActor);
    CVector ppos = playerOnFoot ? GetPlayerPosition() : CVector(0, 0, 0);

    // Perto da ultima viatura do jogador (so para quem esta seguindo) a postura nao vale: o parceiro precisa estar livre
    // para embarcar quando o jogador entrar.
    bool playerNearCar = false;
    if (playerOnFoot && s_lastPlayerCarRef > 0 && CAR_DEFINED(s_lastPlayerCarRef))
    {
        CVector lastCarPosP = GetCarPositionWithOffset(s_lastPlayerCarRef, CVector(0, 0, 0));
        playerNearCar = distanceBetweenPoints(ppos, lastCarPosP) < 8.0f;
    }

    // janela de 300 ms para medir se o jogador / parceiro estao parados
    bool tick = false;
    s_postureWinMs += dt;
    if (s_postureWinMs >= 300)
    {
        tick = true;
        int win = s_postureWinMs;
        s_postureWinMs = 0;
        if (!s_postureInit) { s_posturePlayerLast = ppos; s_postureInit = true; }
        if (playerOnFoot && distanceBetweenPoints(ppos, s_posturePlayerLast) < 0.15f)
            s_posturePlayerStillMs += win;
        else
            s_posturePlayerStillMs = 0;
        s_posturePlayerLast = ppos;
    }

    for (auto* ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
        int r = ped->ref;

        // Dentro do carro: nunca postura e nunca limpa tarefa (o carro cuida do ped)
        if (ped->IsInAnyCar() || IS_CHAR_IN_ANY_CAR(r))
        {
            PostureStop(ped, false);
            if (s_postureSuspendMs[r] < 2000) s_postureSuspendMs[r] = 2000;
            s_postureOutOfGroup[r] = false;
            s_postureStillMs[r] = 0;
            continue;
        }

        if (tick)
        {
            CVector pp = ped->GetPosition();
            auto it = s_postureLastPos.find(r);
            // Parceiro no grupo se ajusta na formacao (anda de leve): limite < 0,35 m em 300 ms
            if (it != s_postureLastPos.end() && distanceBetweenPoints(pp, it->second) < 0.35f)
                s_postureStillMs[r] += 300;
            else
                s_postureStillMs[r] = 0;
            s_postureLastPos[r] = pp;
            if (s_postureSuspendMs[r] > 0) s_postureSuspendMs[r] -= 300;
        }

        bool waiting = g_partnersWaiting || s_holdStill.count(r) > 0;   // V98: parado de proposito conta como esperando
        bool playerCondition = waiting
            ? true
            : (playerOnFoot && s_posturePlayerStillMs >= 600
               && distanceBetweenPoints(ppos, ped->GetPosition()) < 5.5f && !playerNearCar);

        bool eligible = g_partnerIdleArmedEnabled
            && playerCondition
            && s_postureStillMs[r] >= 600
            && s_postureSuspendMs[r] <= 0
            && !IsDrivePartner(r)
            && s_aimTargetRef <= 0 && !s_friskAim
            && !s_combatTarget.count(r)
            && !ACTOR_DEAD(r) && !ped->flags.isInconcious;

        bool playing = IsInPosture(r);

        if (eligible && !playing && ped->GetCurrentAnim().empty())
        {
            PostureStart(ped, waiting);
        }
        else if (!eligible && playing)
        {
            // Se OUTRO codigo assumiu o parceiro (revista, mira, dirigindo), so deixa de ser dono dele.
            bool otherOwner = s_aimTargetRef > 0 || s_friskAim || IsDrivePartner(r) || s_postureSuspendMs[r] > 0;
            PostureStop(ped, !otherOwner);
            s_followCooldownMs[r] = 0;
        }

        // Mantem a animacao viva (o jogo pode derrubar): confere a cada ~0,9 s e reaplica SEM limpar tarefa
        if (tick && IsInPosture(r))
        {
            s_postureCheckMs[r] += 300;
            if (s_postureCheckMs[r] >= 900)
            {
                s_postureCheckMs[r] = 0;
                if (!ACTOR_PERFORMING_ANIMATION(r, "IDLE_armed"))
                    PERFORM_ANIMATION_AS_ACTOR(r, "IDLE_armed", "PED", 4.0f, 1, 0, 0, 0, -1);
            }
        }

        if (waiting)
        {
            // fora do grupo por escolha do jogador (mandou esperar): nao devolvemos nada
            s_postureOutOfGroup[r] = false;
        }
        else if (s_postureOutOfGroup[r] && !IsInPosture(r) && s_aimTargetRef <= 0 && !s_friskAim && !IsDrivePartner(r))
        {
            // A postura acabou (jogador andou, chegou perto da viatura...): devolve o parceiro ao grupo para ele voltar a seguir
            REMOVE_ACTOR_FROM_GROUP(r);
            PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);
            s_postureOutOfGroup[r] = false;
            s_followCooldownMs[r] = 0;
        }
    }
}

// --- Seguir rapido ---
// O grupo do jogo so reaplica a tarefa de seguir de tempos em tempos, entao o parceiro ficava parado ate o jogador parar.
// A cada 250 ms avalia; cada parceiro a pe e a mais de 3 m recebe TASK_FOLLOW_FOOTSTEPS no maximo 1 vez por segundo.
static int s_followAccumMs = 0;
static std::map<int, bool> s_followHeld;      // V82: seguir segurado para este parceiro (perto da viatura do jogador)

// --- Atribuir funcao (P2 / P3 / P4) ---
// P2 = passageiro da frente (banco 0), P3 = atras do motorista (banco 1), P4 = atras do passageiro da direita (banco 2).
// A funcao e dada na ordem de criacao dos parceiros e nao muda. Com a chave ligada, quando EU (motorista) entro no carro
// cada parceiro a pe vai para o seu banco, P2 primeiro. Sem custo por frame: so age na hora em que entro no carro.
static void AssignPartnerRole(int ref)
{
    // libera funcoes de parceiros que nao existem mais / morreram
    for (auto it = s_partnerRole.begin(); it != s_partnerRole.end();)
    {
        bool alive = false;
        for (auto* p : g_allPartners)
        {
            if (p && p->ref == it->first && Peds::IsValid(p) && SafeActor(p->ref) && !ACTOR_DEAD(p->ref)) { alive = true; break; }
        }
        if (!alive) it = s_partnerRole.erase(it); else ++it;
    }
    if (s_partnerRole.count(ref)) return;
    for (int role = 2; role <= 4; role++)
    {
        bool taken = false;
        for (auto& kv : s_partnerRole) if (kv.second == role) { taken = true; break; }
        if (!taken) { s_partnerRole[ref] = role; return; }
    }
    // 4o parceiro em diante: sem funcao (segue o comportamento normal do grupo)
}

// Depois de sentar, devolve ao grupo (assim desce junto quando o jogador desce). Se desistiu, devolve ao grupo normal.
static void RolePollSeated(int r, int elapsedMs)
{
    if (!SafeActor(r) || ACTOR_DEAD(r)) return;
    if (IS_CHAR_IN_ANY_CAR(r))
    {
        WAIT(600, [r]() {
            if (SafeActor(r) && !ACTOR_DEAD(r)) PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);
        });
        return;
    }
    int pl = GET_PLAYER_ACTOR(0);
    bool plInCar = pl > 0 && ACTOR_DEFINED(pl) && IS_CHAR_IN_ANY_CAR(pl);
    if (!plInCar || elapsedMs >= 16000)
    {
        CLEAR_ACTOR_TASK(r);
        PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);
        return;
    }
    WAIT(250, [r, elapsedMs]() { RolePollSeated(r, elapsedMs + 250); });
}

static void BoardPartnersByRole(int car, int player, std::set<int>& handled, bool fixWrongSeat = true)
{
    if (g_partnerNoAutoEnter) return;   // V138: entrada automatica desativada
    if (car <= 0 || !CAR_DEFINED(car)) return;
    // Vale quando EU estou dirigindo OU quando o parceiro-motorista (V134) esta no volante e eu sou o passageiro
    const int drvNow = GET_DRIVER_OF_CAR(car);
    const bool playerDrives = (drvNow == player);
    if (!playerDrives && !(drvNow > 0 && drvNow == s_patrolDriverRef)) return;
    // V170: o embarque (ordem de entrar, banco certo, corrida ate a porta) agora e feito SO pelo UpdatePartnerRideAlong. Antes 3 sistemas
    // (este, o grupo do jogo e o vigia) mandavam o mesmo parceiro para bancos diferentes: um roubava o banco do outro e o dono expulsava.
    // Aqui so tira do grupo (o grupo do jogo escolheria banco sozinho) e marca como tratado.
    {
        for (auto* ped : g_allPartners)
        {
            if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
            const int r0 = ped->ref;
            if (IsDrivePartner(r0) || ACTOR_DEAD(r0) || ped->flags.isInconcious) continue;
            if (s_postureSuspendMs[r0] > 0) continue;
            if (!s_partnerRole.count(r0)) continue;
            handled.insert(r0);
            if (!IS_CHAR_IN_ANY_CAR(r0))
            {
                s_roleDetached[r0] = false;
                REMOVE_ACTOR_FROM_GROUP(r0);
            }
        }
        return;
    }
    const int maxPass = CAR_MAX_PASSENGERS(car);
    std::set<int> usedSeats;               // V134: bancos ja reservados neste embarque (eu sou passageiro)
    std::map<int, int> seatOverride;       // V134: parceiro -> banco escolhido (quando o banco da funcao esta ocupado por mim)

    std::vector<std::pair<int, int>> list; // (funcao, ref)
    std::vector<int> mustExit;             // ja estao nesta viatura mas no banco errado
    for (auto* ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
        int r = ped->ref;
        if (IsDrivePartner(r) || ACTOR_DEAD(r) || ped->flags.isInconcious) continue;
        if (s_postureSuspendMs[r] > 0) continue;   // revista / RCP / etc. assumiram o parceiro
        auto it = s_partnerRole.find(r);
        if (it == s_partnerRole.end()) continue;
        int seat = it->second - 2;                 // P2->0, P3->1, P4->2
        if (playerDrives && (seat < 0 || seat >= maxPass)) continue; // veiculo sem esse banco: grupo normal

        // V86: so o opcode vale (ped->IsInAnyCar() ficava velho depois de descer e o parceiro nunca embarcava de novo)
        const bool inAnyCar = IS_CHAR_IN_ANY_CAR(r);
        if (!fixWrongSeat)
        {
            // modo automatico: so quem esta a pe, perto e ainda nao esta indo para o banco
            if (inAnyCar) continue;
            if (s_roleBoardUntil[r] > s_roleClock) continue;
            if (distanceBetweenPoints(ped->GetPosition(), GetCarPositionWithOffset(car, CVector(0, 0, 0))) > 40.0f) continue;
        }
        if (!playerDrives && inAnyCar) { handled.insert(r); continue; }   // V134: sou passageiro: quem ja esta sentado fica
        if (inAnyCar)
        {
            // V85: ja esta sentado. Se for nesta viatura e no banco certo, nada a fazer; se for em outro banco desta
            // viatura, desce e entra de novo no banco da funcao (o grupo do jogo escolheu o banco antes de mim).
            int cur = -1;
            for (int s2 = 0; s2 < maxPass && s2 < 8; s2++)
                if (GET_ACTOR_HANDLE_FROM_CAR_PASSENGER_SEAT(car, s2) == r) { cur = s2; break; }
            if (cur == seat) { handled.insert(r); continue; }
            if (cur < 0) continue;                 // outra viatura / banco do motorista: nao mexe
            mustExit.push_back(r);
        }
        if (!playerDrives)
        {
            // V134: sou passageiro (o parceiro dirige). Banco da funcao; se estiver ocupado (por mim), o primeiro banco livre
            auto freeSeat = [&](int sx) {
                return sx >= 0 && sx < maxPass && sx < 8 && CAR_PASSENGER_SEAT_FREE(car, sx) && !usedSeats.count(sx);
            };
            if (!freeSeat(seat))
            {
                int alt = -1;
                for (int s2 = 0; s2 < maxPass && s2 < 8; s2++)
                    if (freeSeat(s2)) { alt = s2; break; }
                if (alt < 0) continue;     // viatura lotada: grupo normal
                seat = alt;
            }
            usedSeats.insert(seat);
            seatOverride[r] = seat;
        }
        list.push_back({it->second, r});
    }
    if (list.empty()) return;
    std::sort(list.begin(), list.end());
    for (auto& pr : list)
    {
        s_roleBoardUntil[pr.second] = s_roleClock + 16000;
        fileLog->Log("Partners: embarque por funcao P" + std::to_string(pr.first) + " ref=" + std::to_string(pr.second) +
                     " banco=" + std::to_string(pr.first - 2));
    }

    for (int r : mustExit)
    {
        REMOVE_ACTOR_FROM_GROUP(r);   // senao o grupo manda ele sentar de novo no banco errado
        s_roleDetached[r] = false;
        EXIT_CAR_AS_ACTOR(r);
    }
    const int baseDelay = mustExit.empty() ? 0 : 1800; // espera quem desceu liberar o banco

    const int token = ++s_roleBoardToken;
    for (size_t i = 0; i < list.size(); i++)
    {
        const int role = list[i].first;
        const int r = list[i].second;
        const int seat = seatOverride.count(r) ? seatOverride[r] : role - 2;   // V134: banco alternativo quando eu sou passageiro
        handled.insert(r);
        s_roleDetached[r] = false;

        if (std::find(mustExit.begin(), mustExit.end(), r) == mustExit.end())
        {
            // solta do grupo agora (o grupo do jogo escolheria banco sozinho) e para a postura
            Ped* ped = Peds::GetPed(r);
            if (ped) PostureStop(ped, false);
            s_postureOutOfGroup[r] = false;
            s_postureStillMs[r] = 0;
            REMOVE_ACTOR_FROM_GROUP(r);
            CLEAR_ACTOR_TASK(r);
        }

        // P2 primeiro, P3 e P4 logo atras
        WAIT(baseDelay + (int)i * 600 + 1, [r, car, seat, token]() {
            if (token != s_roleBoardToken) return;
            if (!SafeActor(r) || ACTOR_DEAD(r)) return;
            if (IS_CHAR_IN_ANY_CAR(r))
            {
                RolePollSeated(r, 250);   // ja sentou (ou nao desceu): volta ao grupo para descer junto com o jogador
                return;
            }
            int pl = GET_PLAYER_ACTOR(0);
            bool plInCar = pl > 0 && ACTOR_DEFINED(pl) && IS_CHAR_IN_ANY_CAR(pl);
            if (!plInCar || !CAR_DEFINED(car) || !CAR_PASSENGER_SEAT_FREE(car, seat))
            {
                PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);   // nao deu: volta ao comportamento normal
                return;
            }
            ACTOR_ENTER_CAR_PASSENGER_SEAT(r, car, 15000, seat);
            WAIT(250, [r]() { RolePollSeated(r, 250); });
        });
    }
}

// V85: parceiro criado/recrutado com o jogador JA dirigindo: ele nao passa pela "entrada no carro", entao embarca aqui.
static void RoleBoardAfterSpawn()
{
    if (!g_partnerAssignRolesEnabled || g_partnersWaiting) return;
    WAIT(700, []() {
        if (!g_partnerAssignRolesEnabled || g_partnersWaiting) return;
        int pl = GET_PLAYER_ACTOR(0);
        if (pl <= 0 || !ACTOR_DEFINED(pl) || !IS_CHAR_IN_ANY_CAR(pl)) return;
        int car = ACTOR_USED_CAR(pl);
        if (car <= 0) return;
        std::set<int> handled;
        BoardPartnersByRole(car, pl, handled);
    });
}

// V86: embarque automatico por funcao. Com o jogador DIRIGINDO, parceiro a pe (que nao esta em modo esperar) vai para o
// banco da funcao dele, seja qual for o motivo de estar fora: mandou descer e chamou de volta, desceu e voltou, etc.
static int s_roleAutoAccumMs = 0;
static void RoleAutoBoardTick(int win)
{
    if ((!g_partnerAssignRolesEnabled && s_patrolDriverRef <= 0) || g_partnersWaiting) return;   // V134: tambem quando o parceiro dirige
    s_roleAutoAccumMs += win;
    if (s_roleAutoAccumMs < 500) return;
    s_roleAutoAccumMs = 0;
    int pl = GET_PLAYER_ACTOR(0);
    if (pl <= 0 || !ACTOR_DEFINED(pl) || !IS_CHAR_IN_ANY_CAR(pl)) return;
    int car = ACTOR_USED_CAR(pl);
    if (car <= 0) return;
    std::set<int> handled;
    BoardPartnersByRole(car, pl, handled, false);
}

// V82 (log 02:01:48-58): na 1a vez depois de criar os parceiros eles seguiam a pe (TASK_FOLLOW_FOOTSTEPS) e NAO embarcavam
// quando o jogador entrava no carro (so depois de clicar esperar + seguir). A "zona da viatura" nao pegou porque a viatura
// ainda era desconhecida (so era guardada com parceiros ja criados). Aqui: (1) guarda a viatura do jogador sempre;
// (2) no instante em que o jogador ENTRA no carro, parceiro a pe que ainda estava so seguindo (nao embarcando) volta ao
// grupo do jogo (CLEAR_ACTOR_TASK + PUT_ACTOR_IN_GROUP, o mesmo do esperar->seguir). Quem ja foi devolvido ao grupo perto
// da viatura (s_followHeld) nao e tocado.
static bool s_prevPlayerInCarBoard = false;

// V170: depois de mandar o parceiro descer, espera a animacao de sair terminar ANTES de devolver ao grupo / mandar seguir. Antes o seguir
// (hold perto da viatura) e o WAIT de 2,5 s faziam CLEAR_ACTOR_TASK no meio da animacao de sair e o parceiro ficava SENTADO NO AR.
static void PartnerExitSettle(int r, int elapsedMs)
{
    if (!SafeActor(r) || ACTOR_DEAD(r) || IsDrivePartner(r)) { s_exitSettleMs.erase(r); return; }
    const bool inCar = IS_CHAR_IN_ANY_CAR(r);
    const bool getting = ACTOR_PERFORMING_ANIMATION(r, "CAR_GETOUT_LHS") || ACTOR_PERFORMING_ANIMATION(r, "CAR_GETOUT_RHS");
    if ((inCar || getting) && elapsedMs < 8000)
    {
        WAIT(200, [r, elapsedMs]() { PartnerExitSettle(r, elapsedMs + 200); });
        return;
    }
    s_exitSettleMs.erase(r);
    if (inCar) return;   // nao conseguiu sair: nao mexe
    // ficou preso numa pose de sentado sem carro: solta
    if (ACTOR_PERFORMING_ANIMATION(r, "CAR_SIT_LHS") || ACTOR_PERFORMING_ANIMATION(r, "CAR_SIT_RHS") ||
        ACTOR_PERFORMING_ANIMATION(r, "CAR_SITP") || ACTOR_PERFORMING_ANIMATION(r, "CAR_SITPLO"))
    {
        CLEAR_ACTOR_TASK(r);
        ClearPedAnimations(r);
        fileLog->Log("Partners: parceiro ref=" + std::to_string(r) + " ficou na pose de sentado fora da viatura - solto");
    }
    const int pl = GET_PLAYER_ACTOR(0);
    if (pl > 0 && ACTOR_DEFINED(pl) && IS_CHAR_IN_ANY_CAR(pl)) return;   // entrei de novo: o embarque cuida dele
    PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);
}

static void TrackPlayerCarAndBoard()
{
    int pl = GET_PLAYER_ACTOR(0);
    if (pl <= 0 || !ACTOR_DEFINED(pl)) return;
    bool now = IS_CHAR_IN_ANY_CAR(pl);
    if (now)
    {
        int c = ACTOR_USED_CAR(pl);
        if (c > 0) s_lastPlayerCarRef = c;
    }
    bool rising = now && !s_prevPlayerInCarBoard;
    const bool falling = !now && s_prevPlayerInCarBoard;
    s_prevPlayerInCarBoard = now;

    // V138: desci da viatura: quem esta dentro dela e NAO e o motorista desce junto comigo e volta ao grupo.
    // V166: antes so reagia quando eu ja estava totalmente fora (IS_CHAR_IN_ANY_CAR falso), entao eles ficavam ~2 s sentados. Agora reage
    // no INICIO da animacao de eu sair (CAR_GETOUT_LHS/RHS), conferida a cada 100 ms; o "falling" continua como garantia.
    static int s_exitPollMs = 0;
    static bool s_exitDone = false;
    bool exitStart = false;
    if (now)
    {
        s_exitPollMs += menuSZK ? g_deltaTime : 50;
        if (s_exitPollMs >= 100)
        {
            s_exitPollMs = 0;
            exitStart = ACTOR_PERFORMING_ANIMATION(pl, "CAR_GETOUT_LHS") || ACTOR_PERFORMING_ANIMATION(pl, "CAR_GETOUT_RHS");
        }
    }
    else s_exitPollMs = 0;
    if (rising) s_exitDone = false;
    if ((falling || exitStart) && !s_exitDone && !g_partnersWaiting && s_lastPlayerCarRef > 0 && CAR_DEFINED(s_lastPlayerCarRef))
    {
        s_exitDone = true;
        const int lastCar = s_lastPlayerCarRef;
        for (auto* ped : g_allPartners)
        {
            if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
            const int r = ped->ref;
            if (IsDrivePartner(r) || ACTOR_DEAD(r) || ped->flags.isInconcious) continue;
            if (!IS_CHAR_IN_ANY_CAR(r) || ACTOR_USED_CAR(r) != lastCar) continue;
            REMOVE_ACTOR_FROM_GROUP(r);
            EXIT_CAR_AS_ACTOR(r);
            s_exitSettleMs[r] = 1;
            fileLog->Log("Partners: parceiro ref=" + std::to_string(r) + " descendo junto comigo");
            WAIT(600, [r]() { PartnerExitSettle(r, 600); });
        }
    }

    if (rising && g_partnerNoAutoEnter)
    {
        // V138: entrada automatica desativada: tira do grupo e cancela a tarefa de entrar de quem esta a pe
        for (auto* ped : g_allPartners)
        {
            if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
            const int r = ped->ref;
            if (IsDrivePartner(r) || ACTOR_DEAD(r) || IS_CHAR_IN_ANY_CAR(r)) continue;
            REMOVE_ACTOR_FROM_GROUP(r);
            CLEAR_ACTOR_TASK(r);
        }
        return;
    }
    if (!rising || g_partnersWaiting) return;

    // Atribuir funcao ligado: quem tem funcao vai para o seu banco (P2/P3/P4); os demais seguem o fluxo normal abaixo
    std::set<int> roleHandled;
    if (g_partnerAssignRolesEnabled || s_patrolDriverRef > 0)
        BoardPartnersByRole(ACTOR_USED_CAR(pl), pl, roleHandled);

    for (auto* ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
        int r = ped->ref;
        if (roleHandled.count(r)) continue;
        if (IsDrivePartner(r) || ped->IsInAnyCar() || IS_CHAR_IN_ANY_CAR(r) || ACTOR_DEAD(r) || ped->flags.isInconcious) continue;
        if (s_postureSuspendMs[r] > 0) continue;
        {
            // V170: eu dirigindo (ou motorista parceiro): o UpdatePartnerRideAlong leva cada um ao SEU banco. Fora do grupo, o grupo do jogo
            // escolheria banco sozinho e um parceiro roubaria o banco do outro.
            const int carR = ACTOR_USED_CAR(pl);
            const int drvR = (carR > 0) ? GET_DRIVER_OF_CAR(carR) : -1;
            if (drvR == pl || (drvR > 0 && Partners::IsPartner(drvR)))
            {
                PostureStop(ped, false);
                s_postureOutOfGroup[r] = false;
                s_postureStillMs[r] = 0;
                s_roleDetached[r] = false;
                REMOVE_ACTOR_FROM_GROUP(r);
                CLEAR_ACTOR_TASK(r);
                continue;
            }
        }
        if (s_followHeld[r] && !s_roleDetached[r]) continue;
        PostureStop(ped, false);
        s_postureOutOfGroup[r] = false;
        s_postureStillMs[r] = 0;
        s_roleDetached[r] = false;
        CLEAR_ACTOR_TASK(r);
        PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);
    }
}

static void UpdatePartnerFollow()
{
    TrackPlayerCarAndBoard();
    if (g_allPartners.empty() || g_partnersWaiting) return;

    int dt = menuSZK ? g_deltaTime : 50;
    s_followAccumMs += dt;
    // Mais responsivo que o 45 (que so usava o grupo e demorava): avalia a cada 100 ms
    if (s_followAccumMs < 100) return;
    int win = s_followAccumMs;
    s_followAccumMs = 0;
    s_roleClock += win;

    int playerActor = GET_PLAYER_ACTOR(0);
    if (playerActor <= 0 || !ACTOR_DEFINED(playerActor)) return;
    if (IS_CHAR_IN_ANY_CAR(playerActor))
    {
        if (g_partnerNoAutoEnter)
        {
            // V138: com eu no carro, parceiro a pe fica fora do grupo (o grupo faria ele entrar sozinho)
            static int s_noEnterAcc = 0;
            s_noEnterAcc += win;
            if (s_noEnterAcc >= 500)
            {
                s_noEnterAcc = 0;
                for (auto* ped : g_allPartners)
                {
                    if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
                    const int r = ped->ref;
                    if (IsDrivePartner(r) || ACTOR_DEAD(r) || IS_CHAR_IN_ANY_CAR(r)) continue;
                    REMOVE_ACTOR_FROM_GROUP(r);
                }
            }
        }
        RoleAutoBoardTick(win);
        // V82: guarda a ultima viatura do jogador (para nao mandar seguir quem esta saindo/entrando nela)
        int c = ACTOR_USED_CAR(playerActor);
        if (c > 0) s_lastPlayerCarRef = c;
        return;
    }
    if (s_aimTargetRef > 0 || s_friskAim) return;
    CVector ppos = GetPlayerPosition();

    // V82: jogador a pe perto da ultima viatura = esta saindo/entrando (IS_CHAR_IN_ANY_CAR do jogador ainda e false
    // na animacao de entrar). Nessa janela o seguir NAO pode mandar PUT_ACTOR_IN_GROUP/TASK_FOLLOW_FOOTSTEPS para os
    // parceiros que estao perto da viatura: isso corta a tarefa de entrar/sair do grupo do jogo e o ped acaba em pe no carro.
    bool playerNearLastCar = false;
    CVector lastCarPos(0, 0, 0);
    if (s_lastPlayerCarRef > 0)
    {
        if (CAR_DEFINED(s_lastPlayerCarRef))
        {
            lastCarPos = GetCarPositionWithOffset(s_lastPlayerCarRef, CVector(0, 0, 0));
            playerNearLastCar = distanceBetweenPoints(ppos, lastCarPos) < 4.5f;
        }
        else
            s_lastPlayerCarRef = -1;
    }

    for (auto* ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
        int r = ped->ref;

        auto& cd = s_followCooldownMs[r];
        if (cd > 0) cd -= win;

        if (IsDrivePartner(r)) continue;
        if (s_exitSettleMs.count(r)) continue;   // V170: descendo da viatura: ninguem mexe ate acabar a animacao
        if (ped->IsInAnyCar() || IS_CHAR_IN_ANY_CAR(r) || ACTOR_DEAD(r) || ped->flags.isInconcious) continue;
        if (s_holdStill.count(r)) continue;     // V98: depois da revista fica parado, nao volta a seguir
        if (s_combatTarget.count(r)) continue;  // V98: combatendo: o seguir nao mexe

        {
            bool hold = !g_partnerNoAutoEnter && playerNearLastCar && distanceBetweenPoints(ped->GetPosition(), lastCarPos) < 7.0f;
            bool& wasHeld = s_followHeld[r];
            if (hold != wasHeld)
            {
                wasHeld = hold;
                if (hold && s_postureSuspendMs[r] <= 0)
                {
                    // V82 (log 21:49:30-46): parceiro seguindo a pe (TASK_FOLLOW_FOOTSTEPS) NAO embarca quando o jogador entra no
                    // carro; so embarcava depois de clicar esperar + seguir (CLEAR_ACTOR_TASK + PUT_ACTOR_IN_GROUP). Faz isso
                    // sozinho, ainda a pe e ANTES de o jogador entrar (nunca em quem ja esta embarcando): devolve o parceiro ao grupo
                    // do jogo, que embarca todo mundo.
                    PostureStop(ped, false);
                    s_postureOutOfGroup[r] = false;
                    s_postureStillMs[r] = 0;
                    CLEAR_ACTOR_TASK(r);
                    // V85: com "Atribuir funcao" ligado, quem tem funcao (P2/P3/P4) NAO volta ao grupo agora: o grupo do jogo
                    // escolhia o banco sozinho antes de eu mandar o banco certo. Ele espera e embarca por funcao quando o
                    // jogador entra (BoardPartnersByRole); se nao der (banco inexistente / nao sou o motorista) volta ao grupo.
                    if (g_partnerAssignRolesEnabled && s_partnerRole.count(r))
                    {
                        REMOVE_ACTOR_FROM_GROUP(r);
                        s_roleDetached[r] = true;
                    }
                    else
                        PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);
                }
                else if (!hold && s_roleDetached[r])
                {
                    // jogador se afastou da viatura sem entrar: devolve ao grupo
                    s_roleDetached[r] = false;
                    PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);
                }
            }
            if (hold) continue;
        }
        if (s_postureSuspendMs[r] > 0) continue; // revista / RCP / etc.

        // Postura militar: enquanto o parceiro esta na postura, a postura e a dona dele (o seguir nao manda nada)
        if (IsInPosture(r)) continue;
        // Outras animacoes "de trabalho" (revista etc.): nao sobrescreve
        if (!ped->GetCurrentAnim().empty()) continue;

        if (s_postureOutOfGroup[r])
        {
            // postura acabou, devolve
            PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);
            s_postureOutOfGroup[r] = false;
        }

        if (cd > 0) continue;
        float dist = (float)distanceBetweenPoints(ppos, ped->GetPosition());
        // Reenvia cedo (1.5 m) — no 45 o grupo demorava; aqui força TASK_FOLLOW
        if (dist > 1.5f)
        {
            PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);
            TASK_FOLLOW_FOOTSTEPS(r, playerActor);
            cd = 400; // reenvia a cada 0.4 s (antes 1.0 s)
        }
        else if (dist > 0.8f)
        {
            PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);
            TASK_FOLLOW_FOOTSTEPS(r, playerActor);
            cd = 700;
        }
    }
}

// --- V98: combate ---
// Quando um individuo hostil (atirando em policial/no jogador) esta por perto, os parceiros a pe atiram NELE e so param
// depois que ele estiver morto/inconsciente/rendido/algemado. O KILL_ACTOR e reenviado a cada 2 s (um unico se perde).
static void EndPartnerCombat(int r)
{
    s_combatTarget.erase(r);
    s_combatReissueMs.erase(r);
    if (!SafeActor(r) || ACTOR_DEAD(r) || IS_CHAR_IN_ANY_CAR(r)) return;
    CLEAR_ACTOR_TASK(r);
    s_postureLastPos[r] = CVector(0, 0, 0);
    s_postureStillMs[r] = 0;
    if (g_partnersWaiting || s_holdStill.count(r))
    {
        // estava esperando / parado de proposito: volta a ficar parado (sem mexer no "esperando" geral)
        const bool wasWaiting = g_partnersWaiting;
        ApplyWaitPose(r);
        g_partnersWaiting = wasWaiting;
    }
    else
    {
        PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);
        s_followCooldownMs[r] = 0;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// V230: PARCEIRO AGRESSIVO > "On task"
// Vigia a vida e o colete do JOGADOR e de cada PARCEIRO (a cada 500 ms, so le 4 floats/ponteiros). Se a vida OU o colete cair pelo menos
// 1.1% (da vida maxima / de 100 de colete) desde a ultima leitura, pega quem causou o dano (CPed::m_pLastEntityDamage: ped = tiro/soco,
// veiculo = atropelamento/batida -> o motorista) e passa a ser ALVO: todos os parceiros a pe recebem KILL_ACTOR nele (reenviado a cada 2 s
// pelo combate normal) e so param quando ele morrer / ficar inconsciente / se render / for algemado.
// Dano so no carro nao muda vida/colete de ninguem => ignorado. Dano da propria viatura, de parceiro, do jogador ou de queda/fogo (sem
// responsavel) e ignorado. Se o jogo nao informar o responsavel, usa quem recebeu ordem de atirar no jogador (s_attackersOfMe).
// ---------------------------------------------------------------------------------------------------------------------
static std::map<int, int> s_taskTargets;      // alvo fixo da task (valor sem uso desde a V239; o alvo nao expira por tempo)
// V240: quem atirou / agrediu a equipe ha pouco: atirador -> ms desde a ultima vez (some depois de 4 s). Usado para o parceiro trocar
// para QUEM ESTA ATIRANDO nele em vez de ficar preso num alvo que nao alcanca.
static std::map<int, int> s_attackerHitMs;
static bool IsActiveAttacker(int ref)
{
    auto a = s_attackersOfMe.find(ref);
    if (a != s_attackersOfMe.end() && a->second >= 4000) return true;   // recebeu ordem de atirar na equipe nos ultimos ~2 s
    return s_attackerHitMs.count(ref) > 0;                               // causou dano / foi flagrado atacando nos ultimos 4 s
}
struct TaskDmgSample { float health; float armour; unsigned int lastTime; };
static std::map<int, TaskDmgSample> s_taskDmgSamples;   // vitima (jogador / parceiro) -> ultima leitura
static const float kTaskDmgPercent = 1.1f;    // dano minimo (%) para acionar a task
static const float kTaskMaxDist = 150.0f;     // alvo mais longe que isso do jogador nao e perseguido
// V239: removido o tempo limite (kTaskTimeoutMs, 30 s). O alvo agora FICA ate morrer / ficar inconsciente / se render / ser algemado /
// ficar longe demais (> kTaskMaxDist do jogador). Antes ele expirava sem novo dano e os parceiros paravam de atirar com o bandido vivo.

static bool ReadPedVitals(void* ptr, float& hp, float& maxHp, float& armour, uintptr_t& lastEnt, unsigned int& lastTime)
{
    if (!ptr) return false;
#if defined(__LP64__) || defined(__aarch64__)
    // libGTASA_64_imodisa.h: CPed::m_nHealth +0x6AC, m_nMaxHealth +0x6B0, m_nArmour +0x6B4, pLastDamageEntity +0x940, LastDamagedTime +0x948
    const char* b = (const char*)ptr;
    uintptr_t le = 0;
    unsigned int lt = 0;
    if (!SZK_SafeRead(b + 0x6AC, &hp, sizeof(hp))) return false;
    if (!SZK_SafeRead(b + 0x6B0, &maxHp, sizeof(maxHp))) return false;
    if (!SZK_SafeRead(b + 0x6B4, &armour, sizeof(armour))) return false;
    if (!SZK_SafeRead(b + 0x940, &le, sizeof(le))) return false;
    if (!SZK_SafeRead(b + 0x948, &lt, sizeof(lt))) return false;
    lastEnt = le;
    lastTime = lt;
#else
    // 32 bits: CPed e uma classe vazia em include/simpleGta.h, entao le por offset (layout do aml-psdk Ped.h / SA 32 bits)
    // m_fHealth +0x540, m_fMaxHealth +0x544, m_fArmour +0x548, pLastEntityDamage +0x764, LastDamagedTime +0x76C
    const char* b = (const char*)ptr;
    uintptr_t le = 0;
    unsigned int lt = 0;
    if (!SZK_SafeRead(b + 0x540, &hp, sizeof(hp))) return false;
    if (!SZK_SafeRead(b + 0x544, &maxHp, sizeof(maxHp))) return false;
    if (!SZK_SafeRead(b + 0x548, &armour, sizeof(armour))) return false;
    if (!SZK_SafeRead(b + 0x764, &le, sizeof(le))) return false;
    if (!SZK_SafeRead(b + 0x76C, &lt, sizeof(lt))) return false;
    lastEnt = le;
    lastTime = lt;
#endif
    // check de seguranca: valores absurdos = ponteiro/offset errado, nao usa
    if (!(hp > -10000.0f && hp < 100000.0f)) return false;
    if (!(armour > -10000.0f && armour < 100000.0f)) return false;
    if (!(maxHp > -10000.0f && maxHp < 100000.0f)) return false;
    return true;
}

// Ponteiro da entidade que causou o dano -> ref do PED responsavel. Devolve -1 se nao achou (nem ped nem veiculo registrado).
// excluded = true quando achou, mas o responsavel nao conta (viatura sem motorista, etc.)
// V233: ponteiro de CPed -> handle, para QUALQUER ped do jogo (nao so os registrados pelo mod). Pool de peds 64 bits:
// m_aStorage +0x0, m_aFlags +0x8, m_nSize +0x10; slot = sizeof(CCopPed) = 0x9C8; handle = (indice << 8) | flags.
static int PedRefFromWorldPtr(uintptr_t ent)
{
#if defined(__LP64__) || defined(__aarch64__)
    if (!ent || !g_ppPedPool || !*g_ppPedPool) return -1;
    uintptr_t storage = 0, flagsArr = 0;
    int size = 0;
    const char* pool = (const char*)(*g_ppPedPool);
    if (!SZK_SafeRead(pool + 0x0, &storage, sizeof(storage)) || !storage) return -1;
    if (!SZK_SafeRead(pool + 0x8, &flagsArr, sizeof(flagsArr)) || !flagsArr) return -1;
    if (!SZK_SafeRead(pool + 0x10, &size, sizeof(size)) || size <= 0 || size > 100000) return -1;
    const uintptr_t kSlot = 0x9C8;
    if (ent < storage) return -1;
    const uintptr_t diff = ent - storage;
    if (diff % kSlot != 0) return -1;
    const uintptr_t idx = diff / kSlot;
    if (idx >= (uintptr_t)size) return -1;
    unsigned char fl = 0;
    if (!SZK_SafeRead((const char*)flagsArr + idx, &fl, 1)) return -1;
    if (fl & 0x80) return -1;   // slot livre
    const int ref = (int)((idx << 8) | fl);
    return ACTOR_DEFINED(ref) ? ref : -1;
#else
    (void)ent;
    return -1;
#endif
}

static int ResolveDamagerPed(uintptr_t ent, bool& found)
{
    found = false;
    if (!ent) return -1;
    {
        // V233: ped comum do jogo (pedestre que bate / atira no jogador) tambem conta; antes so os registrados pelo mod
        const int wref = PedRefFromWorldPtr(ent);
        if (wref > 0) { found = true; return wref; }
    }
    for (auto& kv : Peds::GetPedsMap())
    {
        Ped* p = kv.second;
        if (!p || !Peds::IsValid(p)) continue;
        if ((uintptr_t)p->ptr != ent) continue;
        found = true;
        return kv.first;
    }
    for (auto& kv : Vehicles::GetVehiclesMap())
    {
        Vehicle* v = kv.second;
        if (!v || !Vehicles::IsValid(v)) continue;
        if ((uintptr_t)v->ptr != ent) continue;
        found = true;
        if (kv.first <= 0 || !CAR_DEFINED(kv.first)) return -1;
        const int drv = GET_DRIVER_OF_CAR(kv.first);
        return (drv > 0 && ACTOR_DEFINED(drv)) ? drv : -1;
    }
    return -1;
}

// Pode virar alvo da task? (vivo, nao e o jogador / parceiro, nao esta rendido / inconsciente / algemado)
static bool TaskTargetValid(int ref, int playerRef)
{
    if (ref <= 0 || !SafeActor(ref) || ACTOR_DEAD(ref)) return false;
    if (ref == playerRef) return false;
    if (PartnerRefIsPartner(ref)) return false;
    Ped* c = Peds::GetPed(ref);
    if (c)
    {
        if (!Peds::IsValid(c)) return false;
        if (c->flags.hasSurrended || c->flags.isInconcious || c->flags.isHandcuffed) return false;
        if (c->IsDeadOrInconcious()) return false;
    }
    return true;
}

// V239: quanto o ped 'ref' esta olhando na direcao de 'target' (1 = de frente, 0 = de lado, -1 = de costas). Heading 0 = +Y, anti-horario.
static float PedFacingDot(int ref, const CVector& sp, const CVector& target)
{
    const float dx = target.x - sp.x, dy = target.y - sp.y;
    const float dist = sqrtf(dx * dx + dy * dy);
    if (dist < 0.3f) return 1.0f;
    const float hdg = GET_CHAR_HEADING(ref) * 3.14159265f / 180.0f;
    return (-sinf(hdg) * dx + cosf(hdg) * dy) / dist;
}

static void TaskWatchReset()
{
    s_taskTargets.clear();
    s_attackerHitMs.clear();
    s_taskDmgSamples.clear();
}

static void UpdateTaskDamageWatch(int win)
{
    const int pl = GET_PLAYER_ACTOR(0);
    if (pl <= 0 || !ACTOR_DEFINED(pl)) return;
    const CVector plPos = GetPedPosition(pl);

    // 1) limpa alvos que nao valem mais (morreu, rendeu, algemado, longe demais). V239: nao expira mais por tempo
    for (auto it = s_taskTargets.begin(); it != s_taskTargets.end();)
    {
        // V239: sem tempo limite. So sai quando deixa de valer (morreu / inconsciente / rendeu / algemado) ou fica longe demais.
        const int tgt = it->first;
        const char* why = nullptr;
        if (!TaskTargetValid(tgt, pl)) why = "morreu / rendeu / algemado / sumiu";
        else if ((float)distanceBetweenPoints(plPos, GetPedPosition(tgt)) > kTaskMaxDist) why = "longe demais do jogador";
        if (why)
        {
            fileLog->Log("Partners: ALVO FIXO removido alvo=" + std::to_string(tgt) + " motivo=" + why);
            it = s_taskTargets.erase(it);
        }
        else ++it;
    }

    // 2) vitimas: jogador + parceiros vivos
    struct Victim { int ref; void* ptr; };
    std::vector<Victim> victims;
    if (menuSZK)
        victims.push_back({ pl, GetPedFromRef(pl) });
    for (auto* pp : g_allPartners)
    {
        if (!pp || !Peds::IsValid(pp) || !SafeActor(pp->ref) || ACTOR_DEAD(pp->ref)) continue;
        victims.push_back({ pp->ref, pp->ptr });
    }

    std::set<int> seen;
    for (auto& v : victims)
    {
        seen.insert(v.ref);
        float hp = 0, maxHp = 0, arm = 0;
        uintptr_t lastEnt = 0;
        unsigned int lastTime = 0;
        if (!ReadPedVitals(v.ptr, hp, maxHp, arm, lastEnt, lastTime))
        {
            // V231: leitura por offset falhou (ponteiro/offset diferente nessa versao do jogo): usa o opcode GET_CHAR_HEALTH.
            // Sem colete e sem o "ultimo agressor" -> o agressor sai dos planos B abaixo.
            if (!SafeActor(v.ref)) continue;
            hp = (float)ACTOR_HEALTH(v.ref);
            maxHp = 100.0f;
            arm = 0.0f;
            lastEnt = 0;
            lastTime = 0;
        }

        auto sit = s_taskDmgSamples.find(v.ref);
        if (sit == s_taskDmgSamples.end())
        {
            s_taskDmgSamples[v.ref] = { hp, arm, lastTime };   // primeira leitura: so guarda
            continue;
        }
        TaskDmgSample prev = sit->second;
        sit->second = { hp, arm, lastTime };                   // sempre atualiza (curar tambem sobe a referencia)

        const float scale = (maxHp > 1.0f) ? maxHp : 100.0f;
        const float lostHp = prev.health - hp;
        const float lostArm = prev.armour - arm;
        const bool hit = (lostHp >= scale * kTaskDmgPercent / 100.0f) || (lostArm >= 100.0f * kTaskDmgPercent / 100.0f);
        if (!hit) continue;
        if (ACTOR_DEAD(pl)) continue;

        // quem causou o dano
        int attacker = -1;
        bool found = false;
        const bool fresh = (lastTime != prev.lastTime) || (lastTime == 0);   // o jogo registrou um dano novo desde a ultima leitura
        if (lastEnt && fresh)
            attacker = ResolveDamagerPed(lastEnt, found);
        if (!found)
        {
            // V231: plano B 1: atirador que recebeu ordem de atirar no jogador/parceiro (mais perto da vitima)
            attacker = -1;
            float bestD = 1.0e9f;
            const CVector vp = GetPedPosition(v.ref);
            for (auto& kv : s_attackersOfMe)
            {
                if (!TaskTargetValid(kv.first, pl)) continue;
                const float d = (float)distanceBetweenPoints(vp, GetPedPosition(kv.first));
                if (d < bestD) { bestD = d; attacker = kv.first; }
            }
            // plano B 2: criminoso hostil (mata policial) mais perto da vitima (ate 40 m)
            if (attacker <= 0)
            {
                if (auto* crims = Criminals::GetCriminals())
                    for (auto* c : *crims)
                    {
                        if (!c || !Peds::IsValid(c) || !c->flags.willKillCops) continue;
                        if (!TaskTargetValid(c->ref, pl)) continue;
                        const float d = (float)distanceBetweenPoints(vp, GetPedPosition(c->ref));
                        if (d < 40.0f && d < bestD) { bestD = d; attacker = c->ref; }
                    }
            }
            // plano B 3: soco / pancada (corpo a corpo): qualquer ped (nao parceiro) colado na vitima (ate 3 m)
            // V233: so quando o jogo registrou uma entidade causadora (ou a leitura por offset falhou). Dano sem causador
            // (queda, fogo) NAO pode virar ataque a um pedestre inocente que so estava perto.
            // V235: o jogo nem sempre preenche o causador (soco / tiro de ped comum). Agora tambem vale: ped colado (ate 2,5 m) na vitima
            // ou, se nao houver, o ped ARMADO (arma de fogo na mao) mais perto, ate 60 m, que nao seja parceiro.
            if (attacker <= 0)
            {
                const float meleeR = (lastEnt != 0 || lastTime == 0) ? 3.0f : 2.5f;
                for (auto& kv : Peds::GetPedsMap())
                {
                    Ped* c = kv.second;
                    if (!c || !Peds::IsValid(c)) continue;
                    if (!TaskTargetValid(kv.first, pl)) continue;
                    const float d = (float)distanceBetweenPoints(vp, GetPedPosition(kv.first));
                    if (d < meleeR && d < bestD) { bestD = d; attacker = kv.first; }
                }
                if (attacker <= 0)
                {
                    bestD = 1.0e9f;
                    for (auto& kv : Peds::GetPedsMap())
                    {
                        Ped* c = kv.second;
                        if (!c || !Peds::IsValid(c)) continue;
                        if (!TaskTargetValid(kv.first, pl)) continue;
                        const float d = (float)distanceBetweenPoints(vp, GetPedPosition(kv.first));
                        if (d >= 60.0f || d >= bestD) continue;
                        const int wpn = GET_CURRENT_CHAR_WEAPON(kv.first);
                        if (!(wpn >= 22 && wpn <= 38)) continue;
                        // V239: armado so conta se estiver VIRADO para a vitima (armado andando na rua nao e ameaca)
                        if (PedFacingDot(kv.first, GetPedPosition(kv.first), vp) < 0.5f) continue;
                        bestD = d; attacker = kv.first;
                    }
                }
            }
        }
        if (attacker == v.ref) continue;                         // dano em si mesmo (queda etc.)
        if (!TaskTargetValid(attacker, pl)) continue;            // jogador, parceiro, morto, rendido...
        if ((float)distanceBetweenPoints(plPos, GetPedPosition(attacker)) > kTaskMaxDist) continue;

        s_taskTargets[attacker] = 0;                             // novo alvo fixo (fica ate morrer / render / longe demais)
        s_attackerHitMs[attacker] = 0;                           // V240: esta atirando / batendo na equipe agora
        fileLog->Log("Partners: ON TASK alvo=" + std::to_string(attacker) + " vitima=" + std::to_string(v.ref) +
                     " perdeuVida=" + std::to_string(lostHp) + " perdeuColete=" + std::to_string(lostArm));
    }

    // vitimas que sumiram (parceiro removido): esquece a leitura
    for (auto it = s_taskDmgSamples.begin(); it != s_taskDmgSamples.end();)
    {
        if (!seen.count(it->first)) it = s_taskDmgSamples.erase(it); else ++it;
    }
}


// ---------------------------------------------------------------------------------------------------------------------
// V236 / V239: VIGIA DE AGRESSOR (reacao NA HORA, sem esperar o jogador perder vida)
// A cada 250 ms varre os pedestres do MUNDO perto do jogador e marca como ALVO FIXO (s_taskTargets) quem:
//   - esta com arma de fogo na mao (id 22..38), TOCANDO a animacao de tiro, de frente para o jogador/um parceiro (ate 60 m); ou
//   - esta socando / chutando (animacoes FIGHT*) colado (ate 3,5 m) no jogador/parceiro, de frente para ele.
// Quem so esta ARMADO (andando, parado, sem atirar) NAO e alvo.
// V239 (correcao): a V236 pulava todo ped que `Peds::GetPed()` conhecia, achando que "registrado" era so ped do mod. Mas o mod
// registra TODOS os pedestres do jogo (menuSZK->onPedAdded), entao a varredura ignorava todo mundo e nunca marcava ninguem
// (0 linhas "AGRESSOR" no log). Agora ela so exclui o jogador, os parceiros e as forcas amigas (policia, SWAT, FBI, exercito,
// socorro, bombeiro). Nao ha mais tempo limite: o alvo fica ate morrer / render / ser algemado / ficar longe demais.
// ---------------------------------------------------------------------------------------------------------------------
// V239: modelos de forcas amigas: nunca viram alvo da varredura (265-267 Tenpenny/Pulaski/Hern, 274-276 socorro, 277-279 bombeiro,
// 280-284 policia, 285 SWAT, 286 FBI, 287 exercito, 288 xerife do deserto)
static bool IsFriendlyForceModel(int model)
{
    return (model >= 265 && model <= 267) || (model >= 274 && model <= 288);
}

static bool EnumWorldPedRefs(std::vector<int>& out)
{
    // V237: agora funciona em 32 E 64 bits. CPool: 64 bits = storage +0x0, flags +0x8, size +0x10; 32 bits = storage +0x0, flags +0x4, size +0x8.
    // O handle e (indice << 8) | flags, igual nas duas versoes (nao precisa do tamanho do slot).
    if (!g_ppPedPool || !*g_ppPedPool) return false;
    uintptr_t storage = 0, flagsArr = 0;
    int size = 0;
    const char* pool = (const char*)(*g_ppPedPool);
#if defined(__LP64__) || defined(__aarch64__)
    const size_t offFlags = 0x8, offSize = 0x10;
#else
    const size_t offFlags = 0x4, offSize = 0x8;
#endif
    if (!SZK_SafeRead(pool + 0x0, &storage, sizeof(storage)) || !storage) return false;
    if (!SZK_SafeRead(pool + offFlags, &flagsArr, sizeof(flagsArr)) || !flagsArr) return false;
    if (!SZK_SafeRead(pool + offSize, &size, sizeof(size)) || size <= 0 || size > 100000) return false;
    // V238: le os flags em blocos de 64 bytes (SZK_SafeRead aceita ate 64) em vez de 1 byte por chamada
    for (int base = 0; base < size; base += 64)
    {
        unsigned char buf[64];
        const int n = (size - base < 64) ? (size - base) : 64;
        if (!SZK_SafeRead((const char*)flagsArr + base, buf, (size_t)n)) break;
        for (int i = 0; i < n; i++)
        {
            const unsigned char fl = buf[i];
            if (fl & 0x80) continue;   // slot livre
            out.push_back((int)(((unsigned int)(base + i) << 8) | fl));
        }
    }
    return true;
}

static bool PedIsPlayingAnyAnim(int ref, const char* const* names, int n)
{
    for (int i = 0; i < n; i++)
        if (ACTOR_PERFORMING_ANIMATION(ref, names[i])) return true;
    return false;
}

static void UpdateAggressorScan(int win)
{
    static int s_scanAcc = 0;
    static int s_cNear = 0, s_cArmed = 0, s_cAimed = 0, s_cAttack = 0, s_cFriendly = 0;   // V239: contadores do diagnostico (10 s)
    s_scanAcc += win;
    if (s_scanAcc < 250) return;
    s_scanAcc = 0;

    const int pl = GET_PLAYER_ACTOR(0);
    if (pl <= 0 || !ACTOR_DEFINED(pl) || ACTOR_DEAD(pl)) return;

    static const char* const kFireAnims[] = {
        "COLT45_FIRE", "COLT45_FIRE_2HANDS", "COLT45_FIRE_AUTO", "COLT45_CROUCHFIRE", "SILENCED_FIRE", "SILENCED_CROUCHFIRE",
        "SILENCED_CROUCH_FIRE", "PYTHON_FIRE", "PYTHON_FIRE_POOR", "PYTHON_CROUCHFIRE", "UZI_FIRE", "UZI_FIRE_POOR",
        "UZI_CROUCHFIRE", "TEC_FIRE", "TEC_CROUCHFIRE", "BUDDY_FIRE", "BUDDY_FIRE_POOR", "BUDDY_CROUCHFIRE",
        "SHOTGUN_FIRE", "SHOTGUN_FIRE_POOR", "SHOTGUN_CROUCHFIRE", "RIFLE_FIRE", "RIFLE_FIRE_POOR", "RIFLE_CROUCHFIRE",
        "DRIVEBYL_L", "DRIVEBYL_R", "DRIVEBYR_L", "DRIVEBYR_R"
    };
    static const char* const kFightAnims[] = {
        "FIGHTA_1", "FIGHTA_2", "FIGHTA_3", "FIGHTA_M", "FIGHTA_G", "FIGHTB_1", "FIGHTB_2", "FIGHTB_3", "FIGHTB_M",
        "FIGHTC_1", "FIGHTC_2", "FIGHTC_3", "FIGHTC_M", "FIGHTD_1", "FIGHTD_2", "FIGHTD_3", "FIGHTD_M", "FIGHTKICK", "FIGHTKICK_B"
    };

    // vitimas: jogador + parceiros vivos (posicao lida uma vez)
    struct V { int ref; CVector pos; };
    std::vector<V> victims;
    victims.push_back({ pl, GetPedPosition(pl) });
    for (auto* pp : g_allPartners)
    {
        if (!pp || !Peds::IsValid(pp) || !SafeActor(pp->ref) || ACTOR_DEAD(pp->ref)) continue;
        victims.push_back({ pp->ref, GetPedPosition(pp->ref) });
    }
    const CVector plPos = victims[0].pos;

    std::vector<int> refs;
    const bool enumOk = EnumWorldPedRefs(refs);
    {
        static int s_scanLogMs = 100000;   // V237: diagnostico (1a vez na hora e depois a cada ~10 s)
        s_scanLogMs += 250;
        if (s_scanLogMs >= 10000)
        {
            s_scanLogMs = 0;
#if defined(__LP64__) || defined(__aarch64__)
            const char* bits = "64";
#else
            const char* bits = "32";
#endif
            fileLog->Log(std::string("Partners: V239 scan ") + bits + " bits enumOk=" + (enumOk ? "1" : "0") + " peds=" + std::to_string((int)refs.size()) +
                         " | ultimos 10 s: perto=" + std::to_string(s_cNear) + " armados=" + std::to_string(s_cArmed) +
                         " apontandoPraNos=" + std::to_string(s_cAimed) + " atacando=" + std::to_string(s_cAttack) +
                         " amigos(ignorados)=" + std::to_string(s_cFriendly));
            s_cNear = s_cArmed = s_cAimed = s_cAttack = s_cFriendly = 0;
        }
    }
    if (!enumOk) return;

    for (int r : refs)
    {
        if (r == pl || PartnerRefIsPartner(r)) continue;
        if (!SafeActor(r) || ACTOR_DEAD(r)) continue;          // V239: nao pula mais ped "registrado pelo mod" (o mod registra todos)

        const CVector sp = GetPedPosition(r);
        const float dPl = (float)distanceBetweenPoints(plPos, sp);
        if (dPl > 65.0f) continue;

        s_cNear++;
        const int wpn = GET_CURRENT_CHAR_WEAPON(r);
        const bool armed = (wpn >= 22 && wpn <= 38);
        if (armed) s_cArmed++;
        const float hdg = GET_CHAR_HEADING(r) * 3.14159265f / 180.0f;
        const float fx = -sinf(hdg), fy = cosf(hdg);           // para onde o ped esta olhando (heading 0 = +Y, anti-horario)

        bool attacking = false;
        int victimRef = -1;
        // 1) arma de fogo atirando em direcao a alguem do grupo
        if (armed)
        {
            bool aimedAtUs = false;
            for (auto& v : victims)
            {
                const float dx = v.pos.x - sp.x, dy = v.pos.y - sp.y;
                const float dist = sqrtf(dx * dx + dy * dy);
                if (dist < 0.5f || dist > 60.0f) continue;
                if ((fx * dx + fy * dy) / dist > 0.75f) { aimedAtUs = true; victimRef = v.ref; break; }   // dentro de ~40 graus
            }
            if (aimedAtUs) s_cAimed++;
            if (aimedAtUs && PedIsPlayingAnyAnim(r, kFireAnims, (int)(sizeof(kFireAnims) / sizeof(kFireAnims[0]))))
                attacking = true;
        }
        // 2) soco / chute colado em alguem do grupo
        if (!attacking)
        {
            for (auto& v : victims)
            {
                const float dx = v.pos.x - sp.x, dy = v.pos.y - sp.y;
                const float dist = sqrtf(dx * dx + dy * dy);
                if (dist > 3.5f) continue;
                if (dist >= 0.3f && (fx * dx + fy * dy) / dist < 0.5f) continue;
                if (PedIsPlayingAnyAnim(r, kFightAnims, (int)(sizeof(kFightAnims) / sizeof(kFightAnims[0]))))
                {
                    attacking = true;
                    victimRef = v.ref;
                    break;
                }
            }
        }
        if (!attacking) continue;   // nao esta atacando agora (o alvo ja marcado continua fixo ate morrer / render / longe demais)
        if (!TaskTargetValid(r, pl)) continue;
        // V239: policia / SWAT / FBI / exercito / socorro nunca viram alvo (ex.: policial atirando em bandido perto da equipe)
        if (IsFriendlyForceModel(GET_ACTOR_MODEL(r))) { s_cFriendly++; continue; }
        s_cAttack++;
        const bool isNew = !s_taskTargets.count(r);
        s_taskTargets[r] = 0;
        s_attackerHitMs[r] = 0;   // V240
        if (isNew)
            fileLog->Log("Partners: AGRESSOR alvo=" + std::to_string(r) + " vitima=" + std::to_string(victimRef) +
                         " arma=" + std::to_string(wpn) + " dist=" + std::to_string(dPl));
    }
}

static void UpdatePartnerCombat()
{
    if (g_allPartners.empty()) return;
    static int s_acc = 0;
    int dt = menuSZK ? g_deltaTime : 50;
    s_acc += dt;
    if (s_acc < 250) return;   // V236: 250 ms (era 500) para reagir mais rapido
    const int win = s_acc;
    s_acc = 0;

    // V195: validade dos atiradores (ordem de atirar no jogador/parceiro nos ultimos ~6 s)
    for (auto it = s_attackersOfMe.begin(); it != s_attackersOfMe.end();)
    {
        it->second -= win;
        if (it->second <= 0) it = s_attackersOfMe.erase(it); else ++it;
    }

    // V240: envelhece quem atirou na equipe (vale 4 s)
    for (auto it = s_attackerHitMs.begin(); it != s_attackerHitMs.end();)
    {
        it->second += win;
        if (it->second > 4000) it = s_attackerHitMs.erase(it); else ++it;
    }

    auto hostileOk = [](Ped* c) -> bool {
        if (!c || !Peds::IsValid(c) || !SafeActor(c->ref) || ACTOR_DEAD(c->ref)) return false;
        if (!c->flags.willKillCops) return false;
        if (c->flags.hasSurrended || c->flags.isInconcious || c->flags.isHandcuffed) return false;
        return !c->IsDeadOrInconcious();
    };
    // V195: atirador que recebeu a ordem de atirar em mim/parceiro: vale mesmo sem estar na lista de criminosos
    auto attackerOk = [](int ref) -> bool {
        if (ref <= 0 || !SafeActor(ref) || ACTOR_DEAD(ref)) return false;
        Ped* c = Peds::GetPed(ref);
        if (c)
        {
            if (!Peds::IsValid(c)) return false;
            if (c->flags.hasSurrended || c->flags.isInconcious || c->flags.isHandcuffed) return false;
            if (c->IsDeadOrInconcious()) return false;
        }
        return true;
    };
    // V230: On task: vigia o dano (vida/colete) no jogador e nos parceiros e define os alvos (s_taskTargets)
    // V233: os parceiros SEMPRE reagem a quem ataca o jogador / eles (inclusive pedestre comum que bate ou atira),
    // em qualquer ocorrencia, nao so na favela. Antes isso so valia no modo "On task" (padrao Off).
    // V235: so nos modos "Ligado" (1) e "On task" (2) do Parceiro agressivo. Desligado (0) = comportamento antigo.
    const bool taskMode = g_partnerAggressive || g_partnerAggressiveTask;
    if (taskMode)
    {
        // V239: quem recebeu ordem de atirar no jogador / parceiro (KILL_ACTOR do proprio mod) vira alvo FIXO tambem.
        // Antes ficava so ~6 s depois da ultima ordem e os parceiros paravam de atirar com o bandido ainda vivo.
        {
            const int pl0 = GET_PLAYER_ACTOR(0);
            if (pl0 > 0)
                for (auto& kv : s_attackersOfMe)
                    if (!s_taskTargets.count(kv.first) && TaskTargetValid(kv.first, pl0))
                    {
                        s_taskTargets[kv.first] = 0;
                        fileLog->Log("Partners: ALVO FIXO por ordem de atirar alvo=" + std::to_string(kv.first));
                    }
        }
        UpdateAggressorScan(win);    // V236: ve quem esta atirando / socando o grupo e marca como alvo na hora
        UpdateTaskDamageWatch(win);
    }
    else if (!s_taskTargets.empty() || !s_taskDmgSamples.empty())
        TaskWatchReset();

    auto stillHostile = [&](int ref) -> bool {
        if (taskMode && s_taskTargets.count(ref) && attackerOk(ref)) return true;   // V230
        if (s_attackersOfMe.count(ref) && attackerOk(ref)) return true;
        return hostileOk(Peds::GetPed(ref));
    };

    // candidatos: criminais hostis (ate 60 m) + quem esta atirando em mim/parceiro (ate 100 m)
    struct Hostile { int ref; float maxD; };
    std::vector<Hostile> hostiles;
    if (auto* crims = Criminals::GetCriminals())
        for (auto* c : *crims)
            if (hostileOk(c)) hostiles.push_back({ c->ref, 60.0f });
    for (auto& kv : s_attackersOfMe)
    {
        if (!attackerOk(kv.first)) continue;
        bool dup = false;
        for (auto& h : hostiles) if (h.ref == kv.first) { h.maxD = 100.0f; dup = true; break; }
        if (!dup) hostiles.push_back({ kv.first, 100.0f });
    }

    // V230: alvos da task entram na lista de hostis (ate 150 m)
    if (taskMode)
    {
        for (auto& kv : s_taskTargets)
        {
            if (!attackerOk(kv.first)) continue;
            bool dup = false;
            for (auto& h : hostiles) if (h.ref == kv.first) { h.maxD = kTaskMaxDist; dup = true; break; }
            if (!dup) hostiles.push_back({ kv.first, kTaskMaxDist });
        }
    }

    // V220: Parceiro agressivo. Ligado: o parceiro a pe que esta PARA SEGUIR atira em quem atirou no jogador/parceiro em qualquer
    // ocorrencia (mesmo mirando um suspeito parado ou no meio de revista). Esperar/parado = nao atira.
    const bool aggr = g_partnerAggressive;
    // V230: no On task a mira/revista tambem nao bloqueia a reacao, e NAO exige estar seguindo (reage parado ou seguindo)
    const bool aggrLike = taskMode;   // V233/V235: mira / revista nao bloqueiam a reacao a quem ataca (so a quem ataca, nunca a quem so esta armado)
    const bool aimBusy = (s_aimTargetRef > 0 || s_friskAim);

    static int s_dbgMs = 0;   // V237: diagnostico do combate (a cada ~1,5 s, so quando ha alvo/hostil)
    s_dbgMs += win;
    const bool dbg = (s_dbgMs >= 1500) && (!s_taskTargets.empty() || !hostiles.empty());
    if (dbg) s_dbgMs = 0;

    std::vector<int> toEnd;
    for (auto* ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
        const int r = ped->ref;
        auto it = s_combatTarget.find(r);
        bool fighting = it != s_combatTarget.end();
        if (dbg)
            fileLog->Log("Partners: DIAG parceiro=" + std::to_string(r) + " lutando=" + std::to_string(fighting ? it->second : 0) +
                         " carro=" + std::to_string(IS_CHAR_IN_ANY_CAR(r) ? 1 : 0) + " motorista=" + std::to_string(IsDrivePartner(r) ? 1 : 0) +
                         " esperando=" + std::to_string(g_partnersWaiting ? 1 : 0) + " parado=" + std::to_string(s_holdStill.count(r) ? 1 : 0) +
                         " modoLigado=" + std::to_string(g_partnerAggressive ? 1 : 0) + " modoTask=" + std::to_string(g_partnerAggressiveTask ? 1 : 0) +
                         " alvosTask=" + std::to_string((int)s_taskTargets.size()) + " hostis=" + std::to_string((int)hostiles.size()) +
                         " posturaSusp=" + std::to_string(s_postureSuspendMs[r]));

        // V230: On task: alvo da task mais perto (so vale para parceiro a pe e livre; busy abaixo descarta os outros)
        int taskPick = -1;
        if (taskMode && !s_taskTargets.empty())
        {
            float td = 1.0e9f;
            const CVector pp0 = ped->GetPosition();
            for (auto& kv : s_taskTargets)
            {
                if (!attackerOk(kv.first) || !SafeActor(kv.first)) continue;
                const float d = (float)distanceBetweenPoints(pp0, GetPedPosition(kv.first));
                const float sc = d - (IsActiveAttacker(kv.first) ? 10000.0f : 0.0f);   // V240: quem esta atirando na equipe vem primeiro
                if (d < kTaskMaxDist && sc < td) { td = sc; taskPick = kv.first; }
            }
        }

        // V220: no modo agressivo a mira/revista nao bloqueia mais o tiro (era o motivo de o parceiro ficar parado)
        const bool busy = ACTOR_DEAD(r) || ped->flags.isInconcious || IS_CHAR_IN_ANY_CAR(r) || ped->IsInAnyCar()
                          || IsDrivePartner(r) || (!aggrLike && aimBusy);
        if (busy)
        {
            if (fighting) { s_combatTarget.erase(r); s_combatReissueMs.erase(r); }
            continue;
        }

        // V220: modo agressivo so atira enquanto esta para seguir. Mandei esperar / ficou parado de proposito = para de atirar.
        const bool following = !g_partnersWaiting && s_holdStill.count(r) == 0;
        if (aggr && !following)
        {
            if (fighting) toEnd.push_back(r);
            continue;
        }

        // V230: lutando com outro alvo e surgiu alvo da task: troca para o alvo da task
        if (fighting && taskPick > 0 && !s_taskTargets.count(it->second))
        {
            s_combatTarget.erase(r);
            s_combatReissueMs.erase(r);
            fighting = false;
        }

        if (fighting)
        {
            const int tref = it->second;
            if (!stillHostile(tref))
            {
                toEnd.push_back(r);   // morreu / ficou inconsciente / rendeu / parou de atirar em mim: agora sim para
                continue;
            }
            int& acc = s_combatReissueMs[r];
            acc += win;
            if (acc >= 2000)
            {
                acc = 0;
                // V240: a cada 2 s reavalia o alvo. Antes o parceiro escolhia o alvo uma vez e ficava preso nele (atras de parede,
                // longe, sem linha de tiro) enquanto OUTRO bandido atirava nele. Agora troca para quem esta atirando na equipe, ou
                // para um alvo bem mais perto.
                const CVector pp1 = ped->GetPosition();
                const bool curActive = IsActiveAttacker(tref);
                const float dCur = (float)distanceBetweenPoints(pp1, GetPedPosition(tref));
                int better = -1;
                bool betterActive = false;
                float dBetter = 1.0e9f;
                for (auto& h : hostiles)
                {
                    if (h.ref == tref || !SafeActor(h.ref) || !stillHostile(h.ref)) continue;
                    const float d = (float)distanceBetweenPoints(pp1, GetPedPosition(h.ref));
                    if (d >= h.maxD) continue;
                    const bool act = IsActiveAttacker(h.ref);
                    if (better < 0 || (act && !betterActive) || (act == betterActive && d < dBetter))
                    {
                        better = h.ref;
                        betterActive = act;
                        dBetter = d;
                    }
                }
                const char* why = nullptr;
                if (better > 0)
                {
                    if (betterActive && !curActive) why = "outro esta atirando na equipe";
                    else if (betterActive == curActive && dBetter + 4.0f < dCur) why = "alvo bem mais perto";
                }
                if (why)
                {
                    fileLog->Log("Partners: TROCA DE ALVO parceiro=" + std::to_string(r) + " de=" + std::to_string(tref) +
                                 " para=" + std::to_string(better) + " motivo=" + why +
                                 " distAntigo=" + std::to_string(dCur) + " distNovo=" + std::to_string(dBetter));
                    s_combatTarget[r] = better;
                    CLEAR_ACTOR_TASK(r);
                    KILL_ACTOR(r, better);
                }
                else
                    KILL_ACTOR(r, tref);
            }
            continue;
        }

        // V220: modo agressivo: revista / algemar / mira nao impedem de reagir a quem ESTA atirando em mim (so a ele, nunca a quem so esta armado)
        const bool attackersOnly = aggrLike && (s_postureSuspendMs[r] > 0 || aimBusy);
        if (s_postureSuspendMs[r] > 0 && !aggrLike) continue;   // revista / algemar / RCP: nao interrompe
        int bestRef = -1;
        float bestD = 100000.0f;
        CVector pp = ped->GetPosition();
        for (auto& h : hostiles)
        {
            if (!SafeActor(h.ref)) continue;
            if (attackersOnly && !s_attackersOfMe.count(h.ref) && !(taskMode && s_taskTargets.count(h.ref))) continue;
            float d = (float)distanceBetweenPoints(pp, GetPedPosition(h.ref));
            const float sc = d - (IsActiveAttacker(h.ref) ? 10000.0f : 0.0f);   // V240: quem esta atirando na equipe vem primeiro
            if (d < h.maxD && sc < bestD) { bestD = sc; bestRef = h.ref; }
        }
        if (taskMode && taskPick > 0) bestRef = taskPick;   // V230: a task de matar quem causou dano vem primeiro
        if (bestRef < 0) continue;

        s_combatTarget[r] = bestRef;
        s_combatReissueMs[r] = 0;
        if (aggrLike) s_postureSuspendMs[r] = 0;   // V220/V230: a reacao ao tiro/dano tem prioridade sobre a revista
        PostureStop(ped, false);
        ped->SetAnim("", "");
        s_postureOutOfGroup[r] = false;
        CLEAR_ACTOR_TASK(r);
        KILL_ACTOR(r, bestRef);
    }
    for (int r : toEnd) EndPartnerCombat(r);
}

// ===========================================================================
// V134: PARCEIRO MOTORISTA + PATRULHA AUTOMATICA
// ---------------------------------------------------------------------------
// Menu Parceiros > "Atribuir motorista" (Off / P2 / P3 / P4). O parceiro com essa funcao (a mesma P2/P3/P4 do "Atribuir
// funcao") vira o motorista da viatura:
//   1) Eu chego perto de uma viatura vazia (a minha ultima viatura ou uma viatura da policia): o parceiro-motorista a pe
//      vai ate o banco do motorista. Ele nao pode ser "jackeado" (SET_CHAR_STAY_IN_CAR_WHEN_JACKED), entao eu entro como
//      PASSAGEIRO. Os outros parceiros embarcam nos bancos livres (BoardPartnersByRole).
//   2) Com eu sentado de passageiro ele patrulha: escolhe pontos aleatorios da malha de ruas (GET_CLOSEST_CAR_NODE) e vai
//      ate la (CAR_DRIVE_TO), um depois do outro.
//   3) Se eu aceito uma ocorrencia ele segue o GPS (posicao do marker amarelo, g_activeCalloutPos) com a sirene ligada.
//      Chegando la fica parado ate a ocorrencia acabar (ou ate eu descer).
//   4) Se ha perseguicao (Chase::vehiclesInChase) ele persegue o fugitivo (CAR_FOLLOW_CAR), prioridade sobre o GPS.
//   5) Quando eu desco ele para, desce e volta ao grupo (segue a pe como sempre).
// Custo: uma checagem a cada 250 ms; sem nada ligado (motorista = Off e sem patrulha em andamento) retorna na hora.
// ===========================================================================
extern bool g_onACallout;
extern bool g_calloutReached;

enum PdState { PD_NONE = 0, PD_BOARDING = 1, PD_WAIT_PLAYER = 2, PD_ACTIVE = 3 };
enum PdMode  { PM_NONE = 0, PM_PATROL = 1, PM_CALLOUT = 2, PM_CHASE = 3, PM_HOLD = 4, PM_WAYPOINT = 5 };

// Velocidades maximas (valor do SET_CAR_MAX_SPEED). Patrulha = 40; deslocamento ate a ocorrencia (GPS) e perseguicao = 110
static const float kPdSpeedPatrol = 40.0f;
static const float kPdSpeedRush = 110.0f;

static int s_pdState = PD_NONE;
static int s_pdMode = PM_NONE;
static int s_pdCar = -1;             // viatura da patrulha
static int s_pdAccumMs = 0;          // acumulador do tick de 250 ms
static int s_pdStateMs = 0;          // tempo no estado atual
static int s_pdEnterCdMs = 0;        // cooldown do ENTER_CAR (nao spamar)
static int s_pdCmdMs = 0;            // tempo desde o ultimo comando de direcao
static int s_pdStuckMs = 0;          // tempo praticamente parado (preso) durante patrulha/ocorrencia
static int s_pdOutMs = 0;            // tempo com o jogador fora da viatura / longe
static int s_pdCooldownMs = 0;       // depois de cancelar nao tenta de novo por um tempo
static int s_pdDestAgeMs = 0;        // ha quanto tempo o destino da patrulha foi escolhido
static int s_pdChaseRef = -1;        // fugitivo que esta sendo perseguido
static int s_pdPlayerEnterCdMs = 0;   // cooldown do comando 'jogador entra como passageiro'
static int s_pdSincePassOrderMs = 100000;   // V159: ms desde a ultima ordem 'jogador entra como passageiro' (nao reemitir por cima)
static bool s_pdArmed = true;        // so assume o volante quando eu CHEGO perto da viatura (nao quando acabo de descer dela)
static bool s_pdSirenOn = false;
static bool s_pdHasDest = false;
static CVector s_pdDest(0, 0, 0);
static bool s_pdWpIgnoreValid = false;   // V135: destino do mapa onde eu ja cheguei (ignora ate sumir/trocar), evita repetir a chegada
static CVector s_pdWpIgnore(0, 0, 0);
// V137
static bool s_pdStay = false;            // motorista parado na viatura esperando eu entrar (sem cancelar por tempo/distancia)
static bool s_pdCalled = false;          // embarque pedido pelo widget volante (eu posso estar longe da viatura)
static int s_pdBoardProgMs = 0;          // ha quanto tempo o motorista nao chega mais perto da viatura
static float s_pdBoardBestDist = 1.0e9f; // menor distancia dele ate a viatura neste embarque
static int s_pdManualChkMs = 0;          // acumulador do check de seguranca do modo manual

// ---------------------------------------------------------------------------------------------------------------------
// V135: MODO MANUAL do motorista (eu controlo a viatura sentado no banco de passageiro)
// No jogo o piloto automatico (IA) so roda quando o "status" da viatura e STATUS_PHYSICS (3); quando e STATUS_PLAYER (0) a
// viatura le os controles de direcao do jogador (pad 0), mesmo que quem esteja no volante seja um ped da IA. Entao, no modo
// manual, o parceiro continua sentado no volante e a gente so mantem o status da viatura em STATUS_PLAYER enquanto eu estiver
// de passageiro nela. Ao sair do modo manual / da viatura o status volta a STATUS_PHYSICS.
// O status fica no ultimo byte de CEntity: m_nType (3 bits baixos, VEHICLE = 2) | m_nStatus (5 bits altos). O offset e
// sizeof(CEntity) - 2 = 0x3A (32 bits) / 0x5A (64 bits) (aml-psdk/game_sa/entity/Entity.h). Antes de escrever confere que os
// 3 bits baixos valem 2 (VEHICLE): se o offset estiver errado em alguma versao do jogo, NAO escreve e cai para o automatico.
// ---------------------------------------------------------------------------------------------------------------------
#if defined(__LP64__) || defined(__aarch64__)
static constexpr size_t kPdEntityStatusOffset = 0x5A;
#else
static constexpr size_t kPdEntityStatusOffset = 0x3A;
#endif
static constexpr unsigned char kPdStatusPlayer = 0;    // eEntityStatus::STATUS_PLAYER
static constexpr unsigned char kPdStatusPhysics = 3;   // eEntityStatus::STATUS_PHYSICS (IA dirigindo)

static bool s_pdManualActive = false;        // a viatura esta com status forcado em STATUS_PLAYER por nos
static bool s_pdManualUnavailable = false;   // offset do status nao confere: modo manual desligado ate reiniciar o jogo
static int s_pdManualRewrites = 0;           // quantas vezes o jogo desfez o status nesta sessao manual (diagnostico)
// V176: metodo do manual em uso nesta sessao (0 parado, 1 padrao, 2 IA guiada, 3 dois motoristas) e estado do metodo 2
static int s_pdManualMethodActive = 1;
static float s_pdGuideSpeed = 0.0f;          // metodo 2: velocidade alvo (m/s) que eu estou "pedindo" para a IA
static int s_pdGuideOrderMs = 100000;        // metodo 2: ms desde a ultima ordem enviada a IA
static void PdDriveTo(int car, CVector dest, float speed, DrivingMode mode);   // definida mais abaixo

// Ponteiro para o byte tipo/status da viatura (nullptr se nao for possivel / nao confere que e uma viatura)
static unsigned char* PdStatusByte(int car)
{
    if (car <= 0 || !menuSZK) return nullptr;
    void* veh = GetVehicleFromRef(car);
    if (!veh) return nullptr;
    unsigned char* b = reinterpret_cast<unsigned char*>(veh) + kPdEntityStatusOffset;
    if ((*b & 0x07) != 2) return nullptr;      // 2 = ENTITY_TYPE_VEHICLE
    return b;
}

static inline unsigned char PdReadStatus(const unsigned char* b) { return (unsigned char)((*b >> 3) & 0x1F); }
static inline void PdWriteStatus(unsigned char* b, unsigned char st) { *b = (unsigned char)((*b & 0x07) | (st << 3)); }

// Devolve a viatura para a IA (STATUS_PHYSICS), mas so se ainda estiver com o status que nos forcamos
static void PdManualRelease(int car)
{
    if (!s_pdManualActive) return;
    s_pdManualActive = false;
    PassengerTouch::AudioDiagReset();   // V175
    if (menuSZK) PassengerTouch::TwoDriversRestore((car > 0 && CAR_DEFINED(car)) ? GetVehicleFromRef(car) : nullptr);   // V176: metodo 3
    if (car > 0 && CAR_DEFINED(car))
    {
        unsigned char* b = PdStatusByte(car);
        if (b && PdReadStatus(b) == kPdStatusPlayer) PdWriteStatus(b, kPdStatusPhysics);
    }
    fileLog->Log("Partners: modo manual encerrado (status devolvido a IA, reescritas=" + std::to_string(s_pdManualRewrites) + ")");
}

// V176: METODO 2 "IA GUIADA". A viatura continua em STATUS_PHYSICS com a IA dirigindo (o som do motor e o mesmo do modo automatico, que
// nao tem o bug de audio) e os MEUS botoes viram ORDENS para ela, a cada 200 ms:
//   acelerar = sobe a velocidade alvo (+8 m/s por segundo), nada apertado = ela diminui sozinha, freiar = cai rapido, freio de mao = zero.
//   esquerda/direita = o destino e um ponto 40 m a frente girado ate ~43 graus para o lado que eu aperto.
// A IA segue a estrada ate esse ponto (CAR_DRIVE_TO): e uma direcao ASSISTIDA, nao da para sair do asfalto nem dar re. Nao escreve pedal/status.
static void PdManualGuided(int dt)
{
    const int car = s_pdCar;
    if (car <= 0 || !CAR_DEFINED(car)) return;
    float acc = 0, brk = 0, st = 0; bool hand = false;
    PassengerTouch::ReadManualInput(acc, brk, st, hand);
    const float dts = dt / 1000.0f;
    const float cur = fabsf(CAR_SPEED(car));
    if (hand) s_pdGuideSpeed = 0.0f;
    else if (brk > 0.1f) s_pdGuideSpeed -= 35.0f * brk * dts;
    else if (acc > 0.1f) s_pdGuideSpeed += 8.0f * acc * dts;
    else s_pdGuideSpeed -= 3.0f * dts;
    if (s_pdGuideSpeed > cur + 8.0f) s_pdGuideSpeed = cur + 8.0f;   // nao deixa a velocidade alvo disparar se o carro esta preso
    if (s_pdGuideSpeed < 0.0f) s_pdGuideSpeed = 0.0f;
    if (s_pdGuideSpeed > 38.0f) s_pdGuideSpeed = 38.0f;
    s_pdGuideOrderMs += dt;
    if (s_pdGuideOrderMs < 200) return;
    s_pdGuideOrderMs = 0;
    const bool stop = s_pdGuideSpeed < 0.6f;
    CVector dest;
    if (stop) dest = GetCarPosition(car);   // freia no lugar
    else
    {
        const float a = st * 0.75f;         // radianos; + = direita
        dest = GetCarPositionWithOffset(car, CVector(sinf(a) * 40.0f, cosf(a) * 40.0f, 0.0f));
    }
    PdDriveTo(car, dest, stop ? 1.0f : s_pdGuideSpeed, AvoidCars);
}

// Todo frame (barato: so um byte): mantem a viatura em STATUS_PLAYER enquanto o modo manual esta ativo.
// V137: a cada 100 ms confere que a viatura ainda existe e que EU ainda estou sentado nela; se nao, devolve o status a IA na hora
// (antes so conferia a cada 250 ms) e nunca escreve em viatura que sumiu.
static void UpdatePartnerManualDrive()
{
    if (!s_pdManualActive) { s_pdManualChkMs = 0; PassengerTouch::Update(false, 0); return; }   // fora do modo manual: custo zero
    const int dt = menuSZK ? g_deltaTime : 50;
    s_pdManualChkMs += dt;
    if (s_pdManualChkMs >= 100)
    {
        s_pdManualChkMs = 0;
        bool ok = s_pdCar > 0 && CAR_DEFINED(s_pdCar) && !IS_CAR_DEAD(s_pdCar);
        if (ok)
        {
            const int pl = GET_PLAYER_ACTOR(0);
            ok = pl > 0 && ACTOR_DEFINED(pl) && IS_CHAR_IN_ANY_CAR(pl) && ACTOR_USED_CAR(pl) == s_pdCar;
        }
        if (!ok)
        {
            PdManualRelease(s_pdCar);   // so escreve se a viatura ainda existir (confere dentro)
            s_pdManualActive = false;
            return;
        }
    }
    if (s_pdManualMethodActive != g_partnerManualMethod)
    {
        // V176: troquei o metodo no menu: encerra este e deixa a patrulha reativar com o metodo novo
        fileLog->Log("Partners: metodo do manual trocado " + std::to_string(s_pdManualMethodActive) + " -> " + std::to_string(g_partnerManualMethod));
        PdManualRelease(s_pdCar);
        return;
    }
    if (s_pdManualMethodActive == 0) { PassengerTouch::Update(false, 0); return; }   // V176 metodo 0: sem controle nenhum, viatura parada (V195: nao escreve pedal, outro mod pode controlar)
    PassengerTouch::Update(true, dt);   // V139: mantem os botoes de dirigir da tela ligados para o passageiro
    if (s_pdManualMethodActive == 2) { PdManualGuided(dt); return; }                 // V176 metodo 2: IA guiada (sem status/pedal)
    {
        // V141: diagnostico (log): estado da viatura enquanto eu tento dirigir do banco de passageiro
        static int s_diagMs = 0, s_diagLines = 0;
        s_diagMs += dt;
        if (s_diagMs >= 1500 && s_diagLines < 60)
        {
            s_diagMs = 0; s_diagLines++;
            unsigned char* db = PdStatusByte(s_pdCar);
            fileLog->Log("Partners: diag manual: status=" + std::to_string(db ? (int)PdReadStatus(db) : -1) +
                         " vel=" + std::to_string(CAR_SPEED(s_pdCar)) + " motorista=" + std::to_string(GET_DRIVER_OF_CAR(s_pdCar)) +
                         " reescritas=" + std::to_string(s_pdManualRewrites));
        }
    }
    unsigned char* b = PdStatusByte(s_pdCar);
    if (!b) return;
    if (PdReadStatus(b) != kPdStatusPlayer)
    {
        PdWriteStatus(b, kPdStatusPlayer);
        s_pdManualRewrites++;
        if (s_pdManualRewrites == 60)
            fileLog->Log("Partners: AVISO modo manual: o jogo esta desfazendo o status da viatura toda hora (60 reescritas)");
    }
    // V142: aplica os botoes da tela direto na viatura (chama a rotina de controles do jogo e, se precisar, escreve os pedais)
    if (menuSZK)
    {
        void* pdVeh = GetVehicleFromRef(s_pdCar);
        PassengerTouch::DriveVehicle(pdVeh, CAR_SPEED(s_pdCar));
        PassengerTouch::AudioDiagTick(pdVeh, CAR_SPEED(s_pdCar));   // V175: diagnostico de audio (somente leitura)
        if (s_pdManualMethodActive == 3)
        {
            // V176 metodo 3 (dois motoristas): pDriver da viatura aponta para mim enquanto o parceiro segue no volante
            const int pl = GET_PLAYER_ACTOR(0);
            const int pr = s_patrolDriverRef;
            void* partnerPed = (pr > 0 && SafeActor(pr) && IS_CHAR_IN_ANY_CAR(pr)) ? GetPedFromRef(pr) : nullptr;
            void* playerPed = pl > 0 ? GetPedFromRef(pl) : nullptr;
            if (!PassengerTouch::TwoDriversApply(pdVeh, partnerPed, playerPed)) PassengerTouch::TwoDriversRestore(pdVeh);
        }
    }
}

// Parceiro que tem a funcao de motorista escolhida no menu (vivo e consciente)
static Ped* PdFindDriverPartner()
{
    if (g_partnerDriverRole < 2 || g_partnerDriverRole > 4) return nullptr;   // 0 = motorista desligado
    // V162: seletor P2/P3/P4 de volta: o motorista e o parceiro que tem EXATAMENTE a funcao escolhida (se ainda nao existe, ninguem dirige)
    for (auto* ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
        auto it = s_partnerRole.find(ped->ref);
        if (it == s_partnerRole.end() || it->second != g_partnerDriverRole) continue;
        if (ACTOR_DEAD(ped->ref) || ped->flags.isInconcious) continue;
        return ped;
    }
    return nullptr;
}

// Viatura vazia perto de pos: a minha ultima viatura ou uma viatura da policia (nunca apoio/dual patrol/conducao)
static int PdFindCarNear(CVector pos, float radius)
{
    float bestD = radius;
    int best = -1;
    for (Vehicle* v : Vehicles::GetAllCarsInSphere(pos, radius))
    {
        if (!v || !Vehicles::IsValid(v) || v->ref <= 0 || !CAR_DEFINED(v->ref)) continue;
        if (IS_CAR_DEAD(v->ref) || v->ref == s_driveVehicleRef) continue;
        if (v->flags.isDualPatrol || v->flags.isBackup || v->flags.isTransportUnit) continue;
        if (v->ref != s_lastPlayerCarRef && v->policeVehicleData == nullptr) continue;
        if (CAR_MAX_PASSENGERS(v->ref) < 1) continue;   // moto etc.: sem banco de passageiro
        if (v->HasDriver()) continue;
        float d = (float)distanceBetweenPoints(pos, GetCarPosition(v->ref));
        if (d < bestD) { bestD = d; best = v->ref; }
    }
    return best;
}

// Fugitivo (veiculo em perseguicao, com alguem dirigindo) mais perto de pos
static Vehicle* PdFindChaseSuspect(CVector pos)
{
    Vehicle* best = nullptr;
    float bestD = 700.0f;
    for (Vehicle* v : Chase::vehiclesInChase)
    {
        if (!v || !Vehicles::IsValid(v) || v->ref <= 0 || !CAR_DEFINED(v->ref)) continue;
        if (IS_CAR_DEAD(v->ref) || !v->HasDriver()) continue;
        float d = (float)distanceBetweenPoints(pos, GetCarPosition(v->ref));
        if (d < bestD) { bestD = d; best = v; }
    }
    return best;
}

// Ponto aleatorio da malha de ruas, 220..650 m do carro
static bool PdPickPatrolDest(CVector from, CVector& out)
{
    for (int tries = 0; tries < 6; tries++)
    {
        float ang = (float)getRandomNumber(0, 359) * 3.14159265f / 180.0f;
        float rad = (float)getRandomNumber(220, 650);
        float cx = from.x + cosf(ang) * rad;
        float cy = from.y + sinf(ang) * rad;
        cx = std::max(-2900.0f, std::min(2900.0f, cx));   // fica dentro do mapa
        cy = std::max(-2900.0f, std::min(2900.0f, cy));
        CVector node = GET_CLOSEST_CAR_NODE(cx, cy, from.z);
        if (fabsf(node.x) < 1.0f && fabsf(node.y) < 1.0f) continue;      // falhou
        if (distanceBetweenPoints(node, from) < 120.0) continue;          // perto demais
        out = node;
        return true;
    }
    return false;
}

// V134b: manda o JOGADOR entrar como PASSAGEIRO (tarefa nativa de passageiro, igual aos parceiros), no primeiro banco livre.
// Assim eu nunca vou para a porta do motorista e nao expulso o parceiro do volante.
// V162: banco em que EU sento como passageiro. Com motorista ligado, eu ocupo o banco da funcao do motorista (P2 motorista = eu no banco da
// frente; P3 = atras do motorista; P4 = atras do passageiro) e os outros parceiros vao para o banco da funcao deles, sem disputa.
// Se esse banco nao existe/esta ocupado, o primeiro banco livre. -1 = nenhum livre.
// V164: "Banco do jogador" (Extras): Off / P2 / P3 / P4. Com P2/P3/P4 eu sempre sento no banco dessa funcao (P2 = banco da frente,
// P3 = atras do motorista, P4 = atras do passageiro). Off = comportamento da V162 (banco da funcao do motorista).
// Devolve o banco preferido (0..7) ou -1 (sem preferencia / veiculo sem esse banco).
static int PdPreferredPlayerSeat(int car)
{
    int pref = -1;
    if (g_partnerPlayerSeat >= 2 && g_partnerPlayerSeat <= 4) pref = g_partnerPlayerSeat - 2;
    else if (g_partnerDriverRole >= 2 && g_partnerDriverRole <= 4) pref = g_partnerDriverRole - 2;
    if (pref < 0 || pref >= CAR_MAX_PASSENGERS(car) || pref >= 8) return -1;
    return pref;
}

// Banco em que eu sento. Se o banco preferido esta ocupado por OUTRO PARCEIRO (nao o motorista), devolve o banco preferido e
// preenche *evictRef com esse parceiro (ele desce e vai para outro banco livre). Banco ocupado por outra pessoa: primeiro livre.
// -1 = nenhum banco livre.
static int PdPickPassengerSeat(int car, int* evictRef = nullptr)
{
    if (evictRef) *evictRef = -1;
    const int maxPass = CAR_MAX_PASSENGERS(car);
    const int pref = PdPreferredPlayerSeat(car);
    if (pref >= 0)
    {
        if (CAR_PASSENGER_SEAT_FREE(car, pref)) return pref;
        if (evictRef)
        {
            const int sitter = GET_ACTOR_HANDLE_FROM_CAR_PASSENGER_SEAT(car, pref);
            if (sitter > 0 && sitter != s_patrolDriverRef && SafeActor(sitter) && !ACTOR_DEAD(sitter) && Partners::IsPartner(sitter))
            {
                *evictRef = sitter;
                return pref;
            }
        }
    }
    for (int sx = 0; sx < maxPass && sx < 8; sx++)
        if (CAR_PASSENGER_SEAT_FREE(car, sx)) return sx;
    return -1;
}

// V164: manda o JOGADOR entrar como passageiro no banco escolhido. cancelCurrent = true: cancela antes a minha tarefa atual
// (entrar como motorista do botao padrao do jogo). Devolve false se nao ha banco livre (nada foi ordenado).
static bool PdOrderPlayerPassenger(int pl, int car, bool cancelCurrent)
{
    int evict = -1;
    const int sx = PdPickPassengerSeat(car, &evict);
    if (sx < 0) return false;
    if (evict > 0)
    {
        // um parceiro esta no banco que eu escolhi: ele desce (BoardPartnersByRole poe ele em outro banco livre quando eu sentar)
        if (cancelCurrent) CLEAR_ACTOR_TASK(pl);
        REMOVE_ACTOR_FROM_GROUP(evict);
        EXIT_CAR_AS_ACTOR(evict);
        s_pdSincePassOrderMs = 0;
        fileLog->Log("Partners: banco do jogador ocupado pelo parceiro ref=" + std::to_string(evict) + " - ele desce e eu entro no banco " + std::to_string(sx));
        WAIT(1800, [pl, car]() {
            if (!ACTOR_DEFINED(pl) || IS_CHAR_IN_ANY_CAR(pl) || !CAR_DEFINED(car) || IS_CAR_DEAD(car)) return;
            if (GET_DRIVER_OF_CAR(car) == pl) return;
            const int sx2 = PdPickPassengerSeat(car);      // se ainda nao liberou: primeiro banco livre
            if (sx2 < 0) return;
            ACTOR_ENTER_CAR_PASSENGER_SEAT(pl, car, 15000, sx2);
            s_pdSincePassOrderMs = 0;
        });
        return true;
    }
    ACTOR_ENTER_CAR_PASSENGER_SEAT(pl, car, 15000, sx);
    s_pdSincePassOrderMs = 0;
    fileLog->Log("Partners: jogador entrando como passageiro (carro " + std::to_string(car) + ", banco " + std::to_string(sx) + ")");
    return true;
}

static void PdSendPlayerAsPassenger(int pl, int car, bool force = false)
{
    if (g_partnerNoAutoEnter && !force) return;   // V138: entrada automatica desativada
    if (s_pdPlayerEnterCdMs > 0 && !force) return;
    if (!PdOrderPlayerPassenger(pl, car, false)) return;   // V162/V164: banco da funcao do motorista / banco escolhido
    s_pdPlayerEnterCdMs = 3000;
    s_pdSincePassOrderMs = 0;   // V159
}

// V137: viatura para o widget volante: a minha ultima viatura (se existir e nao tiver outro motorista) ou a mais perto de pos.
// Na busca pela mais perto, viatura da policia tem prioridade sobre carro comum (nunca apoio/dual patrol/conducao).
static int PdFindCarForCall(CVector pos, float radius)
{
    int bestPolice = -1, bestAny = -1;
    float dPolice = radius, dAny = radius;
    for (Vehicle* v : Vehicles::GetAllCarsInSphere(pos, radius))
    {
        if (!v || !Vehicles::IsValid(v) || v->ref <= 0 || !CAR_DEFINED(v->ref)) continue;
        if (IS_CAR_DEAD(v->ref) || v->ref == s_driveVehicleRef) continue;
        if (v->flags.isDualPatrol || v->flags.isBackup || v->flags.isTransportUnit) continue;
        if (CAR_MAX_PASSENGERS(v->ref) < 1) continue;
        if (v->HasDriver()) continue;
        const float d = (float)distanceBetweenPoints(pos, GetCarPosition(v->ref));
        if (v->policeVehicleData != nullptr) { if (d < dPolice) { dPolice = d; bestPolice = v->ref; } }
        else if (d < dAny) { dAny = d; bestAny = v->ref; }
    }
    return bestPolice > 0 ? bestPolice : bestAny;
}

// V163/V165: "Motorista nao mexer no motor". O jogo liga o motor quando um ped senta no volante e pode desliga-lo quando ele desce.
// V165: a guarda agora (1) roda TODO FRAME (antes a cada 100 ms: dava para ouvir o motor ligar/desligar), (2) escreve o bit bEngineOn
// DIRETO na viatura (antes usava o opcode do motor, que dispara o som de ligar/desligar), e (3) fica armada durante toda a patrulha
// (embarque, espera, e ate 4 s depois de ele descer). Regra:
//   - eu FORA da viatura (ou ate 3 s depois do embarque/saida dele): o motor e forcado de volta ao estado guardado;
//   - eu DENTRO da viatura: o estado guardado acompanha o motor (se eu ligo/desligo o motor, vale o que eu fiz).
static int  s_engCar = -1;
static bool s_engWant = false;
static int  s_engGraceMs = 0;     // > 0: forca o estado guardado mesmo com eu dentro (embarque / saida do motorista)
static int  s_engTailMs = 0;      // > 0 depois do fim da patrulha: continua guardando
static bool s_engWasBoarding = false;
static int  s_engDriverRef = -1;  // V221: ref do parceiro motorista dessa viatura (a guarda espera ele DESCER de verdade)
static int  s_engHoldMs = 0;      // V221: tempo que a guarda ficou esperando ele descer (limite 30 s)

static void EngGuardStart(int car, int graceMs)
{
    if (!g_partnerDriverNoEngine || car <= 0 || !menuSZK || !CAR_DEFINED(car)) return;
    if (s_engCar != car)
    {
        bool on = false;
        if (!PassengerTouch::ReadVehicleEngineOn(GetVehicleFromRef(car), on)) return;
        s_engCar = car;
        s_engWant = on;
        fileLog->Log("Partners: motorista nao mexe no motor - motor da viatura " + std::to_string(car) + (on ? " LIGADO" : " DESLIGADO") + " sera mantido");
    }
    if (graceMs > s_engGraceMs) s_engGraceMs = graceMs;
}

static void UpdateEngineGuard(int dt)
{
    if (s_engCar <= 0) return;
    if (!g_partnerDriverNoEngine || !menuSZK || !CAR_DEFINED(s_engCar) || IS_CAR_DEAD(s_engCar)) { s_engCar = -1; s_engGraceMs = s_engTailMs = 0; s_engDriverRef = -1; s_engHoldMs = 0; return; }
    const bool patrolOnCar = (s_pdState != PD_NONE && s_pdCar == s_engCar);
    if (s_engGraceMs > 0) s_engGraceMs -= dt;
    if (!patrolOnCar)
    {
        // V221: a patrulha acaba (PdEnd) mas o motorista pode demorar a DESCER (freando de velocidade alta, animacao da porta). Antes a guarda
        // largava o motor 4 s depois do PdEnd e o jogo desligava o motor quando ele finalmente saia. Agora, enquanto ele ainda estiver
        // sentado NESSA viatura a guarda continua (ate 30 s); so depois que ele sair comeca a contagem final.
        bool drvStillIn = false;
        if (s_engDriverRef > 0 && SafeActor(s_engDriverRef) && !ACTOR_DEAD(s_engDriverRef) && IS_CHAR_IN_ANY_CAR(s_engDriverRef) &&
            ACTOR_USED_CAR(s_engDriverRef) == s_engCar)
            drvStillIn = true;
        if (drvStillIn && s_engHoldMs < 30000)
        {
            s_engHoldMs += dt;
            if (s_engTailMs < 2500) s_engTailMs = 2500;
            if (s_engGraceMs < 2500) s_engGraceMs = 2500;
        }
        else s_engTailMs -= dt;
        if (s_engTailMs <= 0) { s_engCar = -1; s_engGraceMs = 0; s_engDriverRef = -1; s_engHoldMs = 0; return; }   // acabou: nao mexe mais no motor
    }
    else
    {
        s_engTailMs = 0;
        s_engHoldMs = 0;
        if (s_pdState == PD_BOARDING) { s_engWasBoarding = true; if (s_engGraceMs < 3000) s_engGraceMs = 3000; }
        else if (s_engWasBoarding) { s_engWasBoarding = false; if (s_engGraceMs < 3000) s_engGraceMs = 3000; }   // acabou de sentar
    }
    void* veh = GetVehicleFromRef(s_engCar);
    bool on = false;
    if (!PassengerTouch::ReadVehicleEngineOn(veh, on)) return;
    const int pl = GET_PLAYER_ACTOR(0);
    const bool plInThis = pl > 0 && ACTOR_DEFINED(pl) && IS_CHAR_IN_ANY_CAR(pl) && ACTOR_USED_CAR(pl) == s_engCar;
    if (plInThis && s_engGraceMs <= 0) { s_engWant = on; return; }          // eu mexi no motor: vale o que eu fiz
    // V172: modo manual (eu dirigindo do banco de passageiro): o motor e MEU. Antes a guarda forcava o estado antigo (ex.: desligado)
    // por ate ~3 s apos o embarque, e o ronco so aparecia depois disso / ficava dessincronizado do pedal.
    if (plInThis && s_pdManualActive && s_pdCar == s_engCar) { s_engWant = on; return; }
    if (on != s_engWant)
    {
        // V221: log (ate 30 linhas por sessao) para confirmar em jogo QUANDO o jogo mexeu no motor e a guarda desfez
        static int s_engLogN = 0;
        if (s_engLogN < 30) { ++s_engLogN; fileLog->Log(std::string("Partners: guarda do motor - o jogo mexeu no motor da viatura ") + std::to_string(s_engCar) + " (agora " + (on ? "LIGADO" : "DESLIGADO") + "), restaurado para " + (s_engWant ? "LIGADO" : "DESLIGADO")); }
        PassengerTouch::WriteVehicleEngineOn(veh, s_engWant);   // desfaz o que o jogo fez (silencioso)
    }
}

// V221: usado pelo MotorSystem (widget de motor): enquanto a guarda segura o motor dessa viatura o widget NAO forca o estado (antes os dois
// brigavam todo frame com o jogador dentro: o widget ligava pelo opcode e a guarda desligava, dando liga/desliga com som).
bool Partners::EngineGuardHolding(int car, bool& want)
{
    if (!g_partnerDriverNoEngine || car <= 0 || s_engCar != car) return false;
    const int pl = GET_PLAYER_ACTOR(0);
    const bool plInThis = pl > 0 && ACTOR_DEFINED(pl) && IS_CHAR_IN_ANY_CAR(pl) && ACTOR_USED_CAR(pl) == s_engCar;
    if (plInThis && s_engGraceMs <= 0) return false;   // mesma regra da guarda: eu dentro e fora da janela = vale o que eu fizer
    want = s_engWant;
    return true;
}

// V137: manda o parceiro para o banco do motorista. Se ele esta sentado em outro banco (ou em outra viatura) desce primeiro;
// o proximo ciclo (a cada 3,5 s) manda entrar de novo.
static void PdTryEnter(int r, int car)
{
    if (!SafeActor(r) || ACTOR_DEAD(r) || car <= 0 || !CAR_DEFINED(car)) return;
    if (IS_CHAR_IN_ANY_CAR(r))
    {
        if (ACTOR_USED_CAR(r) == car && GET_DRIVER_OF_CAR(car) == r) return;   // ja esta no volante
        EXIT_CAR_AS_ACTOR(r);
        return;
    }
    ENTER_CAR_AS_DRIVER_AS_ACTOR(r, car, 20000);
}

// V137: comeca o embarque do motorista. called = pedido pelo widget volante (eu posso estar longe; ele espera ate eu entrar).
static void PdBeginBoarding(Ped* dp, int car, bool called)
{
    const int r = dp->ref;
    s_patrolDriverRef = r;
    s_pdCar = car;
    s_pdState = PD_BOARDING;
    s_pdStateMs = 0;
    s_pdMode = PM_NONE;
    s_pdOutMs = 0;
    s_pdCalled = called;
    s_pdStay = called;
    s_pdBoardProgMs = 0;
    s_pdBoardBestDist = 1.0e9f;
    PostureStop(dp, false);
    dp->SetAnim("", "");
    s_postureOutOfGroup[r] = false;
    s_postureStillMs[r] = 0;
    s_roleDetached[r] = false;
    REMOVE_ACTOR_FROM_GROUP(r);        // fora do grupo: o grupo nao o puxa para fora do carro
    if (!IS_CHAR_IN_ANY_CAR(r)) CLEAR_ACTOR_TASK(r);
    SET_CHAR_STAY_IN_CAR_WHEN_JACKED(r, true);   // eu nao consigo tirar ele do volante: entro como passageiro
    EngGuardStart(car, 2500);   // V163: nao mexer no motor (opcao)
    if (g_partnerDriverNoEngine && s_engCar == car) { s_engDriverRef = r; s_engHoldMs = 0; }   // V221
    PdTryEnter(r, car);
    s_pdEnterCdMs = 3500;
    s_pdPlayerEnterCdMs = 0;
}

static void PdDriveTo(int car, CVector dest, float speed, DrivingMode mode)
{
    if (!g_partnerDriverNoEngine) SET_CAR_ENGINE_OPERATION(car, true);   // V163: com a opcao ligada nao mexe no motor
    SET_CAR_TRAFFIC_BEHAVIOUR(car, mode);
    SET_CAR_MAX_SPEED(car, speed);
    CAR_DRIVE_TO(car, dest.x, dest.y, dest.z);
}

static void PdSiren(int car, bool on)
{
    if (on == s_pdSirenOn) return;
    ENABLE_CAR_SIREN(car, on);
    s_pdSirenOn = on;
}

// Encerra a patrulha. exitCar = true: freia e o parceiro desce e volta ao grupo; false: so devolve ao grupo.
static void PdEnd(bool exitCar, int cooldownMs)
{
    const int r = s_patrolDriverRef;
    const int car = s_pdCar;
    if (car > 0) EngGuardStart(car, 4000);   // V163: ele vai descer: o motor fica como estava
    PdManualRelease(car);   // V135: se estava no modo manual, devolve o status da viatura a IA
    fileLog->Log("Partners: patrulha encerrada (exitCar=" + std::to_string(exitCar ? 1 : 0) + ", estado=" + std::to_string(s_pdState) + ")");
    if (car > 0 && CAR_DEFINED(car))
    {
        if (s_pdSirenOn) ENABLE_CAR_SIREN(car, false);
        if (exitCar && r > 0 && SafeActor(r) && IS_CHAR_IN_ANY_CAR(r))
        {
            CVector here = GetCarPosition(car);   // freia no lugar antes de o parceiro descer
            SET_CAR_MAX_SPEED(car, 4.0f);
            CAR_DRIVE_TO(car, here.x, here.y, here.z);
        }
    }
    if (r > 0 && SafeActor(r))
    {
        SET_CHAR_STAY_IN_CAR_WHEN_JACKED(r, false);
        if (exitCar && IS_CHAR_IN_ANY_CAR(r)) EXIT_CAR_AS_ACTOR(r);   // sai pela porta (animacao), nao teleporta
        WAIT(exitCar ? 2500 : 200, [r]() {
            if (!SafeActor(r) || ACTOR_DEAD(r)) return;
            if (IS_CHAR_IN_ANY_CAR(r)) return;       // ainda sentado (ex.: banco de passageiro): o grupo cuida
            CLEAR_ACTOR_TASK(r);
            PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), r);
        });
    }
    s_patrolDriverRef = -1;
    s_pdState = PD_NONE;
    s_pdMode = PM_NONE;
    s_pdCar = -1;
    s_pdStateMs = 0;
    s_pdCmdMs = 0;
    s_pdStuckMs = 0;
    s_pdOutMs = 0;
    s_pdHasDest = false;
    s_pdWpIgnoreValid = false;
    s_pdDestAgeMs = 0;
    s_pdChaseRef = -1;
    s_pdSirenOn = false;
    s_pdStay = false;           // V137
    s_pdCalled = false;
    s_pdBoardProgMs = 0;
    s_pdArmed = false;          // so volta a assumir o volante depois que eu me afastar da viatura e chegar de novo
    if (car > 0 && s_engCar == car) { s_engTailMs = 4000; if (s_engGraceMs < 4000) s_engGraceMs = 4000; if (r > 0) s_engDriverRef = r; s_engHoldMs = 0; }   // V165: guarda a cauda (ele descendo); V221: espera ele sair
    s_pdCooldownMs = cooldownMs;
}

// V137: eu desci da viatura com "ficar na viatura" ligado: o motorista freia, continua sentado no volante e espera. Ele so desce quando
// eu der 2 cliques no widget de seguir (fora da viatura) ou entra de novo comigo quando eu voltar como passageiro.
static void PdPark(int car)
{
    s_pdState = PD_WAIT_PLAYER;
    s_pdStay = true;
    s_pdStateMs = 0;
    s_pdOutMs = 0;
    s_pdMode = PM_NONE;
    s_pdHasDest = false;
    s_pdStuckMs = 0;
    s_pdCmdMs = 0;
    s_pdArmed = false;
    PdSiren(car, false);
    if (car > 0 && CAR_DEFINED(car))
    {
        const CVector here = GetCarPosition(car);
        PdDriveTo(car, here, 4.0f, DrivingMode::AvoidCars);   // freia no lugar
    }
    if (s_patrolDriverRef > 0 && SafeActor(s_patrolDriverRef)) SET_CHAR_STAY_IN_CAR_WHEN_JACKED(s_patrolDriverRef, true);
    fileLog->Log("Partners: jogador desceu - motorista fica na viatura (experimental)");
}

// V165: rede de seguranca da "1a vez eu expulsei o motorista". Se mesmo assim eu acabar NO VOLANTE da viatura do motorista (porque a
// protecao falhou), o jogo ja soltou ele do carro: eu passo para o banco de passageiro (warp) e ele volta a entrar no volante.
static bool PdRecoverWheel(int pl, int car, int r)
{
    if (r <= 0 || !SafeActor(r) || ACTOR_DEAD(r) || !IS_CHAR_IN_ANY_CAR(pl) || ACTOR_USED_CAR(pl) != car) return false;
    if (GET_DRIVER_OF_CAR(car) != pl) return false;
    const int sx = PdPickPassengerSeat(car);
    if (sx < 0) return false;
    WARP_CHAR_INTO_CAR_AS_PASSENGER(pl, car, sx);
    SET_CHAR_STAY_IN_CAR_WHEN_JACKED(r, true);
    s_pdState = PD_BOARDING;
    s_pdStateMs = 0;
    s_pdEnterCdMs = 0;
    s_pdSincePassOrderMs = 0;
    s_pdCalled = true;
    s_pdStay = true;
    fileLog->Log("Partners: eu peguei o volante antes do motorista - passei para o banco " + std::to_string(sx) + " e ele volta ao volante");
    PdTryEnter(r, car);
    return true;
}

// V166: ha algum parceiro (P3/P4...) a pe, perto e que ainda DEVE entrar nesta viatura? Enquanto houver, o motorista NAO sai andando
// (antes a patrulha comecava no mesmo instante em que eu sentava de passageiro; o carro ia embora e o P3/P4 ficavam parados na rua).
static bool PdPartnersStillBoarding(int car, int driverRef)
{
    if (g_partnersWaiting || g_partnerNoAutoEnter) return false;
    if (car <= 0 || !CAR_DEFINED(car) || IS_CAR_DEAD(car)) return false;
    const int maxPass = CAR_MAX_PASSENGERS(car);
    bool seatFree = false;
    for (int sx = 0; sx < maxPass && sx < 8; sx++)
        if (CAR_PASSENGER_SEAT_FREE(car, sx)) { seatFree = true; break; }
    if (!seatFree) return false;
    const CVector cpos = GetCarPosition(car);
    for (auto* ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
        const int r = ped->ref;
        if (r == driverRef || IsDrivePartner(r) || ACTOR_DEAD(r) || ped->flags.isInconcious) continue;
        if (IS_CHAR_IN_ANY_CAR(r)) continue;
        if (s_postureSuspendMs[r] > 0 || s_holdStill.count(r) || s_combatTarget.count(r)) continue;
        const float d = (float)distanceBetweenPoints(GetPedPositionWithOffset(r, CVector(0, 0, 0)), cpos);
        if (d < 150.0f) return true;   // V166: qualquer distancia razoavel (antes 45 m)
    }
    return false;
}
static int s_pdBoardGateMs = 0;

static void UpdatePartnerPatrolDriver()
{
    const int dt = menuSZK ? g_deltaTime : 50;
    if (s_pdCooldownMs > 0) s_pdCooldownMs -= dt;
    s_pdAccumMs += dt;
    if (s_pdAccumMs < 250) return;
    const int win = s_pdAccumMs;
    s_pdAccumMs = 0;
    s_pdStateMs += win;
    if (s_pdEnterCdMs > 0) s_pdEnterCdMs -= win;
    if (s_pdPlayerEnterCdMs > 0) s_pdPlayerEnterCdMs -= win;

    if (s_pdState == PD_NONE && g_partnerDriverRole == 0) return;   // desligado e sem patrulha: custo zero

    const int pl = GET_PLAYER_ACTOR(0);
    if (pl <= 0 || !ACTOR_DEFINED(pl)) return;
    const bool plInCar = IS_CHAR_IN_ANY_CAR(pl);
    const int plCar = plInCar ? ACTOR_USED_CAR(pl) : -1;

    // ------------------------------------------------------------------ sem patrulha
    // V169: o motorista NAO assume mais o volante sozinho quando eu chego perto da viatura (e eu tambem nao entro sozinho como
    // passageiro). Ele so entra quando eu mando: 2 cliques no widget de seguir (SendDriverToRadioVehicle) ou widget volante
    // (SendDriverToVehicle). Eu so entro quando eu clico no widget de carro do jogo (botao padrao) ou no volante.
    if (s_pdState == PD_NONE)
    {
        if (plInCar) s_pdArmed = false;
        return;
    }

    // ------------------------------------------------------------------ patrulha em andamento: valida tudo
    const int r = s_patrolDriverRef;
    const int car = s_pdCar;
    if (r <= 0 || !SafeActor(r) || ACTOR_DEAD(r) || !Partners::IsPartner(r) || car <= 0 || !CAR_DEFINED(car) || IS_CAR_DEAD(car))
    {
        PdEnd(false, 5000);
        return;
    }
    if (g_partnerDriverRole == 0) { PdEnd(true, 0); return; }   // desliguei no menu
    {
        // V162: troquei o motorista no seletor (P2/P3/P4): o atual desce e volta ao grupo; o novo assume quando eu chegar perto / pelo volante
        auto itR = s_partnerRole.find(r);
        if (itR == s_partnerRole.end() || itR->second != g_partnerDriverRole) { PdEnd(true, 0); return; }
    }
    const int drv = GET_DRIVER_OF_CAR(car);

    // ------------------------------------------------------------------ indo para o volante
    if (s_pdState == PD_BOARDING)
    {
        if (drv == r) { s_pdState = PD_WAIT_PLAYER; s_pdStateMs = 0; s_pdOutMs = 0; return; }
        if (drv == pl && PdRecoverWheel(pl, car, r)) return;                 // V165: eu peguei o volante antes dele: volto para o banco de passageiro
        if (drv > 0) { PdEnd(false, 6000); return; }                         // alguem (eu) pegou o volante antes
        if (s_pdStateMs > (s_pdCalled ? 90000 : 30000)) { PdEnd(false, 8000); return; }   // nao conseguiu entrar
        const double plDist = distanceBetweenPoints(GetPlayerPosition(), GetCarPosition(car));
        if (!s_pdCalled && !plInCar && plDist > 40.0) { PdEnd(false, 3000); return; }
        if (plInCar && plCar != car) { PdEnd(false, 6000); return; }          // V138: entrei em outro carro: ele NAO vai atras em outro veiculo

        // V137: reenvia a ordem de entrar com cooldown (se ele estiver sentado em outro banco, desce primeiro)
        if (s_pdEnterCdMs <= 0)
        {
            PdTryEnter(r, car);
            s_pdEnterCdMs = 3500;
        }
        // V137: "as vezes eles nao entravam": se ele esta a pe, perto e ha 7 s nao chega mais perto (porta travada, tarefa perdida,
        // preso em algo), coloca ele no volante direto (warp). So com o banco do motorista vazio e a menos de 30 m.
        if (!IS_CHAR_IN_ANY_CAR(r))
        {
            const CVector pp = GetPedPositionWithOffset(r, CVector(0, 0, 0));
            const float dcar = (float)distanceBetweenPoints(pp, GetCarPosition(car));
            if (dcar < s_pdBoardBestDist - 0.6f) { s_pdBoardBestDist = dcar; s_pdBoardProgMs = 0; }
            else s_pdBoardProgMs += win;
            if (s_pdBoardProgMs >= 7000 && dcar < 30.0f && drv <= 0)
            {
                WARP_CHAR_INTO_CAR(r, car);
                s_pdBoardProgMs = 0;
                s_pdEnterCdMs = 3500;
                fileLog->Log("Partners: motorista nao conseguiu entrar a pe - colocado no volante (warp), dist=" + std::to_string((int)dcar) + " m");
            }
        }
        else s_pdBoardProgMs = 0;

        // V169: nunca manda eu entrar sozinho; eu entro quando clicar no widget de carro do jogo ou no volante
        return;
    }

    // ------------------------------------------------------------------ no volante, esperando eu entrar como passageiro
    if (s_pdState == PD_WAIT_PLAYER)
    {
        if (drv == pl && PdRecoverWheel(pl, car, r)) return;                 // V165: eu jackeei o motorista: desfaz
        if (drv != r) { PdEnd(false, 6000); return; }
        if (plInCar && plCar == car)
        {
            s_pdState = PD_ACTIVE;
            s_pdStateMs = 0;
            s_pdOutMs = 0;
            s_pdMode = PM_NONE;
            s_pdBoardGateMs = 0;   // V166
            s_pdHasDest = false;
            s_pdStuckMs = 0;
            s_pdCmdMs = 100000;
            s_pdStay = false;       // V137: a espera acabou
            s_pdCalled = false;
            fileLog->Log("Partners: jogador entrou como passageiro, patrulha iniciada");
            return;
        }
        if (plInCar) { PdEnd(true, 6000); return; }                          // entrei em outro carro
        SET_CHAR_STAY_IN_CAR_WHEN_JACKED(r, true);                           // reaplica: eu nao tiro ele do volante
        if (s_pdStay) return;                                                // V138: parado/chamado pelo volante: NUNCA me forca a entrar
        // V169: nunca manda eu entrar sozinho (so widget de carro do jogo / volante)
        if (s_pdStay) return;                                                // V137: parado na viatura: fica ate eu entrar (ou 2 cliques no widget)
        if (distanceBetweenPoints(GetPlayerPosition(), GetCarPosition(car)) > 25.0) s_pdOutMs += win; else s_pdOutMs = 0;
        if (s_pdOutMs > 6000 || s_pdStateMs > 90000) PdEnd(true, 10000);     // me afastei / nao entrei: desce e volta ao grupo
        return;
    }

    // ------------------------------------------------------------------ PD_ACTIVE: patrulhando
    if (drv != r) { PdEnd(false, 6000); return; }                            // ele saiu / foi tirado do volante
    if (!plInCar || plCar != car)
    {
        PdManualRelease(car);   // V135: nao deixa a viatura obedecer o meu controle enquanto eu estou a pe
        s_pdOutMs += win;
        if (s_pdOutMs >= 1200)
        {
            if (g_partnerStayInCar && !plInCar) PdPark(car);                             // V137 experimental: ele continua na viatura
            else PdEnd(true, 0);                                             // eu desci: ele para, desce e segue a pe
        }
        return;
    }
    s_pdOutMs = 0;

    const CVector cpos = GetCarPosition(car);
    const float speed = CAR_SPEED(car);

    // V135: MODO MANUAL. O parceiro fica sentado no volante e EU controlo a viatura do banco de passageiro: nenhuma ordem de
    // direcao da IA (patrulha, GPS da ocorrencia, destino do mapa, perseguicao). O status STATUS_PLAYER e mantido todo frame
    // por UpdatePartnerManualDrive. Se eu voltar para o Automatico no menu, a IA reassume na hora (patrulha/ocorrencia/mapa).
    // V139: modo AMBOS (2): se ha destino (perseguicao, GPS da ocorrencia ou local marcado no radar) a IA dirige; sem nada marcado,
    // quem dirige sou EU (modo Jogador). Modo 1 = sempre Jogador; modo 0 = sempre IA.
    bool wantManual = (g_partnerDriverMode == 1);
    if (g_partnerDriverMode == 2)
    {
        bool hasDest = PdFindChaseSuspect(cpos) != nullptr;
        if (!hasDest && g_onACallout && !g_calloutReached && g_activeCalloutPosValid) hasDest = true;
        if (!hasDest)
        {
            float ax = 0, ay = 0, az = 0;
            if (GpsAutoRoute::GetMapTargetPos(ax, ay, az) &&
                !(s_pdWpIgnoreValid && distanceBetweenPoints(CVector(ax, ay, az), s_pdWpIgnore) < 5.0))
                hasDest = true;
        }
        wantManual = !hasDest;
    }
    // V176: os metodos 0 (parado) e 2 (IA guiada) nao escrevem o status da viatura, entao nao dependem do offset do status
    const bool methodNeedsStatus = (g_partnerManualMethod == 1 || g_partnerManualMethod == 3);
    if (wantManual && !(s_pdManualUnavailable && methodNeedsStatus))
    {
        if (!s_pdManualActive)
        {
            const int method = g_partnerManualMethod;
            bool okStart = true;
            if (methodNeedsStatus)
            {
                unsigned char* sb = PdStatusByte(car);
                if (!sb)
                {
                    s_pdManualUnavailable = true;   // offset nao confere neste jogo: nao escreve nada, segue no automatico
                    okStart = false;
                    fileLog->Log("Partners: modo manual INDISPONIVEL (byte de status da viatura nao confere) - usando automatico");
                    /* V159: mensagem do parceiro motorista removida */ (void)0;
                }
                else PdWriteStatus(sb, kPdStatusPlayer);
            }
            if (okStart)
            {
                s_pdManualActive = true;
                s_pdManualMethodActive = method;
                s_pdManualRewrites = 0;
                s_pdMode = PM_NONE;
                s_pdHasDest = false;
                s_pdStuckMs = 0;
                s_pdGuideSpeed = fabsf(speed);
                s_pdGuideOrderMs = 100000;
                // V195 metodo 0: NENHUMA ordem de direcao. Antes mandava CAR_DRIVE_TO para a propria posicao da viatura (1 m/s): a IA
                // tentava "chegar" nesse ponto e manobrava / dava re sozinha. So freia (uma vez) se a viatura ainda esta andando.
                if (method == 0 && CAR_SPEED(car) > 3.0f) PdDriveTo(car, cpos, 1.0f, AvoidCars);
                fileLog->Log("Partners: modo manual ATIVO metodo " + std::to_string(method) + " (viatura " + std::to_string(car) + ")");
                /* V159: mensagem do parceiro motorista removida */ (void)0;
            }
        }
        if (s_pdManualActive) return;
    }
    else if (s_pdManualActive)
    {
        // voltei para o automatico no menu: devolve a viatura a IA e manda uma ordem nova agora
        PdManualRelease(car);
        s_pdMode = PM_NONE;
        s_pdCmdMs = 100000;
        s_pdHasDest = false;
        s_pdStuckMs = 0;
    }

    // V166: espera os outros parceiros embarcarem antes de sair (so no comeco da patrulha, ate 10 s). Nenhuma ordem de direcao e enviada
    // enquanto isso, entao a viatura continua parada.
    if (s_pdMode == PM_NONE && s_pdStateMs < 22000 && s_pdBoardGateMs < 20000 && PdPartnersStillBoarding(car, r))
    {
        if (s_pdBoardGateMs == 0) fileLog->Log("Partners: motorista aguardando os outros parceiros entrarem na viatura " + std::to_string(car));
        s_pdBoardGateMs += win;
        return;
    }
    if (s_pdBoardGateMs > 0 && s_pdMode == PM_NONE && s_pdStateMs < 22000) fileLog->Log("Partners: parceiros embarcaram (ou tempo esgotado) - patrulha liberada");

    // Escolhe o modo: perseguicao > GPS da ocorrencia > ocorrencia no local (parado) > patrulha
    int mode = PM_PATROL;
    float wpX = 0, wpY = 0, wpZ = 0;
    Vehicle* suspect = PdFindChaseSuspect(cpos);
    if (suspect)
        mode = PM_CHASE;
    else if (g_onACallout)
    {
        if (g_calloutReached) mode = PM_HOLD;
        else if (g_activeCalloutPosValid) mode = PM_CALLOUT;
    }
    // V134d: destino que EU marquei no mapa (so quando nao ha perseguicao/ocorrencia em andamento)
    if (mode == PM_PATROL)
    {
        if (GpsAutoRoute::GetMapTargetPos(wpX, wpY, wpZ))
        {
            if (!(s_pdWpIgnoreValid && distanceBetweenPoints(CVector(wpX, wpY, wpZ), s_pdWpIgnore) < 5.0))
                mode = PM_WAYPOINT;
        }
        else
            s_pdWpIgnoreValid = false;   // o destino sumiu: o proximo que eu marcar volta a valer
    }

    if (mode != s_pdMode)
    {
        const int prev = s_pdMode;
        s_pdMode = mode;
        s_pdCmdMs = 100000;       // manda o comando novo agora
        s_pdStuckMs = 0;
        if (mode == PM_CHASE)        /* V159: mensagem do parceiro motorista removida */ (void)0;
        else if (mode == PM_CALLOUT) /* V159: mensagem do parceiro motorista removida */ (void)0;
        else if (mode == PM_WAYPOINT) /* V159: mensagem do parceiro motorista removida */ (void)0;
        else if (mode == PM_PATROL && prev != PM_PATROL) /* V159: mensagem do parceiro motorista removida */ (void)0;
        if (mode != PM_PATROL) s_pdHasDest = false;
    }
    s_pdCmdMs += win;
    if (mode != PM_HOLD && speed < 1.0f) s_pdStuckMs += win; else s_pdStuckMs = 0;

    switch (mode)
    {
    case PM_PATROL:
    {
        PdSiren(car, false);
        s_pdDestAgeMs += win;
        const bool needDest = !s_pdHasDest || distanceBetweenPoints(cpos, s_pdDest) < 40.0 || s_pdStuckMs >= 7000 || s_pdDestAgeMs > 90000;
        if (needDest)
        {
            CVector d(0, 0, 0);
            if (!PdPickPatrolDest(cpos, d)) d = GetCarPositionWithOffset(car, CVector(0, 120.0f, 0));
            s_pdDest = d;
            s_pdHasDest = true;
            s_pdDestAgeMs = 0;
            s_pdStuckMs = 0;
            s_pdCmdMs = 100000;
        }
        if (s_pdCmdMs >= 6000)     // reenvia de tempos em tempos (batida / tarefa perdida)
        {
            s_pdCmdMs = 0;
            PdDriveTo(car, s_pdDest, kPdSpeedPatrol, DrivingMode::AvoidCarsObeyLights);
        }
        break;
    }
    case PM_CALLOUT:
    {
        PdSiren(car, true);
        const CVector d = g_activeCalloutPos;
        if (distanceBetweenPoints(cpos, d) > 30.0 && s_pdStuckMs >= 6000) { s_pdCmdMs = 100000; s_pdStuckMs = 0; }
        if (s_pdCmdMs >= 2500)
        {
            s_pdCmdMs = 0;
            PdDriveTo(car, d, kPdSpeedRush, DrivingMode::AvoidCars);   // segue o GPS
        }
        break;
    }
    case PM_WAYPOINT:
    {
        // vai ate o local que marquei no mapa (sem sirene); ao chegar o GPS do jogo limpa o destino e ele volta a patrulhar
        PdSiren(car, false);
        const CVector d(wpX, wpY, std::fabs(wpZ) > 0.5f ? wpZ : cpos.z);
        if (distanceBetweenPoints(d, s_pdDest) > 5.0) { s_pdDest = d; s_pdCmdMs = 100000; }   // marquei outro lugar
        // V135: chegou (a menos de 25 m, ou preso a menos de 120 m depois de 8 s - ponto fora de rua): limpa o destino do mapa
        // (se o GPS/jogo ainda nao limpou) e volta a patrulhar no proximo ciclo
        {
            const double dw = distanceBetweenPoints(cpos, d);
            if (dw < 25.0 || (dw < 120.0 && s_pdStuckMs >= 8000))
            {
                GpsAutoRoute::ClearMapTarget();
                s_pdWpIgnore = d;
                s_pdWpIgnoreValid = true;   // se o destino nao puder ser limpo, nao fica repetindo a chegada
                /* V159: mensagem do parceiro motorista removida */ (void)0;
                s_pdHasDest = false;
                s_pdStuckMs = 0;
                s_pdMode = PM_NONE;
                s_pdCmdMs = 100000;
                break;
            }
        }
        if (distanceBetweenPoints(cpos, d) > 30.0 && s_pdStuckMs >= 6000) { s_pdCmdMs = 100000; s_pdStuckMs = 0; }
        if (s_pdCmdMs >= 2500)
        {
            s_pdCmdMs = 0;
            PdDriveTo(car, d, kPdSpeedRush, DrivingMode::AvoidCars);
        }
        break;
    }
    case PM_CHASE:
    {
        PdSiren(car, true);
        const int sref = suspect->ref;
        const float sd = (float)distanceBetweenPoints(cpos, GetCarPosition(sref));
        const float sspeed = CAR_SPEED(sref);
        if (sd < 20.0f && sspeed < 3.0f)
        {
            // fugitivo parado e eu colado nele: para (nao bate); quando ele sair do carro a perseguicao acaba sozinha
            if (s_pdCmdMs >= 2500) { s_pdCmdMs = 0; PdDriveTo(car, cpos, 6.0f, DrivingMode::AvoidCars); }
        }
        else if (s_pdCmdMs >= 1200 || sref != s_pdChaseRef)
        {
            s_pdCmdMs = 0;
            s_pdChaseRef = sref;
            const float vmax = kPdSpeedRush;
            if (!g_partnerDriverNoEngine) SET_CAR_ENGINE_OPERATION(car, true);   // V163
            SET_CAR_TRAFFIC_BEHAVIOUR(car, DrivingMode::AvoidCars);
            SET_CAR_MAX_SPEED(car, vmax);
            CAR_FOLLOW_CAR(car, sref, 5.0f);
        }
        break;
    }
    case PM_HOLD:
    default:
    {
        // ocorrencia no local: fica parado ate acabar (ou ate eu descer)
        if (s_pdCmdMs >= 3000) { s_pdCmdMs = 0; PdDriveTo(car, cpos, 4.0f, DrivingMode::AvoidCars); }
        break;
    }
    }
}

// V137: widget volante. Manda o parceiro-motorista para o banco do motorista da minha ultima viatura (ou da viatura mais perto, se
// eu nunca entrei em nenhuma). Ele fica la ate eu entrar como passageiro.
bool Partners::SendDriverToVehicle()
{
    if (!g_partnerWheelWidgetEnabled) return false;   // V161: widget volante desativado no menu
    if (g_partnerDriverRole < 2 || g_partnerDriverRole > 4)
    {
        /* V159: mensagem do parceiro motorista removida */ (void)0;
        return false;
    }
    Ped* dp = PdFindDriverPartner();
    if (!dp)
    {
        /* V159: mensagem do parceiro motorista removida */ (void)0;
        return false;
    }
    const int pl = GET_PLAYER_ACTOR(0);
    if (pl <= 0 || !ACTOR_DEFINED(pl) || IS_CHAR_IN_ANY_CAR(pl)) return false;   // o widget chama o motorista com eu a pe

    // V138: o motorista ja esta sentado no volante esperando: o clique so manda EU entrar como passageiro (ele nao faz nada)
    if (s_pdState == PD_WAIT_PLAYER && s_patrolDriverRef == dp->ref && s_pdCar > 0 && CAR_DEFINED(s_pdCar) && GET_DRIVER_OF_CAR(s_pdCar) == dp->ref)
    {
        s_pdPlayerEnterCdMs = 0;
        PdSendPlayerAsPassenger(pl, s_pdCar, true);
        return true;
    }

    int car = -1;
    if (s_lastPlayerCarRef > 0 && CAR_DEFINED(s_lastPlayerCarRef) && !IS_CAR_DEAD(s_lastPlayerCarRef) && CAR_MAX_PASSENGERS(s_lastPlayerCarRef) >= 1)
    {
        const int d = GET_DRIVER_OF_CAR(s_lastPlayerCarRef);
        if (d <= 0 || d == dp->ref) car = s_lastPlayerCarRef;   // viatura salva: vale mesmo que haja outra mais perto
    }
    if (car <= 0) car = PdFindCarForCall(GetPlayerPosition(), 80.0f);
    if (car <= 0)
    {
        /* V159: mensagem do parceiro motorista removida */ (void)0;
        return false;
    }

    if (s_pdState != PD_NONE)
    {
        if (s_pdCar == car && s_patrolDriverRef == dp->ref) return true;   // ja esta indo / ja esta la
        PdEnd(false, 0);                                                    // era outra viatura: recomeca
    }
    if (ACTOR_DEAD(dp->ref) || dp->flags.isInconcious) return false;
    s_pdCooldownMs = 0;
    PdBeginBoarding(dp, car, true);
    if (GET_DRIVER_OF_CAR(car) == dp->ref)
    {
        // ja estava no volante dessa viatura: so eu entro de passageiro
        s_pdState = PD_WAIT_PLAYER;
        s_pdPlayerEnterCdMs = 0;
        PdSendPlayerAsPassenger(pl, car, true);
        return true;
    }
    fileLog->Log("Partners: widget volante - motorista P" + std::to_string(g_partnerDriverRole) + " ref=" + std::to_string(dp->ref) +
                 " vai para a viatura " + std::to_string(car));
    return true;
}

// V137: tem motorista esperando na viatura (parado ou indo para ela por causa do widget volante)?
bool Partners::HasParkedDriver()
{
    return s_patrolDriverRef > 0 && s_pdStay && (s_pdState == PD_WAIT_PLAYER || s_pdState == PD_BOARDING);
}

// V137: 2 cliques no widget de seguir (fora da viatura): o motorista desce e volta a me seguir
void Partners::ReleaseParkedDriver()
{
    if (!HasParkedDriver()) return;
    PdEnd(s_pdState == PD_WAIT_PLAYER, 0);
}

bool Partners::HasDriverPartner()
{
    return g_partnerDriverRole >= 2 && g_partnerDriverRole <= 4 && PdFindDriverPartner() != nullptr;
}

// V159: tem motorista atribuido, vivo e FORA de qualquer veiculo (a pe, me seguindo)?
bool Partners::HasDriverOnFoot()
{
    if (g_partnerDriverRole < 2 || g_partnerDriverRole > 4) return false;
    Ped* dp = PdFindDriverPartner();
    if (!dp || !SafeActor(dp->ref)) return false;
    if (ACTOR_DEAD(dp->ref) || dp->flags.isInconcious) return false;
    return !IS_CHAR_IN_ANY_CAR(dp->ref);
}

// V159: 2 cliques no seguir (eu a pe, motorista a pe): o motorista vai para a viatura do RADIO (g_lastPlayerVehicle = a ultima em que
// eu entrei, em qualquer distancia). Se ainda nao ha, vai para a viatura mais perto de mim (ate 10 m).
bool Partners::SendDriverToRadioVehicle()
{
    if (g_partnerDriverRole < 2 || g_partnerDriverRole > 4) return false;
    Ped* dp = PdFindDriverPartner();
    if (!dp || !SafeActor(dp->ref) || ACTOR_DEAD(dp->ref) || dp->flags.isInconcious) return false;
    if (IS_CHAR_IN_ANY_CAR(dp->ref)) return false;
    const int pl = GET_PLAYER_ACTOR(0);
    if (pl <= 0 || !ACTOR_DEFINED(pl) || IS_CHAR_IN_ANY_CAR(pl)) return false;

    int car = -1;
    if (g_lastPlayerVehicle > 0 && CAR_DEFINED(g_lastPlayerVehicle) && !IS_CAR_DEAD(g_lastPlayerVehicle) &&
        CAR_MAX_PASSENGERS(g_lastPlayerVehicle) >= 1)
    {
        const int d = GET_DRIVER_OF_CAR(g_lastPlayerVehicle);
        if (d <= 0 || d == dp->ref) car = g_lastPlayerVehicle;      // veiculo do radio: vale em qualquer distancia
    }
    if (car <= 0 && s_lastPlayerCarRef > 0 && CAR_DEFINED(s_lastPlayerCarRef) && !IS_CAR_DEAD(s_lastPlayerCarRef) && CAR_MAX_PASSENGERS(s_lastPlayerCarRef) >= 1)
    {
        const int d2 = GET_DRIVER_OF_CAR(s_lastPlayerCarRef);
        if (d2 <= 0 || d2 == dp->ref) car = s_lastPlayerCarRef;     // V170: minha ultima viatura (o radio pode estar sem veiculo)
    }
    if (car <= 0) car = PdFindCarForCall(GetPlayerPosition(), 25.0f);   // ainda nao entrei em nenhum: o mais perto, ate 25 m
    if (car <= 0) return false;

    if (s_pdState != PD_NONE)
    {
        if (s_pdCar == car && s_patrolDriverRef == dp->ref) return true;   // ja esta indo / ja esta la
        return false;                                                       // ja ocupado com outra viatura: nao reinicia
    }
    s_pdCooldownMs = 0;
    PdBeginBoarding(dp, car, true);
    if (GET_DRIVER_OF_CAR(car) == dp->ref) s_pdState = PD_WAIT_PLAYER;
    fileLog->Log("Partners: 2 cliques - motorista ref=" + std::to_string(dp->ref) + " vai para a viatura " + std::to_string(car));
    return true;
}

// V161: botao padrao de entrar no carro do jogo = SEMPRE entro como PASSAGEIRO quando o veiculo tem um parceiro no volante
// (igual ao widget volante do mod). Nunca tira o motorista. Sempre ativo (nao e mais opcao do menu).
// Como detecta que estou entrando como MOTORISTA:
//  1) tarefa nativa ENTRAR COMO MOTORISTA (tipo 701) do jogador mirando justamente o carro do parceiro (64 bits, sonda segura); ou
//  2) opcode 09DE (is_char_getting_in_to_a_car) com um carro de parceiro a menos de 8 m (nao vale ate 12 s depois de o mod mandar
//     eu entrar de passageiro, para nao reemitir por cima).
// Rede de seguranca: enquanto eu estou a pe perto, o parceiro no volante fica com "nao sair se for roubado" (jacked) ligado, entao
// mesmo que a deteccao falhe o jogo nao tira ele do volante.
// Custo: sem parceiro no volante perto de mim nao faz nada alem de uma varredura leve a cada 50 ms.
static void UpdatePartnerDefaultEnter()
{
    static int s_accumMs = 0;
    static int s_cdMs = 0;
    static int s_protMs = 0;
    const int dt = menuSZK ? g_deltaTime : 50;
    if (s_cdMs > 0) s_cdMs -= dt;
    if (s_pdSincePassOrderMs < 100000) s_pdSincePassOrderMs += dt;
    s_accumMs += dt;
    if (s_accumMs < 16) return;   // V213: a cada frame (antes 50 ms): reage antes de eu abrir a porta do motorista
    const int step = s_accumMs;
    s_accumMs = 0;
    if (s_protMs > 0) s_protMs -= step;
    if (g_allPartners.empty()) return;

    const int pl = GET_PLAYER_ACTOR(0);
    if (pl <= 0 || !ACTOR_DEFINED(pl) || IS_CHAR_IN_ANY_CAR(pl)) return;

    // carros com parceiro NO VOLANTE perto de mim
    const CVector ppos = GetPlayerPosition();
    struct DrvCar { int car; int drv; float d; };
    DrvCar cars[6];
    int nCars = 0;
    for (auto* ped : g_allPartners)
    {
        if (nCars >= 6) break;
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref) || ACTOR_DEAD(ped->ref)) continue;
        if (!IS_CHAR_IN_ANY_CAR(ped->ref)) continue;
        const int car = ACTOR_USED_CAR(ped->ref);
        if (car <= 0 || !CAR_DEFINED(car) || IS_CAR_DEAD(car)) continue;
        if (GET_DRIVER_OF_CAR(car) != ped->ref) continue;               // so quem esta NO VOLANTE
        const float d = (float)distanceBetweenPoints(ppos, GetCarPosition(car));
        if (d > 30.0f) continue;   // V213: antes 12 m
        cars[nCars++] = { car, ped->ref, d };
    }
    // V164: o carro do motorista que AINDA ESTA EMBARCANDO tambem conta. Antes so valia com ele ja sentado: se eu tocasse no icone do
    // carro enquanto ele entrava (comum no helicoptero, que demora mais), o banco do motorista ainda estava vazio e eu pegava o volante,
    // o que cancelava a entrada dele (parecia que eu "expulsava" o motorista). Na 2a vez ele ja estava sentado e funcionava.
    if (s_pdState != PD_NONE && s_patrolDriverRef > 0 && s_pdCar > 0 && nCars < 6 &&
        SafeActor(s_patrolDriverRef) && !ACTOR_DEAD(s_patrolDriverRef) && CAR_DEFINED(s_pdCar) && !IS_CAR_DEAD(s_pdCar))
    {
        bool already = false;
        for (int i = 0; i < nCars; i++) if (cars[i].car == s_pdCar) { already = true; break; }
        if (!already)
        {
            const float d = (float)distanceBetweenPoints(ppos, GetCarPosition(s_pdCar));
            if (d <= 40.0f) cars[nCars++] = { s_pdCar, s_patrolDriverRef, d };   // V213: antes 15 m. Motorista EMBARCANDO ja e protegido
        }
    }
    if (nCars == 0) return;

    // V213: NAO usar o flag nativo bDontDragMeOutCar: com ele o proprio jogo esconde o ICONE de entrar naquele carro (so dava para entrar pelo
    // widget volante). Aqui so reaplica o "ficar no carro se roubado" (nao esconde o icone) e troca a minha entrada por passageiro.
    if (s_protMs <= 0)
    {
        s_protMs = 250;
        for (int i = 0; i < nCars; i++) SET_CHAR_STAY_IN_CAR_WHEN_JACKED(cars[i].drv, true);   // rede de seguranca
    }
    if (s_cdMs > 0) return;

    int bestCar = -1;
    // 1) a tarefa nativa "entrar como motorista" do jogador aponta para o carro do parceiro
    if (menuSZK)
    {
        void* cped = (void*)GetPedFromRef(pl);
        void* tgt = PassengerTouch::GetEnterAsDriverTarget(cped);
        if (tgt)
        {
            for (int i = 0; i < nCars; i++)
            {
                if ((void*)GetVehicleFromRef(cars[i].car) == tgt) { bestCar = cars[i].car; break; }
            }
        }
    }
    // 2) opcode 09DE (o mod nao reemite por cima de uma entrada de passageiro que ele mesmo mandou)
    // V213: a janela caiu de 12 s para 3,5 s (antes, se eu tinha acabado de entrar de passageiro e tocava de novo no icone, o 09DE era
    // ignorado por 12 s e eu pegava o volante). Mantem uma janela curta so para nao reemitir por cima da minha propria ordem de passageiro.
    if (bestCar <= 0 && s_pdSincePassOrderMs >= 3500 && IS_CHAR_GETTING_IN_TO_A_CAR(pl))
    {
        float bestD = 14.0f;   // V213: antes 10 m
        for (int i = 0; i < nCars; i++)
            if (cars[i].d < bestD) { bestD = cars[i].d; bestCar = cars[i].car; }
    }
    if (bestCar <= 0) return;

    s_cdMs = 250;   // V213: antes 1000 ms (um 2o toque no icone dentro de 1 s ja pegava o volante)
    // V162/V164: troca a ordem de entrar como motorista por passageiro no banco escolhido (Banco do jogador / banco da funcao do motorista)
    if (PdOrderPlayerPassenger(pl, bestCar, true))
    {
        fileLog->Log("Partners: botao padrao de entrar - entrando como passageiro (carro " + std::to_string(bestCar) + ")");
        return;
    }
    CLEAR_ACTOR_TASK(pl);   // sem banco livre: cancela a entrada (senao eu tiraria o motorista do volante)
}

// V165: PASSAGEIROS ENTRAM JUNTO COMIGO. Com eu dentro de uma viatura cujo MOTORISTA e um parceiro, todo outro parceiro (P3, P4...) que
// continue a pe tem que embarcar. O embarque por funcao (BoardPartnersByRole) depende de varias condicoes (esperando, segurado perto da
// viatura, grupo...) e o P3 ficava parado. Este vigia nao depende delas: com o parceiro a pe ha 2,5 s com eu ja dentro, manda ele entrar
// no banco da funcao dele (P3 = banco de tras; se ocupado, o primeiro livre); a cada 4 s repete; com 12 s e a menos de 35 m coloca ele no
// banco (warp) para nao ficar parado de jeito nenhum. Nao age se estiver esperando (esperar), revistando, mirando, combatendo ou se
// "Desativar entrada automatica" estiver ligado.
static std::map<int, int> s_raOnFootMs;     // parceiro -> ms a pe com eu dentro da viatura
static std::map<int, int> s_raOrderCdMs;    // parceiro -> ms ate poder mandar de novo
static std::map<int, int> s_raSeat;         // parceiro -> banco da ultima ordem
static std::map<int, int> s_raSeatAgeMs;    // parceiro -> idade da ultima ordem
static std::map<int, bool> s_raRunning;     // V169: parceiro ja recebeu a ordem de correr ate a porta
static std::map<int, int> s_raGoCd;         // V170: cooldown da ordem de correr (separado da ordem de entrar)
static std::map<int, int> s_raFixCd;        // V170: cooldown de tirar parceiro do banco errado

static bool s_raFollowForced = false;   // V166: o "seguir" automatico ja foi feito nesta entrada na viatura
static void s_raFollowForcedReset() { s_raFollowForced = false; }
static std::map<int, std::string> s_raWhy;   // V166: ultimo motivo logado por parceiro (diagnostico; so loga quando muda)
static std::string s_raWhyGlobal;
static void RaWhy(int r, const std::string& why)
{
    std::string& last = (r > 0) ? s_raWhy[r] : s_raWhyGlobal;
    if (last == why) return;
    last = why;
    fileLog->Log(std::string("Partners: embarque diag ") + (r > 0 ? ("ref=" + std::to_string(r) + " ") : std::string("")) + why);
}

static void UpdatePartnerRideAlong()
{
    static int s_acc = 0;
    const int dt = menuSZK ? g_deltaTime : 50;
    s_acc += dt;
    if (s_acc < 250) return;
    const int win = s_acc;
    s_acc = 0;

    // V168: antes (V166) isto SO rodava com "Selecionar motorista" ligado; com ele desligado os parceiros nao entravam na viatura
    // quando EU dirigia (na V119 entravam). Agora roda sempre: eu dirigindo OU motorista parceiro.

    const int pl = GET_PLAYER_ACTOR(0);
    int car = -1, drv = -1;
    if (pl > 0 && ACTOR_DEFINED(pl) && IS_CHAR_IN_ANY_CAR(pl))
    {
        car = ACTOR_USED_CAR(pl);
        if (car > 0 && CAR_DEFINED(car) && !IS_CAR_DEAD(car)) drv = GET_DRIVER_OF_CAR(car);
        else car = -1;
    }
    // V166: o "esperar" do widget (g_partnersWaiting) NAO bloqueia mais: o widget de seguir alterna esperar/seguir e o jogador nao sabe em
    // qual estado esta; entrando no carro com motorista parceiro, os outros parceiros entram de qualquer jeito.
    std::string block;
    if (car <= 0) block = "jogador fora de veiculo";
    else if (drv <= 0) block = "viatura sem motorista";
    else if (drv != pl && !Partners::IsPartner(drv)) block = "motorista nao e parceiro";
    else if (g_partnersWaiting) block = "parceiros em esperar (so entram se estiverem para me seguir)";   // V169: esperar nunca entra
    else if (g_partnerNoAutoEnter) block = "entrada automatica desativada";
    else if (s_aimTargetRef > 0 || s_friskAim) block = "mirando/revistando";
    if (!block.empty())
    {
        if (car > 0) RaWhy(0, "parado: " + block);
        if (car <= 0) s_raFollowForcedReset();
        if (!s_raOnFootMs.empty()) { s_raOnFootMs.clear(); s_raOrderCdMs.clear(); s_raGoCd.clear(); s_raSeat.clear(); s_raSeatAgeMs.clear(); s_raRunning.clear(); }
        if (car <= 0) { s_raWhy.clear(); s_raWhyGlobal.clear(); }
        return;
    }
    // V166: CAUSA REAL (confirmada pelo teste): com o widget em "esperar" (g_partnersWaiting) o sistema de postura poe o parceiro parado em
    // IDLE_armed e essa animacao derruba a ordem de entrar no carro. Clicar parar + seguir resolvia. Agora, ao eu estar na viatura do motorista
    // parceiro, o mod faz sozinho o "seguir" UMA vez por entrada (tira de esperar, solta a postura e embarca por funcao, sem limite de distancia).
    // V169: removido o "seguir forcado": parceiro em esperar NAO entra no carro; so entra quem esta para me seguir.
    s_raFollowForced = true;
    RaWhy(0, std::string("ativo, motorista ref=") + std::to_string(drv) + " distancia livre" +
             (g_partnersWaiting ? " (widget em esperar: ignorado)" : "") + (g_partnerDriverMode == 1 ? " modo manual" : ""));

    const int maxPass = CAR_MAX_PASSENGERS(car);
    const CVector cpos = GetCarPosition(car);

    // V170: DONO de cada banco = parceiro vivo cuja funcao (P2=0, P3=1, P4=2) e esse banco.
    std::map<int, int> seatOwner;
    for (auto* ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref) || ACTOR_DEAD(ped->ref) || ped->flags.isInconcious) continue;
        if (IsDrivePartner(ped->ref) || ped->ref == drv) continue;
        auto itR = s_partnerRole.find(ped->ref);
        if (itR == s_partnerRole.end()) continue;
        const int sx = itR->second - 2;
        if (sx >= 0 && sx < maxPass && sx < 8) seatOwner[sx] = ped->ref;
    }
    const bool carStopped = CAR_SPEED(car) < 2.0f;

    for (auto* ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
        const int r = ped->ref;
        if (r == drv || IsDrivePartner(r) || ACTOR_DEAD(r) || ped->flags.isInconcious) continue;
        int& fixCd = s_raFixCd[r];
        if (fixCd > 0) fixCd -= win;

        if (IS_CHAR_IN_ANY_CAR(r))
        {
            s_raOnFootMs.erase(r); s_raOrderCdMs.erase(r); s_raGoCd.erase(r); s_raSeat.erase(r); s_raSeatAgeMs.erase(r); s_raWhy.erase(r); s_raRunning.erase(r);
            // V170: cada um no SEU banco. Parceiro sentado no banco de OUTRO parceiro (ladrao) ou fora do proprio banco livre sai e entra de
            // novo no banco certo (so com a viatura parada).
            if (fixCd <= 0 && carStopped && ACTOR_USED_CAR(r) == car && s_exitSettleMs.find(r) == s_exitSettleMs.end())
            {
                int cur = -1;
                for (int s2 = 0; s2 < maxPass && s2 < 8; s2++)
                    if (GET_ACTOR_HANDLE_FROM_CAR_PASSENGER_SEAT(car, s2) == r) { cur = s2; break; }
                if (cur >= 0)
                {
                    bool move = false;
                    auto ow = seatOwner.find(cur);
                    if (ow != seatOwner.end() && ow->second != r)
                    {
                        const int o = ow->second;   // o dono do banco onde estou sentado nao sou eu
                        if (SafeActor(o) && !ACTOR_DEAD(o) && distanceBetweenPoints(GetPedPositionWithOffset(o, CVector(0, 0, 0)), cpos) < 120.0) move = true;
                    }
                    else
                    {
                        auto itR = s_partnerRole.find(r);
                        const int own = (itR != s_partnerRole.end()) ? itR->second - 2 : -1;
                        if (own >= 0 && own < maxPass && own < 8 && own != cur && CAR_PASSENGER_SEAT_FREE(car, own)) move = true;   // meu banco esta livre
                    }
                    if (move)
                    {
                        fixCd = 5000;
                        REMOVE_ACTOR_FROM_GROUP(r);
                        EXIT_CAR_AS_ACTOR(r);
                        fileLog->Log("Partners: parceiro ref=" + std::to_string(r) + " estava no banco " + std::to_string(cur) + " que nao e o dele - desce e vai para o banco certo");
                    }
                }
            }
            continue;
        }
        if (s_exitSettleMs.count(r)) { s_raOnFootMs[r] = 0; continue; }   // V170: ainda descendo
        if (ACTOR_PERFORMING_ANIMATION(r, "CAR_GETOUT_LHS") || ACTOR_PERFORMING_ANIMATION(r, "CAR_GETOUT_RHS")) { s_raOnFootMs[r] = 0; continue; }   // V170: nao corta a animacao de sair
        if (s_postureSuspendMs[r] > 0) { RaWhy(r, "ignorado: revista/RCP em andamento"); continue; }
        if (s_holdStill.count(r)) { RaWhy(r, "ignorado: parado depois da revista"); continue; }
        if (s_combatTarget.count(r)) { RaWhy(r, "ignorado: combatendo"); continue; }
        const float dist = (float)distanceBetweenPoints(GetPedPositionWithOffset(r, CVector(0, 0, 0)), cpos);

        if (s_raSeatAgeMs.count(r)) s_raSeatAgeMs[r] += win;
        int& enterCd = s_raOrderCdMs[r];
        int& goCd = s_raGoCd[r];
        if (enterCd > 0) enterCd -= win;
        if (goCd > 0) goCd -= win;
        const int ms = (s_raOnFootMs[r] += win);
        if (ms < 250) continue;

        // banco reservado por outro parceiro que ainda esta indo para ele (reserva dura ate ele sentar ou 20 s)
        auto reserved = [&](int sx) {
            for (auto& kv : s_raSeat)
                if (kv.first != r && kv.second == sx && s_raSeatAgeMs.count(kv.first) && s_raSeatAgeMs[kv.first] < 20000 &&
                    SafeActor(kv.first) && !ACTOR_DEAD(kv.first) && !IS_CHAR_IN_ANY_CAR(kv.first)) return true;
            return false;
        };
        auto freeSeat = [&](int sx) { return sx >= 0 && sx < maxPass && sx < 8 && CAR_PASSENGER_SEAT_FREE(car, sx) && !reserved(sx); };

        // V170: banco = o da funcao dele (P2=0, P3=1, P4=2). Se esta ocupado por OUTRO PARCEIRO (ladrao), espera ele ser retirado e NAO
        // pega o banco de outro. Ocupado por mim / sem funcao: primeiro livre que nao seja banco de outro parceiro.
        auto itRole = s_partnerRole.find(r);
        const int own = (itRole != s_partnerRole.end()) ? itRole->second - 2 : -1;
        int seat = -1;
        bool waitOwn = false;
        if (own >= 0 && own < maxPass && own < 8)
        {
            if (freeSeat(own)) seat = own;
            else
            {
                const int occ = GET_ACTOR_HANDLE_FROM_CAR_PASSENGER_SEAT(car, own);
                if (occ > 0 && occ != pl && occ != r && Partners::IsPartner(occ) && !IsDrivePartner(occ)) waitOwn = true;
            }
        }
        if (waitOwn) { RaWhy(r, "aguardando o banco dele ser liberado (ocupado por outro parceiro)"); continue; }
        for (int sx = 0; seat < 0 && sx < maxPass && sx < 8; sx++)
        {
            auto ow = seatOwner.find(sx);
            if (ow != seatOwner.end() && ow->second != r) continue;   // banco de outro parceiro
            if (freeSeat(sx)) seat = sx;
        }
        for (int sx = 0; seat < 0 && own >= 0 && sx < maxPass && sx < 8; sx++) if (freeSeat(sx)) seat = sx;   // com funcao: aceita qualquer livre
        if (seat < 0) { RaWhy(r, "viatura lotada / sem banco livre"); continue; }

        if (!s_raSeat.count(r) || s_raSeat[r] != seat) { s_raSeat[r] = seat; s_raSeatAgeMs[r] = 0; }
        else if (!s_raSeatAgeMs.count(r)) s_raSeatAgeMs[r] = 0;

        const float side = (seat == 1 || seat == 3) ? -1.6f : 1.6f;          // banco 1 = tras do motorista (esquerda); 0 e 2 = direita
        const float fwd = (seat == 0) ? 0.4f : -0.9f;                        // banco 0 = frente; 1/2 = tras
        const CVector door = GetCarPositionWithOffset(car, CVector(side, fwd, 0.0f));
        const float dd = (float)distanceBetweenPoints(GetPedPositionWithOffset(r, CVector(0, 0, 0)), door);
        const std::string tag = "Partners: passageiro ref=" + std::to_string(r) + " viatura " + std::to_string(car) + " banco " + std::to_string(seat) +
                                " (porta a " + std::to_string((int)dd) + " m, carro a " + std::to_string((int)dist) + " m)";
        auto prep = [&]() {
            PostureStop(ped, false);
            ped->SetAnim("", "");
            s_postureSuspendMs[r] = 0;
            s_postureStillMs[r] = 0;
            s_postureOutOfGroup[r] = false;
            s_roleDetached[r] = false;
        };
        if (ms >= 14000)
        {
            prep();
            WARP_CHAR_INTO_CAR_AS_PASSENGER(r, car, seat);
            s_raOnFootMs[r] = 0;
            enterCd = 4000;
            goCd = 0;
            s_raRunning[r] = false;
            fileLog->Log(tag + " - nao conseguiu entrar a pe, colocado no banco (warp)");
            WAIT(250, [r]() { RolePollSeated(r, 250); });
        }
        else if (dd > 2.0f && enterCd <= 0)
        {
            // corre ate a porta desde onde estiver; ordem enviada uma vez e refeita so a cada 4 s (nao reinicia o passo)
            if (goCd <= 0)
            {
                prep();
                if (!s_raRunning[r]) { REMOVE_ACTOR_FROM_GROUP(r); CLEAR_ACTOR_TASK(r); s_raRunning[r] = true; }
                TASK_GO_TO_COORD_ANY_MEANS(r, door.x, door.y, door.z, 6, false);
                goCd = 4000;
                fileLog->Log(tag + " - correndo ate a porta");
            }
        }
        else if (dd <= 2.0f && enterCd <= 0)
        {
            // V170: chegou na porta: manda entrar NA HORA (antes esperava o cooldown da ordem de correr e ficava parado na porta)
            prep();
            REMOVE_ACTOR_FROM_GROUP(r);
            CLEAR_ACTOR_TASK(r);
            ACTOR_ENTER_CAR_PASSENGER_SEAT(r, car, 15000, seat);
            enterCd = 4000;
            goCd = 0;
            s_raRunning[r] = false;
            fileLog->Log(tag + " - colado na porta, mandado entrar");
            WAIT(250, [r]() { RolePollSeated(r, 250); });
        }
    }
}

void Partners::Update()
{
    UpdatePartnerPosture();
    UpdatePartnerFollow();
    UpdatePartnerCombat();
    UpdatePartnerPatrolDriver();   // V134: parceiro motorista / patrulha
    UpdatePartnerManualDrive();    // V135: modo manual (mantem STATUS_PLAYER na viatura todo frame)
    UpdatePartnerDefaultEnter();   // V159: botao padrao de entrar no carro = passageiro quando ha motorista parceiro
    UpdatePartnerRideAlong();      // V165: passageiros (P3, P4...) entram junto comigo
    UpdateEngineGuard(menuSZK ? g_deltaTime : 50);   // V163/V165: motorista nao mexer no motor (todo frame)

    // Parceiro dirigindo: permanece no veiculo (estilo dual patrol) e segue o jogador
    // so sai quando OnCustodyDelivered / RequestPartnerExitDriveVehicle
    if (s_driveEnterCooldownMs > 0)
    {
        int dt0 = menuSZK ? g_deltaTime : 50;
        s_driveEnterCooldownMs -= dt0;
        if (s_driveEnterCooldownMs < 0) s_driveEnterCooldownMs = 0;
    }
    if (s_drivePartnerRef > 0 && s_driveVehicleRef > 0
        && SafeActor(s_drivePartnerRef) && CAR_DEFINED(s_driveVehicleRef))
    {
        if (!IS_CHAR_IN_ANY_CAR(s_drivePartnerRef))
        {
            // So reenvia ENTER apos cooldown (evita travar a task de entrar)
            if (s_driveEnterCooldownMs <= 0)
            {
                REMOVE_ACTOR_FROM_GROUP(s_drivePartnerRef);
                // NAO limpa task a cada frame - so manda entrar
                ENTER_CAR_AS_DRIVER_AS_ACTOR(s_drivePartnerRef, s_driveVehicleRef, 20000);
                s_driveEnterCooldownMs = 1800;
            }
        }
        else
        {
            int curCar = GetVehiclePedIsUsing(s_drivePartnerRef);
            if (curCar > 0 && curCar != s_driveVehicleRef)
            {
                if (s_driveEnterCooldownMs <= 0)
                {
                    CLEAR_ACTOR_TASK(s_drivePartnerRef);
                    ENTER_CAR_AS_DRIVER_AS_ACTOR(s_drivePartnerRef, s_driveVehicleRef, 15000);
                    s_driveEnterCooldownMs = 3500;
                }
            }
            else
            {
                // Segue o jogador com velocidade semelhante ao dual patrol/comboio
                SET_CAR_ENGINE_OPERATION(s_driveVehicleRef, true);
                s_driveFollowAccum++;
                if (s_driveFollowAccum >= 20)
                {
                    s_driveFollowAccum = 0;
                    int playerActor = GET_PLAYER_ACTOR(0);
                    bool playerInCar = ACTOR_DEFINED(playerActor) && IS_CHAR_IN_ANY_CAR(playerActor);
                    if (playerInCar)
                    {
                        int playerCar = ACTOR_USED_CAR(playerActor);
                        if (playerCar > 0 && CAR_DEFINED(playerCar))
                        {
                            float gap = distanceBetweenPoints(GetCarPosition(s_driveVehicleRef), GetCarPosition(playerCar));
                            float playerSpeed = CAR_SPEED(playerCar);
                            if (gap > 40.0f)
                            {
                                SET_CAR_TRAFFIC_BEHAVIOUR(s_driveVehicleRef, DrivingMode::PloughThrough);
                                float targetMax = playerSpeed + 15.0f;
                                if (gap > 80.0f) targetMax = playerSpeed + 25.0f;
                                if (targetMax < 20.0f) targetMax = 20.0f;
                                SET_CAR_MAX_SPEED(s_driveVehicleRef, targetMax);
                                CAR_FOLLOW_CAR(s_driveVehicleRef, playerCar, 8.0f);
                            }
                            else
                            {
                                SET_CAR_TRAFFIC_BEHAVIOUR(s_driveVehicleRef, DrivingMode::AvoidCars);
                                float targetMax = playerSpeed + 5.0f;
                                if (targetMax < 15.0f) targetMax = 15.0f;
                                SET_CAR_MAX_SPEED(s_driveVehicleRef, targetMax);
                                CAR_FOLLOW_CAR(s_driveVehicleRef, playerCar, 12.0f);
                            }
                        }
                    }
                    else
                    {
                        // Jogador a pe: dirige ate a posicao dele com velocidade decente
                        SET_CAR_TRAFFIC_BEHAVIOUR(s_driveVehicleRef, DrivingMode::AvoidCars);
                        SET_CAR_MAX_SPEED(s_driveVehicleRef, 25.0f);
                        auto pos = GetPlayerPosition();
                        CAR_DRIVE_TO(s_driveVehicleRef, pos.x, pos.y, pos.z);
                    }
                }
            }
        }
    }
    else if (s_drivePartnerRef > 0 || s_driveVehicleRef > 0)
    {
        if (!SafeActor(s_drivePartnerRef) || (s_driveVehicleRef > 0 && !CAR_DEFINED(s_driveVehicleRef)))
        {
            s_drivePartnerRef = -1;
            s_driveVehicleRef = -1;
            s_driveFollowAccum = 0;
            s_driveEnterCooldownMs = 0;
        }
    }

    // Mira automatica: jogador a pe + criminoso parado no carro perto
    if (g_partnerAutoAimEnabled && !s_friskAim)
    {
        int playerActor = GET_PLAYER_ACTOR(0);
        if (playerActor > 0 && !IS_CHAR_IN_ANY_CAR(playerActor))
        {
            auto ppos = GetPlayerPosition();
            for (auto& kv : Peds::GetPedsMap())
            {
                Ped* ped = kv.second;
                if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref)) continue;
                if (ped->flags.isFleeing || ped->flags.isInconcious || ACTOR_DEAD(ped->ref)) continue;
                if (!ped->flags.hasSurrended && !Criminals::IsCriminal(ped)) continue;
                if (IsPartner(ped->ref)) continue;
                float d = distanceBetweenPoints(ppos, ped->GetPosition());
                if (d > 25.0f) continue;
                // No carro OU acabou de descer (ainda proximo)
                if (ped->IsInAnyCar())
                {
                    // So mira se ainda tem alguem no carro (nao vazio)
                    int vref = GetVehiclePedIsUsing(ped->ref);
                    if (vref > 0 && CAR_DEFINED(vref))
                    {
                        auto* vv = Vehicles::GetVehicle(vref);
                        if (vv && Vehicles::IsValid(vv) && !vv->GetCurrentOccupants().empty())
                        {
                            if (s_aimTargetRef != ped->ref || !s_vehicleStopAim)
                                OnTargetStopped(ped->ref);
                            break;
                        }
                    }
                }
            }
        }
    }

    // Limpa lista morta
    // Limpa lista morta
    for (auto it = g_allPartners.begin(); it != g_allPartners.end(); )
    {
        Ped* ped = *it;
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref))
            it = g_allPartners.erase(it);
        else
            ++it;
    }

    if (!g_partnerAutoAimEnabled)
    {
        if (s_aimTargetRef > 0)
            StopAim();
        return;
    }

    if (s_aimTargetRef <= 0)
        return;

    // Alvo invalido / morto / inconsciente
    if (!SafeActor(s_aimTargetRef))
    {
        StopAim();
        return;
    }
    auto* tp = Peds::GetPed(s_aimTargetRef);
    if (!tp || !Peds::IsValid(tp) || tp->flags.isInconcious || ACTOR_DEAD(s_aimTargetRef))
    {
        StopAim();
        return;
    }
    // Fugiu: para mira da ordem de parada
    if (!s_friskAim && tp->flags.isFleeing)
    {
        StopAim();
        return;
    }

    // Saiu do carro: se estava mira continua no veiculo, passa a 5s
    if (s_vehicleStopAim && !tp->IsInAnyCar())
    {
        s_vehicleStopAim = false;
        s_aimUntilMs = 5000;
    }

    int dt = menuSZK ? g_deltaTime : 50;
    if (!s_friskAim && !s_vehicleStopAim && s_aimUntilMs > 0)
    {
        s_aimUntilMs -= dt;
        if (s_aimUntilMs <= 0)
        {
            StopAim();
            return;
        }
    }

    // Sem timer e sem mira de veiculo/revista: nada
    if (!s_friskAim && !s_vehicleStopAim && s_aimUntilMs <= 0)
        return;

    // Reaplica mira a cada 2s
    s_pulseMs += dt;
    if (s_pulseMs < 2000)
        return;
    s_pulseMs = 0;

    if (s_friskAim)
        AimFootPartnersAt(s_aimTargetRef, s_friskPartnerRef > 0 ? s_friskPartnerRef : -1);
    else if (s_vehicleStopAim || s_aimUntilMs > 0)
        AimFootPartnersAt(s_aimTargetRef, -1);
}



// --- Parceiro dirige veiculo e segue o jogador ate a delegacia ---


void Partners::RequestPartnerDriveVehicle(int vehicleRef)
{
    if (vehicleRef <= 0 || !CAR_DEFINED(vehicleRef))
    {
        BottomMessage::SetMessage(GetTranslatedText("t_partner_without_vehicle"), 3000);
        return;
    }
    Ped* partner = GetClosestPartnerOnFoot(GetPlayerPosition());
    if (!partner || !Peds::IsValid(partner) || !SafeActor(partner->ref))
    {
        BottomMessage::SetMessage(GetTranslatedText("t_no_partner_on_foot"), 3000);
        return;
    }
    // Tira do grupo do jogador pra IA de seguir a pe nao puxar ele pra fora do carro
    REMOVE_ACTOR_FROM_GROUP(partner->ref);
    // Solta IDLE_armed antes de entrar (senao trava em pe no carro)
    PostureStop(partner, false);
    partner->SetAnim("", "");
    CLEAR_ACTOR_TASK(partner->ref);
    s_postureSuspendMs[partner->ref] = 3000;
    s_postureOutOfGroup[partner->ref] = false;

    s_drivePartnerRef = partner->ref;
    s_driveVehicleRef = vehicleRef;
    s_driveFollowAccum = 0;
    s_driveEnterCooldownMs = 800; // manda entrar logo; re-spam controlado em 1.8s
    ENTER_CAR_AS_DRIVER_AS_ACTOR(partner->ref, vehicleRef, 15000);
    BottomMessage::SetMessage(GetTranslatedText("t_partner_following_with_vehicle"), 3500);
}

void Partners::RequestPartnerExitDriveVehicle(int vehicleRef)
{
    if (s_driveVehicleRef > 0 && vehicleRef > 0 && s_driveVehicleRef != vehicleRef)
        return;
    int partnerRef = s_drivePartnerRef;
    int vehRef = s_driveVehicleRef;
    if (partnerRef > 0 && SafeActor(partnerRef))
    {
        // Sai pela porta (animacao), NAO teleporta
        if (IS_CHAR_IN_ANY_CAR(partnerRef))
            EXIT_CAR_AS_ACTOR(partnerRef);
        // Volta pro grupo depois de sair (atraso pra anim de descer)
        WAIT(2500, [partnerRef]() {
            if (!SafeActor(partnerRef)) return;
            if (IS_CHAR_IN_ANY_CAR(partnerRef)) return;
            CLEAR_ACTOR_TASK(partnerRef);
            auto playerActor = GET_PLAYER_ACTOR(0);
            auto playerGroup = GET_PLAYER_GROUP(0);
            PUT_ACTOR_IN_GROUP_AS_LEADER(partnerRef, playerActor);
            PUT_ACTOR_IN_GROUP(playerGroup, partnerRef);
        });
    }
    s_drivePartnerRef = -1;
    s_driveVehicleRef = -1;
    s_driveFollowAccum = 0;
    BottomMessage::SetMessage(GetTranslatedText("t_partner_left_vehicle"), 3000);
}


bool Partners::IsPartner(int pedRef)
{
    if (pedRef <= 0) return false;
    for (auto* ped : g_allPartners)
    {
        if (ped && Peds::IsValid(ped) && ped->ref == pedRef)
            return true;
    }
    return false;
}

bool Partners::IsPartnerDrivingVehicle(int vehicleRef)
{
    return s_driveVehicleRef > 0 && s_driveVehicleRef == vehicleRef && s_drivePartnerRef > 0;
}

void Partners::OnCustodyDelivered()
{
    int partnerRef = s_drivePartnerRef;
    int vehRef = s_driveVehicleRef;
    if (partnerRef > 0 && SafeActor(partnerRef))
    {
        if (IS_CHAR_IN_ANY_CAR(partnerRef))
            EXIT_CAR_AS_ACTOR(partnerRef);
        WAIT(2500, [partnerRef]() {
            if (!SafeActor(partnerRef)) return;
            if (IS_CHAR_IN_ANY_CAR(partnerRef)) return;
            CLEAR_ACTOR_TASK(partnerRef);
            auto playerActor = GET_PLAYER_ACTOR(0);
            auto playerGroup = GET_PLAYER_GROUP(0);
            PUT_ACTOR_IN_GROUP_AS_LEADER(partnerRef, playerActor);
            PUT_ACTOR_IN_GROUP(playerGroup, partnerRef);
        });
    }
    if (vehRef > 0 && CAR_DEFINED(vehRef))
        DESTROY_CAR(vehRef);
    s_drivePartnerRef = -1;
    s_driveVehicleRef = -1;
    s_driveFollowAccum = 0;
}


// V139: menu "Extras" dentro de Parceiros
void Partners::OpenExtrasMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_extras"), "");

    {
        auto options = window->AddOptions(GetTranslatedText("t_assign_role"));
        options->AddOption(0, GetTranslatedText("t_off"));
        options->AddOption(1, GetTranslatedText("t_on"));
        options->SetOptionIndex(g_partnerAssignRolesEnabled ? 1 : 0);
        options->onValueChange->Add([options]() {
            g_partnerAssignRolesEnabled = (options->GetCurrentOptionValue() == 1);
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        // V139: seletor unico do motorista. O motorista e sempre o primeiro parceiro spawnado (sem escolher P2/P3/P4).
        // Off = ninguem dirige | IA = parceiro pilota | Jogador = eu dirijo do banco de passageiro |
        // Ambos = IA quando ha destino marcado no radar, eu dirijo quando nao ha nada marcado
        auto options = window->AddOptions(GetTranslatedText("t_assign_driver"));
        options->AddOption(0, GetTranslatedText("t_off"));
        options->AddOption(1, GetTranslatedText("t_driver_mode_auto"));
        options->AddOption(2, GetTranslatedText("t_driver_mode_manual"));
        options->AddOption(3, GetTranslatedText("t_driver_mode_both"));
        const bool drvOn = g_partnerDriverRole >= 2 && g_partnerDriverRole <= 4;
        options->SetOptionIndex(drvOn ? (g_partnerDriverMode >= 0 && g_partnerDriverMode <= 2 ? g_partnerDriverMode + 1 : 1) : 0);
        options->onValueChange->Add([options]() {
            const int v = options->GetCurrentOptionValue();
            if (v <= 0) g_partnerDriverRole = 0;
            else { g_partnerDriverRole = g_partnerDriverPick; g_partnerDriverMode = v - 1; }   // V162: funcao escolhida no seletor
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        // V176: Metodo do manual: COMO eu controlo a viatura nos modos Jogador/Ambos (o padrao 1 e o de antes).
        // 0 = parado (sem controle) | 1 = padrao | 2 = IA guiada (som normal) | 3 = dois motoristas (experimental)
        auto options = window->AddOptions(GetTranslatedText("t_manual_method"));
        options->AddOption(0, GetTranslatedText("t_manual_m0"));
        options->AddOption(1, GetTranslatedText("t_manual_m1"));
        options->AddOption(2, GetTranslatedText("t_manual_m2"));
        options->AddOption(3, GetTranslatedText("t_manual_m3"));
        options->SetOptionIndex(g_partnerManualMethod >= 0 && g_partnerManualMethod <= 3 ? g_partnerManualMethod : 1);
        options->onValueChange->Add([options]() {
            g_partnerManualMethod = options->GetCurrentOptionValue();   // vale na hora (UpdatePartnerManualDrive reativa com o metodo novo)
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        // V162: Selecionar motorista: qual parceiro dirige (P2 / P3 / P4). Eu sento no banco da funcao dele; os outros vao para o banco da funcao deles.
        auto options = window->AddOptions(GetTranslatedText("t_select_driver"));
        options->AddOption(2, "P2");
        options->AddOption(3, "P3");
        options->AddOption(4, "P4");
        options->SetOptionIndex(g_partnerDriverPick - 2);
        options->onValueChange->Add([options]() {
            int v = options->GetCurrentOptionValue();
            if (v < 2 || v > 4) v = 2;
            g_partnerDriverPick = v;
            if (g_partnerDriverRole >= 2 && g_partnerDriverRole <= 4) g_partnerDriverRole = v;   // motorista ligado: troca na hora
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        // V164: Banco do jogador: Off / P2 / P3 / P4 (padrao Off). Em qual banco eu sento quando entro de passageiro no veiculo do motorista.
        auto options = window->AddOptions(GetTranslatedText("t_player_seat"));
        options->AddOption(0, GetTranslatedText("t_off"));
        options->AddOption(2, "P2");
        options->AddOption(3, "P3");
        options->AddOption(4, "P4");
        options->SetOptionIndex((g_partnerPlayerSeat >= 2 && g_partnerPlayerSeat <= 4) ? g_partnerPlayerSeat - 1 : 0);
        options->onValueChange->Add([options]() {
            int v = options->GetCurrentOptionValue();
            if (v < 2 || v > 4) v = 0;
            g_partnerPlayerSeat = v;
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        // V213: Tempo do duplo clique (ms) no widget de seguir: vale para o motorista entrar / sair da viatura (padrao 500 ms)
        auto options = window->AddOptions(GetTranslatedText("t_double_click_time"));
        static const int kMs[] = { 250, 500, 750, 1000, 1200, 1500, 2000 };
        int idx = 1;
        for (int i = 0; i < 7; i++)
        {
            options->AddOption(kMs[i], std::to_string(kMs[i]) + " ms");
            if (kMs[i] == g_partnerDoubleClickMs) idx = i;
        }
        options->SetOptionIndex(idx);
        options->onValueChange->Add([options]() {
            const int v = options->GetCurrentOptionValue();
            if (v >= 250 && v <= 2000) g_partnerDoubleClickMs = v;
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        // V163: Motorista nao mexer no motor (padrao OFF): carro desligado continua desligado, ligado continua ligado (mesmo ele saindo)
        auto options = window->AddOptions(GetTranslatedText("t_driver_keep_engine"));
        options->AddOption(0, GetTranslatedText("t_off"));
        options->AddOption(1, GetTranslatedText("t_on"));
        options->SetOptionIndex(g_partnerDriverNoEngine ? 1 : 0);
        options->onValueChange->Add([options]() {
            g_partnerDriverNoEngine = (options->GetCurrentOptionValue() == 1);
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        // V139: botao de entrar no carro = eu dirijo; volante do mod = eu vou de passageiro (padrao OFF)
        auto options = window->AddOptions(GetTranslatedText("t_enter_btn_drives"));
        options->AddOption(0, GetTranslatedText("t_off"));
        options->AddOption(1, GetTranslatedText("t_on"));
        options->SetOptionIndex(g_partnerEnterBtnDrives ? 1 : 0);
        options->onValueChange->Add([options]() {
            g_partnerEnterBtnDrives = (options->GetCurrentOptionValue() == 1);
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        // V137: Experimentais parceiro: o motorista fica na viatura quando eu desco (desce com 2 cliques no widget de seguir)
        auto options = window->AddOptions(GetTranslatedText("t_partner_experimental"));
        options->AddOption(0, GetTranslatedText("t_off"));
        options->AddOption(1, GetTranslatedText("t_on"));
        options->SetOptionIndex(g_partnerStayInCar ? 1 : 0);
        options->onValueChange->Add([options]() {
            g_partnerStayInCar = (options->GetCurrentOptionValue() == 1);
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        // V161: Widget volante ativado/desativado (padrao ON). Desativado: o widget some e deixa de ser usado.
        auto options = window->AddOptions(GetTranslatedText("t_wheel_widget_enabled"));
        options->AddOption(0, GetTranslatedText("t_off"));
        options->AddOption(1, GetTranslatedText("t_on"));
        options->SetOptionIndex(g_partnerWheelWidgetEnabled ? 1 : 0);
        options->onValueChange->Add([options]() {
            g_partnerWheelWidgetEnabled = (options->GetCurrentOptionValue() == 1);
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        // V220: Parceiro agressivo (padrao OFF). Ligado: parceiro que esta para me seguir atira em quem atirar em mim, em qualquer ocorrencia.
        auto options = window->AddOptions(GetTranslatedText("t_aggressive_partner"));
        options->AddOption(0, GetTranslatedText("t_off"));
        options->AddOption(1, GetTranslatedText("t_on"));
        options->AddOption(2, GetTranslatedText("t_on_task"));   // V230: On task (task de matar quem causar dano)
        options->SetOptionIndex(g_partnerAggressiveTask ? 2 : (g_partnerAggressive ? 1 : 0));
        options->onValueChange->Add([options]() {
            const int v = options->GetCurrentOptionValue();
            g_partnerAggressive = (v == 1);
            g_partnerAggressiveTask = (v == 2);
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        // V138: Desativar entrada automatica (padrao OFF)
        auto options = window->AddOptions(GetTranslatedText("t_disable_auto_enter"));
        options->AddOption(0, GetTranslatedText("t_off"));
        options->AddOption(1, GetTranslatedText("t_on"));
        options->SetOptionIndex(g_partnerNoAutoEnter ? 1 : 0);
        options->onValueChange->Add([options]() {
            g_partnerNoAutoEnter = (options->GetCurrentOptionValue() == 1);
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        window->AddButton(GetTranslatedText("t_back"), [window]() {
            window->Close();
            Partners::CreateSpawnPartnerMenu();
        });
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// V231: lista clicavel (parceiro / viatura de comboio / farda / helicoptero) SEM paginacao.
// Todos os itens entram direto na janela, igual ao Menu de Teste; quem rola a lista e o proprio menu SZK.
// O item atual fica em VERDE. O parametro "page" foi mantido so por compatibilidade com quem chama e e ignorado.
// IMPORTANTE: tudo que o clique precisa e copiado para variaveis locais ANTES de window->Close() (Close pode destruir o lambda).
// ---------------------------------------------------------------------------------------------------------------------
void OpenListPicker(const std::string& title, const std::vector<std::string>& names, int current,
                    std::function<void(int)> onPick, std::function<void()> onBack, int page)
{
    (void)page;
    if (!menuSZK) return;
    const int total = (int)names.size();

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, title, "");

    for (int i = 0; i < total; i++)
    {
        std::string label = names[i];
        if (i == current) label = "~g~" + label;
        window->AddButton(label, [window, i, onPick]() {
            auto cb = onPick;
            const int idx = i;
            window->Close();
            if (cb) cb(idx);
        });
    }

    {
        window->AddButton(GetTranslatedText("t_back"), [window, onBack]() {
            auto bk = onBack;
            window->Close();
            if (bk) bk();
        });
    }
}

// V230: aplica a Auto mira pendente do menu de parceiros (igual ao que os botoes Extras / Voltar ja faziam antes de sair do menu)
static void ApplyPendingAutoAimNow()
{
    if (s_pendingAutoAim >= 0)
    {
        g_partnerAutoAimEnabled = (s_pendingAutoAim == 1);
        if (modData)
            modData->SaveSettings();
        if (!g_partnerAutoAimEnabled)
            Partners::StopAim();
    }
}

// V230: indice da ultima arma escolhida (por weaponId; 0 = 9mm se nao achar)
static int ResolveSavedWeaponIndex()
{
    for (size_t i = 0; i < g_weaponList.size(); i++)
        if (g_weaponList[i].weaponId == g_partnerSavedWeaponId)
            return (int)i;
    return 0;
}

// V230: abre a lista de parceiros (skins do backup_peds.ini). Clicar seleciona, salva e volta para o menu de parceiros.
static void OpenPartnerSkinPicker()
{
    ReloadPoliceSkinsFromApoioP();
    std::vector<std::string> names;
    for (auto& sk : g_policeSkins)
        names.push_back(sk.name + " (" + std::to_string(sk.id) + ")");
    if (names.empty()) { Partners::CreateSpawnPartnerMenu(); return; }
    int cur = ResolveSavedSkinIndex();
    if (cur < 0 || cur >= (int)names.size()) cur = 0;
    OpenListPicker(GetTranslatedText("t_skin_id"), names, cur,
        [](int idx) {
            if (idx >= 0 && idx < (int)g_policeSkins.size())
            {
                g_currentSelectedSkinIndex = idx;
                g_partnerSavedSkinId = g_policeSkins[idx].id;
                g_partnerSavedSkinIndex = idx;
                if (modData)
                    modData->SaveSettings();
                // remap volta para Aleatorio (a lista de remaps muda com a skin)
                s_partnerRemapIndex = 0;
                s_partnerRemapSkinId = g_policeSkins[idx].id;
            }
            Partners::CreateSpawnPartnerMenu();
        },
        []() { Partners::CreateSpawnPartnerMenu(); });
}

void Partners::CreateSpawnPartnerMenu()
{
    ReloadPoliceSkinsFromApoioP();

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_partners"), "");
    s_spawnMenuWindow = window;
    window->onClose->Add(
        [window]()
        {
            if (s_spawnMenuWindow != window) return;
            s_spawnMenuWindow = nullptr;
            s_remapOptions = nullptr;
        });
    s_pendingAutoAim = g_partnerAutoAimEnabled ? 1 : 0;

    // Skin: volta na que ficou da ultima vez (salva em settings.ini), em vez de sempre a primeira
    g_currentSelectedSkinIndex = ResolveSavedSkinIndex();

    {
        // V230: parceiro (skin do backup_peds.ini): botao clicavel que abre a lista com todos (em vez da setinha de lado)
        std::string curName = "-";
        if (g_currentSelectedSkinIndex >= 0 && g_currentSelectedSkinIndex < (int)g_policeSkins.size())
            curName = g_policeSkins[g_currentSelectedSkinIndex].name + " (" + std::to_string(g_policeSkins[g_currentSelectedSkinIndex].id) + ")";
        window->AddButton(GetTranslatedText("t_skin_id") + ": " + curName, [window]() {
            ApplyPendingAutoAimNow();
            s_spawnMenuWindow = nullptr; s_remapOptions = nullptr;
            window->Close();
            OpenPartnerSkinPicker();
        });
    }

    // V230: Remap do parceiro: Aleatorio (padrao, sempre o primeiro) e depois os remaps da skin escolhida (MultiRemap). NAO existe mais "Padrao".
    // Valor da opcao: 0 = Aleatorio, 1+ = s_shownRemaps[valor-1]. Sem remap na skin / sem MultiRemap: so "Aleatorio" e nada acontece no spawn (sem erro).
    {
        int sid = (g_currentSelectedSkinIndex >= 0 && g_currentSelectedSkinIndex < (int)g_policeSkins.size())
                      ? g_policeSkins[g_currentSelectedSkinIndex].id : -1;
        s_shownRemaps = GetSkinRemapList(sid);
        if (s_partnerRemapSkinId != sid) // skin mudou desde a ultima vez que o menu esteve aberto
        {
            s_partnerRemapIndex = 0;
            s_partnerRemapSkinId = sid;
        }
        if (s_partnerRemapIndex < 0 || s_partnerRemapIndex > (int)s_shownRemaps.size())
            s_partnerRemapIndex = 0;
        auto options = window->AddOptions(GetTranslatedText("t_remap"));
        s_remapOptions = options;
        options->AddOption(0, GetTranslatedText("t_random"));
        for (size_t i = 0; i < s_shownRemaps.size(); i++)
            options->AddOption((int)i + 1, s_shownRemaps[i]);
        options->SetOptionIndex(s_partnerRemapIndex);
        options->onValueChange->Add([options]() {
            s_partnerRemapIndex = options->GetCurrentOptionValue();
        });
    }

    {
        // V230: a ultima arma escolhida fica salva (antes sempre voltava na 9mm)
        g_currentSelectedWeaponIndex = ResolveSavedWeaponIndex();
        auto options = window->AddOptions(GetTranslatedText("t_weapon_id"));
        for (size_t i = 0; i < g_weaponList.size(); i++)
            options->AddOption((int)i, g_weaponList[i].name);
        options->SetOptionIndex(g_currentSelectedWeaponIndex);
        options->onValueChange->Add([options]() {
            int idx = options->GetCurrentOptionValue();
            if (idx < 0 || idx >= (int)g_weaponList.size()) return;
            g_currentSelectedWeaponIndex = idx;
            g_partnerSavedWeaponId = g_weaponList[idx].weaponId;
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        auto options = window->AddOptions(GetTranslatedText("t_auto_aim"));
        options->AddOption(0, GetTranslatedText("t_off"));
        options->AddOption(1, GetTranslatedText("t_on"));
        options->SetOptionIndex(g_partnerAutoAimEnabled ? 1 : 0);
        options->onValueChange->Add([options]() {
            // So marca pendente — salva ao sair do menu
            s_pendingAutoAim = options->GetCurrentOptionValue();
        });
    }

    {
        auto options = window->AddOptions(GetTranslatedText("t_armed_idle"));
        options->AddOption(0, GetTranslatedText("t_off"));
        options->AddOption(1, GetTranslatedText("t_on"));
        options->SetOptionIndex(g_partnerIdleArmedEnabled ? 1 : 0);
        options->onValueChange->Add([options]() {
            g_partnerIdleArmedEnabled = (options->GetCurrentOptionValue() == 1);
            if (modData)
                modData->SaveSettings();
        });
    }

    {
        // V99: "Auto abordagem" agora e uma opcao clicavel que abre outro menu (ordem + tempo de cada etapa)
        window->AddButton(GetTranslatedText("t_auto_pullover"), [window]() {
            // aplica a Auto mira pendente antes de sair deste menu (igual ao Voltar)
            if (s_pendingAutoAim >= 0)
            {
                g_partnerAutoAimEnabled = (s_pendingAutoAim == 1);
                if (modData)
                    modData->SaveSettings();
                if (!g_partnerAutoAimEnabled)
                    Partners::StopAim();
            }
            s_spawnMenuWindow = nullptr; s_remapOptions = nullptr;
            window->Close();
            Partners::OpenAutoApproachMenu();
        });
    }

    {
        // V139: Extras (submenu): atribuir funcao, atribuir motorista, modo do motorista, ficar na viatura, entrada automatica
        window->AddButton(GetTranslatedText("t_extras"), [window]() {
            // aplica a Auto mira pendente antes de sair deste menu (igual ao Voltar)
            if (s_pendingAutoAim >= 0)
            {
                g_partnerAutoAimEnabled = (s_pendingAutoAim == 1);
                if (modData)
                    modData->SaveSettings();
                if (!g_partnerAutoAimEnabled)
                    Partners::StopAim();
            }
            s_spawnMenuWindow = nullptr; s_remapOptions = nullptr;
            window->Close();
            Partners::OpenExtrasMenu();
        });
    }

    {
        window->AddButton(GetTranslatedText("spawn_partner"), []() {
            SpawnPartner(GetPedPositionWithOffset(GetPlayerActor(), CVector(0, 1, 0)));
        });
    }

    {
        window->AddButton(GetTranslatedText("t_recruit"), [window]() {
            s_spawnMenuWindow = nullptr; s_remapOptions = nullptr;
            window->Close();
            Partners::CreateRecruitMenu();
        });
    }

    {
        window->AddButton(GetTranslatedText("remove_partners"), []() {
            DestroyPartners();
        });
    }

    {
        window->AddButton(GetTranslatedText("t_back"), [window]() {
            // Salva auto mira ao sair
            if (s_pendingAutoAim >= 0)
            {
                g_partnerAutoAimEnabled = (s_pendingAutoAim == 1);
                if (modData)
                    modData->SaveSettings();
                if (!g_partnerAutoAimEnabled)
                    Partners::StopAim();
            }
            s_spawnMenuWindow = nullptr; s_remapOptions = nullptr;
            window->Close();
            OptionsWindow::OpenWindow();
        });
    }
}



// Modo recrutar: NAO persiste — sempre comeca OFF ao entrar no jogo
static bool s_recruitMode = false;
static int s_recruitWeaponIndex = 9; // M4 default (index 9 in g_weaponList)

bool Partners::IsRecruitMode() { return s_recruitMode; }
void Partners::SetRecruitMode(bool on) { s_recruitMode = on; }
int Partners::GetRecruitWeaponIndex() { return s_recruitWeaponIndex; }
void Partners::SetRecruitWeaponIndex(int idx)
{
    if (idx < 0) idx = 0;
    if (idx >= (int)g_weaponList.size()) idx = (int)g_weaponList.size() - 1;
    s_recruitWeaponIndex = idx;
}

void Partners::CreateRecruitMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_recruit"), "");

    {
        auto opt = window->AddOptions(GetTranslatedText("t_recruit_mode"));
        opt->AddOption(0, GetTranslatedText("t_off"));
        opt->AddOption(1, GetTranslatedText("t_on"));
        opt->SetOptionIndex(s_recruitMode ? 1 : 0);
        opt->onValueChange->Add([opt]() {
            s_recruitMode = (opt->GetCurrentOptionValue() == 1);
            // so sessao — nao salva
        });
    }

    {
        window->AddButton(GetTranslatedText("t_apply"), [window]() {
            // Fecha este menu e nao reabre os anteriores
            window->Close();
        });
    }

    {
        window->AddButton("~y~" + GetTranslatedText("close"), [window]() {
            window->Close();
            Partners::CreateSpawnPartnerMenu();
        });
    }
}

void Partners::OpenRecruitPedMenu(Ped* ped)
{
    if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref))
        return;
    if (Partners::IsPartner(ped->ref))
        return;
    // Nunca o jogador
    int pa = GET_PLAYER_ACTOR(0);
    if (ped->ref == pa || ped->ref == GetPlayerActor())
        return;

    int pedRef = ped->ref;

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_recruit"), "");

    {
        window->AddButton(GetTranslatedText("t_recruit"), [window, pedRef]() {
            window->Close();
            if (!SafeActor(pedRef) || Partners::IsPartner(pedRef))
                return;

            // Menu so de escolha de arma + aplicar
            auto w2 = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
                GetTranslatedText("t_recruit_weapon"), "");

            // indice local da arma neste menu
            static int s_tmpWeaponIdx = 9;
            s_tmpWeaponIdx = s_recruitWeaponIndex;
            if (s_tmpWeaponIdx < 0 || s_tmpWeaponIdx >= (int)g_weaponList.size())
                s_tmpWeaponIdx = 9;

            {
                auto opt = w2->AddOptions(GetTranslatedText("t_recruit_weapon"));
                for (size_t i = 0; i < g_weaponList.size(); i++)
                    opt->AddOption((int)i, g_weaponList[i].name);
                opt->SetOptionIndex(s_tmpWeaponIdx);
                opt->onValueChange->Add([opt]() {
                    s_tmpWeaponIdx = opt->GetCurrentOptionValue();
                });
            }

            {
                w2->AddButton(GetTranslatedText("t_apply"), [w2, pedRef]() {
                    int wIdx = s_tmpWeaponIdx;
                    if (wIdx < 0 || wIdx >= (int)g_weaponList.size())
                        wIdx = 9;
                    s_recruitWeaponIndex = wIdx; // so sessao
                    w2->Close();
                    Partners::RecruitPed(pedRef);
                });
            }

            {
                w2->AddButton("~y~" + GetTranslatedText("close"), [w2, pedRef]() {
                    w2->Close();
                    // volta ao menu simples de recrutar deste ped
                    auto p = Peds::GetPed(pedRef);
                    if (p && Peds::IsValid(p) && SafeActor(p->ref))
                        Partners::OpenRecruitPedMenu(p);
                });
            }
        });
    }

    {
        window->AddButton("~y~" + GetTranslatedText("close"), [window]() {
            window->Close();
        });
    }
}

void Partners::UpdateRecruitWidgets() {}

void Partners::RecruitPed(int pedRef)
{
    // Ped da rua = parceiro com o MESMO setup de grupo do SpawnPartner (v82).
    // Update permanece identico a v82 (sem loop de grupo).
    if (!SafeActor(pedRef))
    {
        BottomMessage::SetMessage(GetTranslatedText("t_recruit_failed"), 2500);
        return;
    }
    const int playerActor = GET_PLAYER_ACTOR(0);
    if (!ACTOR_DEFINED(playerActor)) return;
    if (pedRef == playerActor || pedRef == GetPlayerActor()) return;
    if (IsPartner(pedRef))
    {
        BottomMessage::SetMessage(GetTranslatedText("t_recruit_already"), 2500);
        return;
    }
    if (ACTOR_DEAD(pedRef))
    {
        BottomMessage::SetMessage(GetTranslatedText("t_recruit_failed"), 2500);
        return;
    }

    Ped* ped = Peds::GetPed(pedRef);
    if (!ped || !Peds::IsValid(ped))
        ped = Peds::RegisterPed(pedRef);
    if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref) || ped->ref != pedRef)
    {
        BottomMessage::SetMessage(GetTranslatedText("t_recruit_failed"), 2500);
        return;
    }

    if (Criminals::IsCriminal(ped))
        Criminals::RemoveCriminal(ped);
    ped->flags.showWidget = false;
    ped->flags.isFleeing = false;
    ped->flags.hasSurrended = false;
    ped->flags.willSurrender = false;
    ped->flags.willKillCops = false;
    ped->flags.isHandcuffed = false;
    ped->flags.canShowFriskMenu = false;
    ped->HideBlip();
    ped->ClearAnim();
    if (ped->widgetOptions)
    {
        ped->widgetOptions->SetVisible(false);
        ped->widgetOptions->Destroy();
        ped->widgetOptions = nullptr;
    }
    for (auto it = WorldWidgets.begin(); it != WorldWidgets.end(); )
    {
        if (it->attachToPed == pedRef)
            it = WorldWidgets.erase(it);
        else
            ++it;
    }

    int wIdx = s_recruitWeaponIndex;
    if (wIdx < 0 || wIdx >= (int)g_weaponList.size())
        wIdx = 9;
    const WeaponInfo weaponInfo = g_weaponList[wIdx];

    if (!IsPartner(pedRef))
    {
        g_allPartners.push_back(ped);
        AssignPartnerRole(pedRef); // recrutado tambem entra na fila P2/P3/P4
    }

    auto finishRecruit = [pedRef, weaponInfo]() {
        if (!SafeActor(pedRef)) return;
        // Igual SpawnPartner da v82:
        auto playerActor = GET_PLAYER_ACTOR(0);
        auto playerGroup = GET_PLAYER_GROUP(0);
        PUT_ACTOR_IN_GROUP_AS_LEADER(pedRef, playerActor);
        PUT_ACTOR_IN_GROUP(playerGroup, pedRef);
        GIVE_ACTOR_WEAPON(pedRef, weaponInfo.weaponId, 10000);
        SET_ACTOR_HEALTH(pedRef, 500.0f);
        RoleBoardAfterSpawn(); // jogador ja dirigindo: vai direto para o banco da funcao
    };

    if (HAS_MODEL_LOADED(weaponInfo.modelId))
        finishRecruit();
    else
    {
        ModelLoader::AddModelToLoad(weaponInfo.modelId, true);
        ModelLoader::LoadAll([finishRecruit]() { finishRecruit(); });
    }

    PartnersWidgetSystem::RecreateWidget();
    BottomMessage::SetMessage(GetTranslatedText("t_recruit_ok"), 3000);
}


void Partners::SpawnPartner(CVector position)
{
    fileLog->Log("Partners: SpawnPartner");
    ReloadPoliceSkinsFromApoioP();

    if (g_policeSkins.empty()) ReloadPoliceSkinsFromApoioP();
    g_currentSelectedSkinIndex = ResolveSavedSkinIndex(); // skin salva (mesmo sem abrir o menu nesta sessao)
    if (g_currentSelectedSkinIndex < 0) g_currentSelectedSkinIndex = 0;
    if (g_currentSelectedSkinIndex >= (int)g_policeSkins.size())
        g_currentSelectedSkinIndex = 0;
    auto skinInfo = g_policeSkins[g_currentSelectedSkinIndex];
    auto weaponInfo = g_weaponList[g_currentSelectedWeaponIndex];

    // V230: arma escolhida por ultimo (salva), mesmo sem abrir o menu nesta sessao
    g_currentSelectedWeaponIndex = ResolveSavedWeaponIndex();
    if (g_currentSelectedWeaponIndex < 0 || g_currentSelectedWeaponIndex >= (int)g_weaponList.size()) g_currentSelectedWeaponIndex = 0;
    weaponInfo = g_weaponList[g_currentSelectedWeaponIndex];

    // V230: Remap do menu Parceiros: 0 = Aleatorio (padrao, nao existe mais "Padrao"); 1+ = nome escolhido. Skin sem remap = sem remap, sem erro.
    std::string remapName;
    {
        auto remaps = GetSkinRemapList(skinInfo.id);
        if (!remaps.empty())
        {
            if (s_partnerRemapIndex <= 0)
                remapName = "random";
            else
            {
                int ri = s_partnerRemapIndex - 1;
                // Preferir nome que o menu mostrou se ainda for a mesma skin
                if (s_partnerRemapSkinId == skinInfo.id && ri >= 0 && ri < (int)s_shownRemaps.size())
                {
                    const std::string& wanted = s_shownRemaps[ri];
                    if (std::find(remaps.begin(), remaps.end(), wanted) != remaps.end())
                        remapName = wanted;
                }
                if (remapName.empty())
                    remapName = "random";   // skin mudou / nome nao existe mais: sorteia (nunca da erro)
            }
        }
    }

    fileLog->Log("Partners: spawn skin=" + std::to_string(skinInfo.id) + " remapIndex=" + std::to_string(s_partnerRemapIndex) +
                 " remap='" + remapName + "'");
    ModelLoader::AddModelToLoad(skinInfo.id, true);
    ModelLoader::AddModelToLoad(weaponInfo.modelId, true);

    ModelLoader::LoadAll([skinInfo, weaponInfo, position, remapName]() {
        if (!HAS_MODEL_LOADED(skinInfo.id))
        {
            BottomMessage::SetMessage(GetTranslatedText("t_failed_to_load_skin") + std::to_string(skinInfo.id), 3500);
            return;
        }
        auto pedRef = CREATE_ACTOR_PEDTYPE(PedType::CivMale, skinInfo.id, position.x, position.y, position.z);
        if (!ACTOR_DEFINED(pedRef))
        {
            BottomMessage::SetMessage(GetTranslatedText("t_failed_to_create_partner"), 3000);
            return;
        }
        auto ped = Peds::RegisterPed(pedRef);
        g_allPartners.push_back(ped);
        AssignPartnerRole(pedRef); // P2, P3, P4 na ordem em que sao criados
        PartnersWidgetSystem::RecreateWidget();

        auto playerActor = GET_PLAYER_ACTOR(0);
        auto playerGroup = GET_PLAYER_GROUP(0);
        PUT_ACTOR_IN_GROUP_AS_LEADER(pedRef, playerActor);
        PUT_ACTOR_IN_GROUP(playerGroup, pedRef);
        GIVE_ACTOR_WEAPON(pedRef, weaponInfo.weaponId, 10000);
        SET_ACTOR_HEALTH(pedRef, 500.0f);
        ApplyPartnerRemapVerified(pedRef, remapName);
        RoleBoardAfterSpawn(); // jogador ja dirigindo: vai direto para o banco da funcao
    });
}

void Partners::DestroyPartners()
{
    for (auto ped : g_allPartners)
        if (ped) ped->QueueDestroy();
    g_allPartners.clear();
    s_partnerRole.clear();
    s_roleDetached.clear();
    s_roleBoardToken++;
    s_posturePlaying.clear();
    s_postureOutOfGroup.clear();
    s_followHeld.clear();
    s_holdStill.clear();
    s_combatTarget.clear();
    s_attackersOfMe.clear();   // V195
    TaskWatchReset();          // V230
    s_combatReissueMs.clear();
    StopAim();
}

void Partners::SpawnPartnerWith(int skinId, int weaponIndex, CVector position)
{
    if (g_weaponList.empty()) return;
    if (weaponIndex < 0 || weaponIndex >= (int)g_weaponList.size()) weaponIndex = 0;
    auto weaponInfo = g_weaponList[weaponIndex];
    // skin sem remap: segue sem remap
    std::string remapName = GetSkinRemapList(skinId).empty() ? "" : "random";

    ModelLoader::AddModelToLoad(skinId, true);
    ModelLoader::AddModelToLoad(weaponInfo.modelId, true);
    ModelLoader::LoadAll([skinId, weaponInfo, position, remapName]() {
        if (!HAS_MODEL_LOADED(skinId)) return;
        auto pedRef = CREATE_ACTOR_PEDTYPE(PedType::CivMale, skinId, position.x, position.y, position.z);
        if (!ACTOR_DEFINED(pedRef)) return;
        auto ped = Peds::RegisterPed(pedRef);
        g_allPartners.push_back(ped);
        AssignPartnerRole(pedRef);
        PartnersWidgetSystem::RecreateWidget();
        PUT_ACTOR_IN_GROUP_AS_LEADER(pedRef, GET_PLAYER_ACTOR(0));
        PUT_ACTOR_IN_GROUP(GET_PLAYER_GROUP(0), pedRef);
        GIVE_ACTOR_WEAPON(pedRef, weaponInfo.weaponId, 10000);
        SET_ACTOR_HEALTH(pedRef, 500.0f);
        ApplyPartnerRemapVerified(pedRef, remapName);
        RoleBoardAfterSpawn();
    });
}

std::vector<Ped*>& Partners::GetPartners()
{
    return g_allPartners;
}

Ped* Partners::GetClosestPartnerOnFoot(CVector nearPos)
{
    Ped* best = nullptr;
    double bestDist = 999999.0;
    for (auto ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) continue;
        if (IS_CHAR_IN_ANY_CAR(ped->ref)) continue;
        double d = distanceBetweenPoints(GetPedPosition(ped->ref), nearPos);
        if (d < bestDist) { bestDist = d; best = ped; }
    }

    // Quem chama esta funcao vai COMANDAR o parceiro (revistar ped/veiculo, algemar). Se ele estava na postura, solta
    // em silencio e trava a postura por 10 s: para a postura nao ficar por cima da animacao de
    // revista e o parceiro ficava parado, sem revistar.
    if (best)
    {
        PostureStop(best, false);
        best->SetAnim("", "");
        s_postureSuspendMs[best->ref] = 10000;
        s_postureOutOfGroup[best->ref] = false;
    }
    return best;
}
void Partners::SuspendAutoFollow(int partnerRef, int ms)
{
    if (partnerRef <= 0) return;
    if (s_postureSuspendMs[partnerRef] < ms) s_postureSuspendMs[partnerRef] = ms;
}

void Partners::MakePartnersWait()
{
    s_holdStill.clear();   // V98: todos esperando de qualquer forma
    // Jogador DENTRO de um veiculo: a maozinha so vale para quem esta a pe e para o DualPatrol. Parceiros que estao
    // dentro da viatura nao fazem nada (nao mudam de posicao/postura).
    const int playerRefW = GET_PLAYER_ACTOR(0);
    const bool playerInCarW = playerRefW > 0 && ACTOR_DEFINED(playerRefW) && IS_CHAR_IN_ANY_CAR(playerRefW);
    for (auto ped : g_allPartners)
    {
        if (ped && Peds::IsValid(ped) && ACTOR_DEFINED(ped->ref))
        {
            // Nao mexe no parceiro que esta conduzindo o veiculo
            if (IsDrivePartner(ped->ref))
                continue;
            if (playerInCarW && IS_CHAR_IN_ANY_CAR(ped->ref))
                continue;
            REMOVE_ACTOR_FROM_GROUP(ped->ref);
            // FIX: CLEAR_ACTOR_TASK em quem esta dentro do carro deixa o ped EM PE dentro do carro (principalmente o
            // passageiro de tras). Dentro do carro so tira do grupo e solta a postura; a task do carro fica intacta.
            if (IS_CHAR_IN_ANY_CAR(ped->ref))
            {
                PostureStop(ped, false);
                ped->SetAnim("", "");
            }
            else
                CLEAR_ACTOR_TASK(ped->ref);
        }
    }
    DualPatrol::SetUnitsPaused(true);
}


// Poe o parceiro (a pe) em posicao de espera NA HORA: com "Idle armado" ligado usa a mesma animacao do esperar
// (IDLE_armed); desligado, fica simplesmente parado. Tudo com checagens para nao crashar.
static void ApplyWaitPose(int r)
{
    if (r <= 0 || !SafeActor(r) || ACTOR_DEAD(r) || IS_CHAR_IN_ANY_CAR(r)) return;
    Ped* ped = Peds::GetPed(r);
    if (!ped || !Peds::IsValid(ped)) return;

    g_partnersWaiting = true;
    PostureStop(ped, false);
    ped->SetAnim("", "");
    REMOVE_ACTOR_FROM_GROUP(r);
    CLEAR_ACTOR_TASK(r);            // solta a pose de sentado / task de sair do carro

    // libera a postura imediatamente (sem os ~2 s de espera de quem estava no carro)
    s_postureSuspendMs[r] = 0;
    s_postureOutOfGroup[r] = false;
    s_postureStillMs[r] = 900;
    s_postureLastPos[r] = ped->GetPosition();

    if (g_partnerIdleArmedEnabled)
        PostureStart(ped, true);        // mesma animacao de quando mando esperar
    else
        ClearPedAnimations(r);          // so fica parado
}

// Confere de novo ~0,8 s depois: se a animacao de sair do carro sobrescreveu a pose, reaplica.
static void ReapplyWaitPose(int r)
{
    if (r <= 0 || !SafeActor(r) || ACTOR_DEAD(r) || IS_CHAR_IN_ANY_CAR(r)) return;
    Ped* ped = Peds::GetPed(r);
    if (!ped || !Peds::IsValid(ped)) return;
    if (g_partnerIdleArmedEnabled)
    {
        if (!ACTOR_PERFORMING_ANIMATION(r, "IDLE_armed"))
        {
            s_posturePlaying[r] = false;
            ApplyWaitPose(r);
        }
    }
}

// A cada 100 ms: assim que um parceiro termina de sair, ja entra na posicao de espera.
static void ExitWaitStep(std::vector<int> pending, int elapsedMs)
{
    std::vector<int> still;
    for (int r : pending)
    {
        if (!SafeActor(r) || ACTOR_DEAD(r)) continue;
        if (IS_CHAR_IN_ANY_CAR(r)) { still.push_back(r); continue; }
        ApplyWaitPose(r);
        WAIT(800, [r]() { ReapplyWaitPose(r); });
    }
    if (still.empty() || elapsedMs >= 10000) return;
    WAIT(100, [still, elapsedMs]() { ExitWaitStep(still, elapsedMs + 100); });
}

bool Partners::ExitPlayerVehicle(bool approachTarget)
{
    const int pl = GET_PLAYER_ACTOR(0);
    if (pl <= 0 || !ACTOR_DEFINED(pl) || !IS_CHAR_IN_ANY_CAR(pl)) return false;

    const CVector plPos = GetPlayerPosition();
    // V159: se eu sou PASSAGEIRO, quem esta no volante da minha viatura NAO desce (qualquer parceiro, nao so o motorista atribuido)
    const int plCarX = ACTOR_USED_CAR(pl);
    const int plDriverX = (plCarX > 0 && CAR_DEFINED(plCarX)) ? GET_DRIVER_OF_CAR(plCarX) : -1;
    const bool plIsPassenger = plDriverX > 0 && plDriverX != pl;
    std::vector<int> exiting;
    for (auto ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref) || ACTOR_DEAD(ped->ref)) continue;
        if (IsDrivePartner(ped->ref)) continue;
        if (plIsPassenger && ped->ref == plDriverX) continue;
        if (!IS_CHAR_IN_ANY_CAR(ped->ref)) continue;
        if (DistanceFromPed(ped->ref, plPos) > 7.0) continue;   // so quem esta na MINHA viatura
        EXIT_CAR_AS_ACTOR(ped->ref);                              // sai pela porta (animacao), nao teleporta
        exiting.push_back(ped->ref);
    }
    if (exiting.empty()) return false;

    (void)approachTarget; // "chegar perto" agora e o botao "Mandar aproximar" no menu de abordagem

    // Espera TODOS descerem e a porta fechar antes de assumir o parceiro (antes limpava a task aos 2,5 s,
    // no meio da animacao de sair, e o parceiro ficava meio sentado). Depois solta qualquer animacao.
    g_partnersWaiting = true;
    DualPatrol::SetUnitsPaused(true);
    ExitWaitStep(exiting, 0);
    return true;
}

// --- Mandar aproximar ---
struct ApproachState
{
    std::vector<int> walkers;      // aproximam do abordado
    std::vector<int> aimers;       // (modo Mira) um parceiro fica mirando, como na revista
    std::vector<CVector> lastPos;  // anti-travada: posicao na ultima conferencia (mesmo indice de walkers)
    int target = -1;
    int mode = 0;                  // 0=off 1=mira 2=mirar andando
    float dist = 1.0f;             // metros
};

static bool s_approachRunning = false;      // V99: a aproximacao esta em andamento
static std::map<int, int> s_approachWeapon; // arma que o parceiro tinha NA MAO ao receber a ordem (0 = nenhuma)

// Garante que o parceiro continue com a arma na mao enquanto anda (a ordem de andar nao pode guardar a arma)
static void KeepApproachWeapon(int r)
{
    if (!SafeActor(r) || IS_CHAR_IN_ANY_CAR(r)) return;
    auto it = s_approachWeapon.find(r);
    if (it == s_approachWeapon.end() || it->second <= 0) return;
    if (GET_CURRENT_CHAR_WEAPON(r) != it->second)
        SET_CURRENT_ACTOR_WEAPON(r, it->second);
}

static void ApproachGoTo(int r, int target, float dist)
{
    if (!SafeActor(r) || !SafeActor(target)) return;
    CVector tp = GetPedPositionWithOffset(target, CVector(0, 0, 0));
    CVector pp = GetPedPositionWithOffset(r, CVector(0, 0, 0));
    float dx = pp.x - tp.x, dy = pp.y - tp.y;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.01f) return;
    TASK_GO_TO_COORD_ANY_MEANS(r, tp.x + dx / len * dist, tp.y + dy / len * dist, tp.z, 4, false);
}

// Passo de 100 ms.
static void ApproachStep(ApproachState st, int elapsedMs)
{
    const bool targetOk = SafeActor(st.target) && !ACTOR_DEAD(st.target);
    CVector tp = targetOk ? GetPedPositionWithOffset(st.target, CVector(0, 0, 0)) : CVector(0, 0, 0);
    const float arriveDist = st.dist + 0.8f;
    const bool timeout = elapsedMs >= 20000;

    ApproachState next = st;
    next.walkers.clear();
    next.lastPos.clear();

    for (size_t i = 0; i < st.walkers.size(); i++)
    {
        int r = st.walkers[i];
        if (!SafeActor(r) || ACTOR_DEAD(r) || IS_CHAR_IN_ANY_CAR(r)) continue;
        CVector pp = GetPedPositionWithOffset(r, CVector(0, 0, 0));
        bool arrived = !targetOk || timeout || distanceBetweenPoints(pp, tp) <= arriveDist;
        if (arrived)
        {
            ApplyWaitPose(r); // chegou na distancia definida: para de mirar e fica esperando
            WAIT(800, [r]() { ReapplyWaitPose(r); });
            continue;
        }

        CVector last = (i < st.lastPos.size()) ? st.lastPos[i] : pp;
        {
            // Andar normal: se parou no meio do caminho (task do jogo terminou/travou), manda andar de novo
            if (elapsedMs % 1000 == 0)
            {
                if (distanceBetweenPoints(pp, last) < 0.25f) ApproachGoTo(r, st.target, st.dist);
                last = pp;
            }
        }
        if (elapsedMs % 500 == 0) KeepApproachWeapon(r);
        next.walkers.push_back(r);
        next.lastPos.push_back(last);
    }

    // Mira: quando o parceiro que nao mirava chega na distancia, o que mirava para de mirar e aproxima tambem
    if (st.mode == 1 && !st.aimers.empty() && next.walkers.empty() && !timeout)
    {
        ApproachState go2 = next;
        go2.mode = 0;
        go2.aimers.clear();
        for (int r : st.aimers)
        {
            if (!SafeActor(r) || ACTOR_DEAD(r) || IS_CHAR_IN_ANY_CAR(r)) continue;
            CVector pp = GetPedPositionWithOffset(r, CVector(0, 0, 0));
            if (!targetOk || distanceBetweenPoints(pp, tp) <= st.dist + 0.8f)
            {
                ApplyWaitPose(r);
                WAIT(800, [r]() { ReapplyWaitPose(r); });
                continue;
            }
            REMOVE_ACTOR_FROM_GROUP(r);
            CLEAR_ACTOR_TASK(r);          // para de mirar
            ApproachGoTo(r, st.target, st.dist);
            KeepApproachWeapon(r);
            go2.walkers.push_back(r);
            go2.lastPos.push_back(pp);
        }
        if (go2.walkers.empty()) { s_approachRunning = false; return; }
        WAIT(100, [go2]() { ApproachStep(go2, 100); });
        return;
    }

    const bool done = next.walkers.empty() || timeout;
    if (done)
    {
        for (int r : st.aimers)
        {
            if (!SafeActor(r) || ACTOR_DEAD(r) || IS_CHAR_IN_ANY_CAR(r)) continue;
            ApplyWaitPose(r);
            WAIT(800, [r]() { ReapplyWaitPose(r); });
        }
    }
    else if (st.mode == 1 && targetOk && elapsedMs % 2000 == 0)
    {
        for (int r : st.aimers)
            if (SafeActor(r) && !ACTOR_DEAD(r) && !IS_CHAR_IN_ANY_CAR(r)) AIM_AT_ACTOR(r, st.target, 3000); // reaplica a cada 2 s (igual a revista)
    }
    if (done) { s_approachRunning = false; return; }
    WAIT(100, [next, elapsedMs]() { ApproachStep(next, elapsedMs + 100); });
}

// "Mandar aproximar": SO os meus parceiros, sem teleportar, ate a distancia configurada do abordado; ao chegar ficam
// esperando (IDLE_armed se "Idle armado" estiver ligado; senao parados).
//  Mira: um parceiro (o mais perto) mira como na revista enquanto os outros andam; com 1 parceiro so anda.
//  Quando os que andavam chegam, o que mirava para de mirar e tambem aproxima.
void Partners::ApproachPed(int targetRef)
{
    if (targetRef <= 0 || !SafeActor(targetRef) || ACTOR_DEAD(targetRef)) return;

    ApproachState st;
    st.target = targetRef;
    st.mode = PARTNER_APPROACH_AIM_MODE;
    int cm = PARTNER_APPROACH_DIST_CM;
    if (cm < 50) cm = 50;
    if (cm > 300) cm = 300;
    st.dist = cm / 100.0f;

    CVector tp = GetPedPositionWithOffset(targetRef, CVector(0, 0, 0));
    std::vector<int> elig;
    for (auto ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref) || ACTOR_DEAD(ped->ref)) continue;
        if (IsDrivePartner(ped->ref)) continue;
        if (IS_CHAR_IN_ANY_CAR(ped->ref) || ped->ref == targetRef) continue;
        elig.push_back(ped->ref);
    }
    if (elig.empty()) return;

    int aimer = -1;
    if (st.mode == 1 && elig.size() >= 2)
    {
        float best = 1e9f;
        for (int r : elig)
        {
            float d = distanceBetweenPoints(GetPedPositionWithOffset(r, CVector(0, 0, 0)), tp);
            if (d < best) { best = d; aimer = r; }
        }
    }
    else if (st.mode == 1) st.mode = 0; // 1 parceiro so: apenas aproxima, sem mirar

    for (int r : elig)
    {
        Ped* ped = Peds::GetPed(r);
        if (!ped || !Peds::IsValid(ped)) continue;
        const bool wasPosture = IsInPosture(r);
        s_approachWeapon[r] = GET_CURRENT_CHAR_WEAPON(r); // guarda a arma da mao para nao guardar ao andar
        PostureStop(ped, false);
        ped->SetAnim("", "");
        s_postureSuspendMs[r] = 25000;
        s_postureOutOfGroup[r] = false;

        // Quem vai MIRAR (aimer / mirar andando) continua no grupo e sem limpar a tarefa, igual ao parceiro que mira na
        // revista (fora do grupo e com a tarefa limpa ele perdia a arma na mao e a mira nao funcionava).
        const bool keepGroup = (r == aimer);
        if (keepGroup)
        {
            if (wasPosture) CLEAR_ACTOR_TASK(r); // solta o loop da postura antes de mirar
        }
        else
        {
            REMOVE_ACTOR_FROM_GROUP(r);
            CLEAR_ACTOR_TASK(r);
        }

        if (r == aimer) { st.aimers.push_back(r); continue; }
        CVector pp = GetPedPositionWithOffset(r, CVector(0, 0, 0));
        if (distanceBetweenPoints(pp, tp) <= st.dist + 0.8f)
        {
            ApplyWaitPose(r); // ja esta na distancia
            continue;
        }
        st.walkers.push_back(r);
        st.lastPos.push_back(pp);
        ApproachGoTo(r, targetRef, st.dist);
        KeepApproachWeapon(r);
    }
    s_approachRunning = false;
    if (st.walkers.empty() && st.aimers.empty()) return;
    // (sem walkers mas com aimer: o 1o passo converte o aimer em quem aproxima)
    if (aimer > 0 && !st.walkers.empty()) AIM_AT_ACTOR(aimer, targetRef, 3000);
    s_approachRunning = true;
    WAIT(100, [st]() { ApproachStep(st, 100); });
}

void Partners::MakePartnersFollow()
{
    s_holdStill.clear();   // V98: mandar seguir libera quem ficou parado depois da revista
    auto playerGroup = GET_PLAYER_GROUP(0);
    // Mesma regra do esperar: com o jogador no veiculo, parceiro que esta dentro da viatura nao e mexido.
    const int playerRefF = GET_PLAYER_ACTOR(0);
    const bool playerInCarF = playerRefF > 0 && ACTOR_DEFINED(playerRefF) && IS_CHAR_IN_ANY_CAR(playerRefF);
    std::vector<int> roleDeferred; // V86: com o jogador dirigindo, quem tem funcao embarca no banco certo (nao pelo grupo)
    for (auto ped : g_allPartners)
    {
        if (ped && Peds::IsValid(ped) && ACTOR_DEFINED(ped->ref))
        {
            if (IsDrivePartner(ped->ref))
                continue;
            if (playerInCarF && IS_CHAR_IN_ANY_CAR(ped->ref))
                continue;
            // Solta IDLE_armed antes de seguir (off ou on: ao seguir nao fica na postura)
            PostureStop(ped, false);
            ped->SetAnim("", "");
            s_postureSuspendMs[ped->ref] = 0;
            s_postureOutOfGroup[ped->ref] = false;
            s_postureStillMs[ped->ref] = 0;
            // Mesmo FIX do esperar: nao limpa task de quem esta no carro (ficaria em pe dentro dele)
            bool inCar = IS_CHAR_IN_ANY_CAR(ped->ref);
            if (!inCar)
                CLEAR_ACTOR_TASK(ped->ref);
            if (g_partnerAssignRolesEnabled && playerInCarF && !inCar && s_partnerRole.count(ped->ref))
            {
                roleDeferred.push_back(ped->ref);
                s_roleBoardUntil[ped->ref] = 0;
                s_followCooldownMs[ped->ref] = 0;
                continue;
            }
            PUT_ACTOR_IN_GROUP(playerGroup, ped->ref);
            s_followCooldownMs[ped->ref] = 0;
            if (!inCar && !ACTOR_DEAD(ped->ref))
            {
                int pa = GET_PLAYER_ACTOR(0);
                if (pa > 0 && ACTOR_DEFINED(pa) && !IS_CHAR_IN_ANY_CAR(pa))
                    TASK_FOLLOW_FOOTSTEPS(ped->ref, pa);
            }
        }
    }
    if (!roleDeferred.empty())
    {
        std::set<int> handled;
        const int carF = ACTOR_USED_CAR(playerRefF);
        BoardPartnersByRole(carF, playerRefF, handled, true);
        for (int r : roleDeferred)
            if (!handled.count(r) && SafeActor(r) && !ACTOR_DEAD(r))
                PUT_ACTOR_IN_GROUP(playerGroup, r);   // sem banco para a funcao / nao sou o motorista: grupo normal
    }
    DualPatrol::SetUnitsPaused(false);
}


// V98: depois de revistar, o parceiro fica parado onde esta (nao volta ao grupo) ate o jogador mandar seguir.
// So ele fica parado: nao liga o "esperando" geral (os outros parceiros continuam seguindo).
void Partners::HoldPartnerStill(int partnerRef)
{
    if (partnerRef <= 0 || !SafeActor(partnerRef) || ACTOR_DEAD(partnerRef) || IS_CHAR_IN_ANY_CAR(partnerRef)) return;
    s_holdStill.insert(partnerRef);
    const bool wasWaiting = g_partnersWaiting;
    ApplyWaitPose(partnerRef);
    g_partnersWaiting = wasWaiting;
    WAIT(800, [partnerRef]() {
        if (!s_holdStill.count(partnerRef)) return;
        const bool w = g_partnersWaiting;
        ReapplyWaitPose(partnerRef);
        g_partnersWaiting = w;
    });
}

bool Partners::AnyPartnerNear(CVector pos, float dist)
{
    for (auto ped : g_allPartners)
    {
        if (!ped || !Peds::IsValid(ped) || !SafeActor(ped->ref) || ACTOR_DEAD(ped->ref)) continue;
        if (IS_CHAR_IN_ANY_CAR(ped->ref)) continue;
        if (distanceBetweenPoints(GetPedPositionWithOffset(ped->ref, CVector(0, 0, 0)), pos) <= dist) return true;
    }
    return false;
}

bool Partners::IsApproachRunning()
{
    return s_approachRunning;
}

// ---------------------------------------------------------------------------------------------------------------
// V99: menu "Auto abordagem": ordem + tempo de cada etapa
// ---------------------------------------------------------------------------------------------------------------
static const char* AutoApproachStepKey(int i)
{
    switch (i)
    {
        case AA_FRISK: return "t_aa_frisk";
        case AA_RG:    return "t_aa_ask_id";
        case AA_CNH:   return "t_aa_ask_license";
        default:       return "t_aa_talk";
    }
}

static const std::vector<int>& AutoApproachDelayValues()
{
    static const std::vector<int> v = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 15, 20, 25, 30, 40, 50, 60 };
    return v;
}

static void OpenAutoApproachStepMenu(int step)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText(AutoApproachStepKey(step)), "");

    {
        // seta pro lado: Off, 1, 2, 3, 4, 5 (o indice e igual ao valor)
        auto options = window->AddOptions(GetTranslatedText("t_aa_order"));
        options->AddOption(0, GetTranslatedText("t_off"));
        for (int n = 1; n <= 5; n++)
            options->AddOption(n, std::to_string(n));
        options->SetOptionIndex(g_autoApproachOrder[step]);
        options->onValueChange->Add([options, step]() {
            g_autoApproachOrder[step] = options->GetCurrentOptionValue();
            if (modData) modData->SaveSettings();
        });
    }

    {
        // tempo (s) contado do INICIO desta etapa ate comecar a proxima
        const auto& vals = AutoApproachDelayValues();
        auto options = window->AddOptions(GetTranslatedText("t_aa_time"));
        int idx = 0;
        for (size_t i = 0; i < vals.size(); i++)
        {
            options->AddOption(vals[i], std::to_string(vals[i]) + " s");
            if (vals[i] <= g_autoApproachDelaySec[step]) idx = (int)i;
        }
        options->SetOptionIndex(idx);
        options->onValueChange->Add([options, step]() {
            g_autoApproachDelaySec[step] = options->GetCurrentOptionValue();
            if (modData) modData->SaveSettings();
        });
    }

    {
        window->AddButton(GetTranslatedText("t_back"), [window]() {
            window->Close();
            Partners::OpenAutoApproachMenu();
        });
    }
}

void Partners::OpenAutoApproachMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_auto_pullover"), "");

    {
        auto options = window->AddOptions(GetTranslatedText("t_aa_enable"));
        options->AddOption(0, GetTranslatedText("t_off"));
        options->AddOption(1, GetTranslatedText("t_on"));
        options->SetOptionIndex(g_partnerAutoApproachEnabled ? 1 : 0);
        options->onValueChange->Add([options]() {
            g_partnerAutoApproachEnabled = (options->GetCurrentOptionValue() == 1);
            if (modData) modData->SaveSettings();
        });
    }

    for (int i = 0; i < AA_COUNT; i++)
    {
        std::string label = GetTranslatedText(AutoApproachStepKey(i));
        label += "  [";
        label += (g_autoApproachOrder[i] > 0) ? std::to_string(g_autoApproachOrder[i]) : GetTranslatedText("t_off");
        label += " | " + std::to_string(g_autoApproachDelaySec[i]) + " s]";
        window->AddButton(label, [window, i]() {
            window->Close();
            OpenAutoApproachStepMenu(i);
        });
    }

    {
        window->AddButton(GetTranslatedText("t_back"), [window]() {
            window->Close();
            Partners::CreateSpawnPartnerMenu();
        });
    }
}
