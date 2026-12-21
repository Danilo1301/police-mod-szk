#include "Pullover.h"
#include "Partners.h"
#include <memory>
#include <functional>
#include "VoiceSettings.h"
#include "RadioSounds.h"

#include <cmath>
#include "simpleGta.h"

#include "Peds.h"
#include "CleoFunctions.h"
#include "Criminals.h"
#include "ModelLoader.h"
#include "Vehicles.h"
#include "PoliceVehicles.h"
#include "Trunk.h"
#include "BottomMessage.h"
#include "TopMessage.h"
#include "ScriptTask.h"
#include "Chase.h"
#include "RadioWindow.h"
#include "Escort.h"
#include "DocsWindow.h"
#include "FriskPanel.h"
#include "AudioCollection.h"
#include "RadioSounds.h"
#include "RGWindow.h"
#include "CNHWindow.h"
#include "TicketWindow.h"
#include "FriskWindow.h"
#include "Conversas.h"
#include "Bafometro.h"
#include "BackupUnits.h"
#include "callouts/ScientificPoliceCallout.h"

static void TryDismissEmergencyIfNoPatients()
{
    for (auto& kv : Peds::GetPedsMap())
    {
        auto* ped = kv.second;
        if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) continue;
        if (ped->flags.isRescuePatient) return;
    }
    BackupUnits::DismissStaticEmergency();
}


static IWindow* g_currentPedMenuWindow = nullptr;
static IWindow* g_currentVehicleMenuWindow = nullptr;

static void ClosePedMenuIfOpen()
{
    // Zera o ponteiro ANTES do Close para evitar double-destroy
    auto* w = g_currentPedMenuWindow;
    g_currentPedMenuWindow = nullptr;
    if (w)
        w->Close();
}

static void CloseVehicleMenuIfOpen()
{
    // Zera o ponteiro ANTES do Close para evitar double-destroy
    auto* w = g_currentVehicleMenuWindow;
    g_currentVehicleMenuWindow = nullptr;
    if (w)
        w->Close();
}

// Fecha a janela e limpa o ponteiro global se for a de abordagem atual
// true so quando vem do widget da mao (OnClickWidget) — permite abrir menu
// false em ordem de parada / abordagem / fuga: nao abre menu automaticamente
static bool s_allowOpenMenuOnPullover = false;

static void SafeCloseMenuWindow(IWindow* window)
{
    if (!window)
        return;
    if (g_currentPedMenuWindow == window)
        g_currentPedMenuWindow = nullptr;
    if (g_currentVehicleMenuWindow == window)
        g_currentVehicleMenuWindow = nullptr;
    // Fecha no proximo tick — evita SIGILL destruir IWindow no meio do callback do botao
    WAIT(0, [window]() {
        if (window)
            window->Close();
    });
}

#include "Partners.h"
#include "AIController.h"
#include "AIMedic.h"
#include "DualPatrol.h"
#include "pch.h"
#include <cmath>
#include "simpleGta.h"

int aimingPed = NO_PED_FOUND;

void CheckAimingPed()
{
    aimingPed = Pullover::FindAimingPed();
}


// Widget 7 = botão de buzina original do GTA (mesmo do mod antigo)
static const int HORN_WIDGET_ID = 7;


static void PlayPedStopVoice()
{
    if (!VoiceSettings::Pullover()) return;
    int id = 1 + (rand() % 5);
    auto* g = AudioCollection::GetGroup(std::string("ped_stop_") + std::to_string(id));
    if (!g) return;
    auto* a = g->GetRandomAudio();
    if (a) RadioSounds::PlayVoiceDontStop(a); // nao interrompe ocorrencia
}
static void PlayPedFleeVoice()
{
    if (!VoiceSettings::Pullover()) return;
    int id = 1 + (rand() % 3);
    auto* g = AudioCollection::GetGroup(std::string("ped_flee_") + std::to_string(id));
    if (!g) return;
    auto* a = g->GetRandomAudio();
    if (a) RadioSounds::PlayVoiceDontStop(a);
}
// Depois que parou/se rendeu: "ta bom, parei" / "perdi, perdi"
static void PlayPedSurrenderVoice()
{
    if (!VoiceSettings::Pullover()) return;
    int id = 1 + (rand() % 5);
    auto* g = AudioCollection::GetGroup(std::string("ped_surrender_") + std::to_string(id));
    if (!g) return;
    auto* a = g->GetRandomAudio();
    if (a) RadioSounds::PlayVoiceDontStop(a);
}


void Pullover::Update()
{
    int dt = menuSZK ? menuSZK->deltaTime : 16;

    static int accumulatorMs = 0;
    accumulatorMs += dt;

    if (accumulatorMs >= 300)
    {
        accumulatorMs = 0;
        CheckAimingPed();
    }

    // Buzina:
    // - Ped ja rendido: deita no chao
    // - Ped armado hostil: rola chance_of_armed_surrender (SO na buzina)
    int player = GET_PLAYER_ACTOR(0);
    bool onFoot = ACTOR_DEFINED(player) && !IS_CHAR_IN_ANY_CAR(player);

    static bool lastHornPressed = false;
    bool hornNow = false;

    if (onFoot && aimingPed != NO_PED_FOUND)
    {
        auto* ped = Peds::GetPed(aimingPed);
        bool valid = ped && Peds::IsValid(ped) && ACTOR_DEFINED(ped->ref)
            && !ped->flags.isInconcious
            && !ped->flags.isHandcuffed;

        if (valid)
        {
            hornNow = IS_WIDGET_PRESSED(HORN_WIDGET_ID);

            if (hornNow && !lastHornPressed)
            {
                // Armado hostil ainda nao rendido: chance de se render SO na buzina
                if (ped->flags.willKillCops && !ped->flags.hasSurrended)
                {
                    if (calculateProbability(CHANCE_ARMED_SURRENDER))
                    {
                        ped->flags.willKillCops = false;
                        ped->flags.willSurrender = true;
                        ped->flags.hasSurrended = true;
                        ped->flags.isFleeing = false;
                        ped->flags.showWidget = true;
                        CLEAR_ACTOR_TASK(ped->ref);
                        Partners::OnTargetStopped(ped->ref);
                        ped->SetAnim("car_hookertalk", "PED");
                        FREEZE_CHAR_POSITION(ped->ref, false);
                        AudioCollection::PlayAsVoice(audioLieDown);
                        RUNSTOP_MSG("t_armed_suspect_surrendered", 3000);
                    }
                    else
                    {
                        // Nao se rendeu — continua atirando
                        KILL_ACTOR(ped->ref, GetPlayerActor());
                        BottomMessage::SetMessage(GetTranslatedText("t_armed_suspect_did_not_surrender"), 2500);
                    }
                }
                else if (ped->flags.hasSurrended)
                {
                    // Ja rendido: deitar no chao
                    ped->SetAnim("car_hookertalk", "PED");
                    ped->flags.isFleeing = false;
                    AudioCollection::PlayAsVoice(audioLieDown);
                }
            }
        }
    }

    lastHornPressed = hornNow;
}

void Pullover::SetAllowOpenMenu(bool allow)
{
    s_allowOpenMenuOnPullover = allow;
}

void Pullover::OnClickWidget()
{
    fileLog->Log("Clicked pullover widget");

    int playerActor = GET_PLAYER_ACTOR(0);

    // Widget de cima = so ordem de parada. Menu SO na maozinha do veiculo/ped (Vehicle.cpp / Ped.cpp).
    SetAllowOpenMenu(false);
    if(IS_CHAR_IN_ANY_CAR(playerActor))
    {
        TryPulloverFromVehicle();
    } else {
        TryPulloverOnFoot();
    }

    blockInput = !blockInput;
}

// Lado (nao atras): usado no fallback a pe — nunca aborda quem esta atras
static bool IsTargetNotBehindPlayer(int playerActor, const CVector& targetPos, float maxDist)
{
    if (!ACTOR_DEFINED(playerActor)) return false;
    auto playerPos = GetPlayerPosition();
    float dist = (float)distanceBetweenPoints(playerPos, targetPos);
    if (dist > maxDist || dist < 0.4f) return false;

    float fx = 0, fy = 0, fz = 0;
    STORE_COORDS_FROM_ACTOR_WITH_OFFSET(playerActor, 0.0f, 1.0f, 0.0f, &fx, &fy, &fz);
    float dx = fx - playerPos.x;
    float dy = fy - playerPos.y;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.001f) return false;
    dx /= len; dy /= len;

    float tx = targetPos.x - playerPos.x;
    float ty = targetPos.y - playerPos.y;
    float tlen = sqrtf(tx * tx + ty * ty);
    if (tlen < 0.001f) return false;
    float dot = (dx * tx + dy * ty) / tlen;
    // rejeita atras puro (dot < -0.15 ~= > ~100 deg)
    return dot > -0.15f;
}

// Nunca abordar parceiros, dual patrol, backup / unidades do mod
static bool IsPulloverProtectedPed(Ped* ped)
{
    if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) return true;
    if (Partners::IsPartner(ped->ref)) return true;

    // Dentro de viatura de dual patrol / backup / transporte
    if (IS_CHAR_IN_ANY_CAR(ped->ref))
    {
        int car = ped->GetCurrentCar();
        if (car > 0 && CAR_DEFINED(car))
        {
            auto* v = Vehicles::GetVehicle(car);
            if (v && Vehicles::IsValid(v))
            {
                if (v->flags.isDualPatrol || v->flags.isBackup || v->flags.isTransportUnit)
                    return true;
            }
        }
    }
    else
    {
        // A pe: se o veiculo "owned" e de unidade do mod
        if (ped->vehicleOwned > 0 && CAR_DEFINED(ped->vehicleOwned))
        {
            auto* v = Vehicles::GetVehicle(ped->vehicleOwned);
            if (v && Vehicles::IsValid(v))
            {
                if (v->flags.isDualPatrol || v->flags.isBackup || v->flags.isTransportUnit)
                    return true;
            }
        }
    }
    return false;
}

void Pullover::TryPulloverFromVehicle()
{
    // De dentro do carro: alcance 2x (antes 10.5 -> 21.0)
    // requireInFront=true: so alvos a frente; escolhe o mais proximo (ped ou veiculo)
    TryPulloverClosestTarget(21.0f, true);
}

void Pullover::TryPulloverOnFoot()
{
    fileLog->Log("try pullover on foot");

    if(aimingPed != NO_PED_FOUND)
    {
        auto ped = Peds::GetPed(aimingPed);
        if (ped && !IsPulloverProtectedPed(ped))
        {
            PulloverPed(ped, false);
            aimingPed = NO_PED_FOUND;
            return;
        }
        aimingPed = NO_PED_FOUND;
        // se mira em parceiro, cai no closest normal
    }

    // A pe: prioridade FRENTE ate 10m; se nao tiver, lado (nunca atras)
    TryPulloverClosestTarget(10.0f, false);
}


// Alvo a frente do jogador: cone ~75deg, ate frontMaxDist metros
static bool IsTargetInFrontOfPlayer(int playerActor, const CVector& targetPos, float frontMaxDist)
{
    if (!ACTOR_DEFINED(playerActor)) return false;
    auto playerPos = GetPlayerPosition();
    float dist = (float)distanceBetweenPoints(playerPos, targetPos);
    if (dist > frontMaxDist || dist < 0.4f) return false;

    float fx = 0, fy = 0, fz = 0;
    STORE_COORDS_FROM_ACTOR_WITH_OFFSET(playerActor, 0.0f, 1.0f, 0.0f, &fx, &fy, &fz);
    float dx = fx - playerPos.x;
    float dy = fy - playerPos.y;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.001f) return false;
    dx /= len; dy /= len;

    float tx = targetPos.x - playerPos.x;
    float ty = targetPos.y - playerPos.y;
    float tlen = sqrtf(tx * tx + ty * ty);
    if (tlen < 0.001f) return false;
    float dot = (dx * tx + dy * ty) / tlen;
    // ~60 graus a frente (mais estrito que 0.30)
    return dot >= 0.50f;
}





// Escolhe so o alvo mais proximo: pedestre a pe OU veiculo (nunca os dois)
static bool PulloverClosestTargetImpl(float maxDistance, bool requireInFront, bool skipFleeing)
{
    int playerActor = GET_PLAYER_ACTOR(0);
    if (!ACTOR_DEFINED(playerActor)) return false;
    auto playerPos = GetPlayerPosition();
    bool fromVehicle = IS_CHAR_IN_ANY_CAR(playerActor);

    // Pass 1: prioridade FRENTE (a pe: ate 10m; carro: ate maxDistance/15)
    // Pass 2: se nada a frente, so LADO (nunca atras) no mesmo raio
    const float frontRange = fromVehicle
        ? ((maxDistance < 15.0f) ? maxDistance : 15.0f)
        : ((maxDistance < 10.0f) ? maxDistance : 10.0f);

    auto considerPed = [&](Ped* ped, float range, bool onlyFront, Ped*& best, double& bestDist) {
        if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) return;
        if (ped->ref == playerActor) return;
        if (IsPulloverProtectedPed(ped)) return; // parceiro / dual / backup
        if (IS_CHAR_IN_ANY_CAR(ped->ref)) return;
        if (ped->flags.hasSurrended && !ped->flags.isFleeing) return;
        if (skipFleeing && ped->flags.isFleeing) return;
        auto pedPos = GetPedPosition(ped->ref);
        double dist = distanceBetweenPoints(playerPos, pedPos);
        if (dist > range) return;
        if (onlyFront && !IsTargetInFrontOfPlayer(playerActor, pedPos, range)) return;
        if (dist < bestDist) { bestDist = dist; best = ped; }
    };

    auto considerCar = [&](Vehicle* vehicle, float range, bool onlyFront, Vehicle*& best, double& bestDist) {
        if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref)) return;
        if (vehicle->IsPlayerInside()) return;
        if (skipFleeing && Chase::IsVehicleRunningFromCops(vehicle)) return;
        auto carPos = GetCarPosition(vehicle->ref);
        double dist = distanceBetweenPoints(playerPos, carPos);
        if (dist > range) return;
        if (onlyFront && !IsTargetInFrontOfPlayer(playerActor, carPos, range)) return;
        if (dist < bestDist) { bestDist = dist; best = vehicle; }
    };

    Ped* closestPed = nullptr;
    Vehicle* closestCar = nullptr;
    double bestPedDist = 1e9;
    double bestCarDist = 1e9;

    // --- PASS 1: frente ---
    for (auto& pair : Peds::GetPedsMap())
        considerPed(pair.second, frontRange, true, closestPed, bestPedDist);
    {
        auto vehicles = Vehicles::GetAllCarsInSphere(playerPos, frontRange);
        for (auto vehicle : vehicles)
            considerCar(vehicle, frontRange, true, closestCar, bestCarDist);
    }

    // --- PASS 2: se nada a frente, LADO (nunca atras) no raio frontRange ---
    if (!closestPed && !closestCar && !requireInFront)
    {
        bestPedDist = frontRange;
        bestCarDist = frontRange;
        for (auto& pair : Peds::GetPedsMap())
        {
            Ped* ped = pair.second;
            if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) continue;
            if (ped->ref == playerActor) continue;
            if (IsPulloverProtectedPed(ped)) continue;
            if (IS_CHAR_IN_ANY_CAR(ped->ref)) continue;
            if (ped->flags.hasSurrended && !ped->flags.isFleeing) continue;
            if (skipFleeing && ped->flags.isFleeing) continue;
            auto pedPos = GetPedPosition(ped->ref);
            double dist = distanceBetweenPoints(playerPos, pedPos);
            if (dist > frontRange) continue;
            if (!IsTargetNotBehindPlayer(playerActor, pedPos, frontRange)) continue;
            if (dist < bestPedDist) { bestPedDist = dist; closestPed = ped; }
        }
        auto vehicles = Vehicles::GetAllCarsInSphere(playerPos, frontRange);
        for (auto vehicle : vehicles)
        {
            if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref)) continue;
            if (vehicle->IsPlayerInside()) continue;
            if (vehicle->flags.isDualPatrol || vehicle->flags.isBackup || vehicle->flags.isTransportUnit) continue;
            if (skipFleeing && Chase::IsVehicleRunningFromCops(vehicle)) continue;
            auto carPos = GetCarPosition(vehicle->ref);
            double dist = distanceBetweenPoints(playerPos, carPos);
            if (dist > frontRange) continue;
            if (!IsTargetNotBehindPlayer(playerActor, carPos, frontRange)) continue;
            if (dist < bestCarDist) { bestCarDist = dist; closestCar = vehicle; }
        }
    }

    // Escolhe o mais perto entre ped e veiculo
    if (closestPed && closestCar)
    {
        if (bestPedDist <= bestCarDist)
            Pullover::PulloverPed(closestPed, fromVehicle);
        else
            Pullover::PulloverVehicle(closestCar, fromVehicle);
        return true;
    }
    else if (closestPed)
    {
        Pullover::PulloverPed(closestPed, fromVehicle);
        return true;
    }
    else if (closestCar)
    {
        Pullover::PulloverVehicle(closestCar, fromVehicle);
        return true;
    }
    return false;
}

// Ordem de parada: o alvo NOVO (que ainda nao esta fugindo) tem prioridade.
// Antes, um suspeito/veiculo que ja fugia e estava mais perto "roubava" a ordem
// e os outros nao rolavam a chance de fuga. So se nao houver nenhum alvo novo
// a ordem vai para quem ja esta fugindo (manda parar / render).
void Pullover::TryPulloverClosestTarget(float maxDistance, bool requireInFront)
{
    if (PulloverClosestTargetImpl(maxDistance, requireInFront, true))
        return;
    PulloverClosestTargetImpl(maxDistance, requireInFront, false);
}

Vehicle* Pullover::FindVehicleInFront(float maxDistance)
{
    int playerActor = GET_PLAYER_ACTOR(0);
    if (!ACTOR_DEFINED(playerActor)) return nullptr;
    auto playerPos = GetPlayerPosition();

    Vehicle* best = nullptr;
    double bestDist = 1e9;
    auto vehicles = Vehicles::GetAllCarsInSphere(playerPos, maxDistance);
    for (auto vehicle : vehicles)
    {
        if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref)) continue;
        if (vehicle->IsPlayerInside()) continue;   // nunca a propria viatura
        if (vehicle->flags.isDualPatrol || vehicle->flags.isBackup || vehicle->flags.isTransportUnit) continue;
        auto carPos = GetCarPosition(vehicle->ref);
        double dist = distanceBetweenPoints(playerPos, carPos);
        if (dist > maxDistance) continue;
        if (!IsTargetInFrontOfPlayer(playerActor, carPos, maxDistance)) continue;
        if (dist < bestDist) { bestDist = dist; best = vehicle; }
    }
    return best;
}

bool Pullover::HasClosestTarget(float maxDistance, bool requireInFront)
{
    int playerActor = GET_PLAYER_ACTOR(0);
    if (!ACTOR_DEFINED(playerActor)) return false;
    auto playerPos = GetPlayerPosition();
    const float frontRange = (maxDistance < 15.0f) ? maxDistance : 15.0f;

    // 1) alguem a frente?
    for (auto& pair : Peds::GetPedsMap())
    {
        Ped* ped = pair.second;
        if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) continue;
        if (ped->ref == playerActor) continue;
        if (IS_CHAR_IN_ANY_CAR(ped->ref)) continue;
        if (ped->flags.hasSurrended && !ped->flags.isFleeing) continue;
        auto pedPos = GetPedPosition(ped->ref);
        if (IsTargetInFrontOfPlayer(playerActor, pedPos, frontRange))
            return true;
    }
    {
        auto vehicles = Vehicles::GetAllCarsInSphere(playerPos, frontRange);
        for (auto vehicle : vehicles)
        {
            if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref)) continue;
            if (vehicle->IsPlayerInside()) continue;
            auto carPos = GetCarPosition(vehicle->ref);
            if (IsTargetInFrontOfPlayer(playerActor, carPos, frontRange))
                return true;
        }
    }

    // 2) se pediu so frente e nao achou, ainda permite lado (mesmo comportamento do Try*)
    for (auto& pair : Peds::GetPedsMap())
    {
        Ped* ped = pair.second;
        if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) continue;
        if (ped->ref == playerActor) continue;
        if (IS_CHAR_IN_ANY_CAR(ped->ref)) continue;
        if (ped->flags.hasSurrended && !ped->flags.isFleeing) continue;
        auto pedPos = GetPedPosition(ped->ref);
        if (distanceBetweenPoints(playerPos, pedPos) <= maxDistance)
            return true;
    }
    auto vehicles = Vehicles::GetAllCarsInSphere(playerPos, maxDistance);
    for (auto vehicle : vehicles)
    {
        if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref)) continue;
        if (vehicle->IsPlayerInside()) continue;
        auto carPos = GetCarPosition(vehicle->ref);
        if (distanceBetweenPoints(playerPos, carPos) <= maxDistance)
            return true;
    }
    return false;
}


void Pullover::TryPulloverClosestPed(float maxDistance, bool requireInFront)
{
    int playerActor = GET_PLAYER_ACTOR(0);
    auto playerPos = GetPlayerPosition();

    Ped* closest = nullptr;
    double bestDist = maxDistance;

    for (auto& pair : Peds::GetPedsMap())
    {
        Ped* ped = pair.second;
        if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) continue;
        if (ped->ref == playerActor) continue;
        if (IsPulloverProtectedPed(ped)) continue;
        if (IS_CHAR_IN_ANY_CAR(ped->ref)) continue;
        if (ped->flags.hasSurrended) continue;

        auto pedPos = GetPedPosition(ped->ref);
        double dist = distanceBetweenPoints(playerPos, pedPos);
        if (dist > maxDistance) continue;

        if (requireInFront)
        {
            if (!IsTargetInFrontOfPlayer(playerActor, pedPos, maxDistance)) continue;
        }
        else
        {
            // a pe sem require: nunca atras
            if (!IsTargetNotBehindPlayer(playerActor, pedPos, maxDistance)) continue;
        }

        if (dist < bestDist)
        {
            bestDist = dist;
            closest = ped;
        }
    }

    if (closest)
    {
        bool fromVehicle = IS_CHAR_IN_ANY_CAR(playerActor);
        PulloverPed(closest, fromVehicle);
    }
}

void Pullover::TryPulloverClosestVehicle()
{
    int playerActor = GET_PLAYER_ACTOR(0);
    auto playerPos = GetPlayerPosition();

    // A pe: 4m | Da viatura: 7m + 50% = 10.5m
    float maxRange = 4.0f;
    if (IS_CHAR_IN_ANY_CAR(playerActor))
        maxRange = 10.5f;

    // Carros no raio ao redor do player
    auto vehicles = Vehicles::GetAllCarsInSphere(playerPos, maxRange);

    Vehicle* closestCar = nullptr;
    double bestDist = maxRange;

    // Ponto a frente / atras do player para filtrar so quem esta NA FRENTE
    float fx=0, fy=0, fz=0;
    STORE_COORDS_FROM_ACTOR_WITH_OFFSET(playerActor, 0.0f, 5.0f, 0.0f, &fx, &fy, &fz);
    float bx=0, by=0, bz=0;
    STORE_COORDS_FROM_ACTOR_WITH_OFFSET(playerActor, 0.0f, -3.0f, 0.0f, &bx, &by, &bz);

    for (auto vehicle : vehicles)
    {
        if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref)) continue;
        if (vehicle->IsPlayerInside()) continue;

        auto carPos = GetCarPosition(vehicle->ref);
        double dist = distanceBetweenPoints(playerPos, carPos);
        if (dist > maxRange) continue;

        // So veiculos a frente do player
        double distFront = distanceBetweenPoints(CVector(fx, fy, fz), carPos);
        double distBack = distanceBetweenPoints(CVector(bx, by, bz), carPos);
        if (distFront > distBack) continue;

        if (dist < bestDist)
        {
            bestDist = dist;
            closestCar = vehicle;
        }
    }

    if (closestCar == nullptr)
        return;

    bool fromVehicle = IS_CHAR_IN_ANY_CAR(playerActor);
    PulloverVehicle(closestCar, fromVehicle);
}

void Pullover::PulloverPed(Ped* ped)
{
    PulloverPed(ped, false);
}

void Pullover::PulloverPed(Ped* ped, bool fromVehicle)
{
    if(!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) return;

    // Nunca aborda parceiro / dual patrol / backup
    if (IsPulloverProtectedPed(ped))
    {
        fileLog->Log("PulloverPed: ignored protected ped");
        return;
    }

    if(ped->flags.isInconcious)
    {
        menuDebug->AddLine("~g~pull over ped incounsious");
        ped->flags.showWidget = true;
        return;
    }

    // Se ja esta fugindo: ordem de parada
    if(ped->flags.isFleeing)
    {
        // Armado hostil: NAO rende aqui — so na buzina
        if (ped->flags.willKillCops)
        {
            ped->ShowBlip(COLOR_CRIMINAL);
            Criminals::AddCriminal(ped);
            KILL_ACTOR(ped->ref, GetPlayerActor());
            BottomMessage::SetMessage(GetTranslatedText("t_armed_suspect_honk_to_make_surrender"), 2500);
            return;
        }

        // Mesmo audio da abordagem normal (viatura = pull_over_vehicle, a pe = pull_over_ped)
        if (fromVehicle)
            AudioCollection::PlayAsVoice(audioPulloverCar);
        else
            AudioCollection::PlayAsVoice(audioPulloverPed);
        if (ped && !IS_CHAR_IN_ANY_CAR(ped->ref))
        {
            int pref = ped->ref;
            WAIT(1200, [pref]() {
                auto* p = Peds::GetPed(pref);
                if (!p || !Peds::IsValid(p)) return;
                if (p->flags.willKillCops) return; // armado/atirando: nenhum audio
                if (p->flags.isFleeing)
                    PlayPedFleeVoice();
                else if (p->flags.hasSurrended) {
                    PlayPedStopVoice();
                    // depois da mensagem de parada: "ta bom, parei" / "perdi"
                    WAIT(1500, []() { PlayPedSurrenderVoice(); });
                }
            });
        }

        ped->flags.isFleeing = false;
        ped->flags.willKillCops = false;
        ped->flags.hasSurrended = true;
        ped->flags.showWidget = true;
        CLEAR_ACTOR_TASK(ped->ref);
        Partners::OnTargetStopped(ped->ref);
        ped->SetCanDoHandsup();
        ped->ShowBlip(COLOR_CRIMINAL);
        Criminals::AddCriminal(ped);
        RUNSTOP_MSG("t_suspect_surrendered", 3000);
        PlayPedSurrenderVoice();
        return;
    }

    // Abordagem normal: de dentro da viatura = mesmo som dos pedestres normais (pull_over_vehicle)
    if (fromVehicle)
        AudioCollection::PlayAsVoice(audioPulloverCar);
    else
        AudioCollection::PlayAsVoice(audioPulloverPed);
        if (ped && !IS_CHAR_IN_ANY_CAR(ped->ref))
        {
            int pref = ped->ref;
            WAIT(1200, [pref]() {
                auto* p = Peds::GetPed(pref);
                if (!p || !Peds::IsValid(p)) return;
                if (p->flags.willKillCops) return; // armado/atirando: nenhum audio
                if (p->flags.isFleeing)
                    PlayPedFleeVoice();
                else if (p->flags.hasSurrended) {
                    PlayPedStopVoice();
                    // depois da mensagem de parada: "ta bom, parei" / "perdi"
                    WAIT(1500, []() { PlayPedSurrenderVoice(); });
                }
            });
        }

    menuDebug->AddLine("~g~pull over ped");

    // Armado / hostil: NAO rende na abordagem — so atira ate a buzina (chance_of_armed_surrender)
    if(ped->flags.willSurrender == false && ped->flags.willKillCops == true)
    {
        ped->ShowBlip(COLOR_CRIMINAL);
        Criminals::AddCriminal(ped);
        ped->flags.hasSurrended = false;
        ped->flags.showWidget = true;

        ModelLoader::AddModelToLoad(346);
        ModelLoader::LoadAll([ped]() {
            if (ped && Peds::IsValid(ped) && ACTOR_DEFINED(ped->ref))
                GIVE_ACTOR_WEAPON(ped->ref, 22, 500);
        });

        KILL_ACTOR(ped->ref, GetPlayerActor());
        BottomMessage::SetMessage(GetTranslatedText("t_armed_suspect_honk_to_make_surrender"), 3000);
        return;
    }

    // Chance de o pedestre a pe fugir NA HORA da abordagem (ajustavel no settings.ini)
    // Invasao/callout com canFleeAfterSurrender: multiplica por 3
    {
    float runNowChance = CHANCE_PEDESTRIAN_RUNNING_AWAY_WHEN_APPROACHED;
    if (ped->flags.canFleeAfterSurrender)
    {
        runNowChance *= 3.0f;
        if (runNowChance > 1.0f) runNowChance = 1.0f;
    }
    // Vale a pe E de dentro da viatura (antes so a pe por causa do !fromVehicle)
    if (!IS_CHAR_IN_ANY_CAR(ped->ref) && !ped->flags.isHandcuffed
        && calculateProbability(runNowChance))
    {
        ped->flags.isFleeing = true;

        if (!IS_CHAR_IN_ANY_CAR(ped->ref))
            PlayPedFleeVoice();
        ped->flags.hasSurrended = false;
        ped->flags.showWidget = true; // mantem icone da mao durante a fuga
        ped->flags.healthWhenStartedFleeing = (float)ACTOR_HEALTH(ped->ref);
        ped->ShowBlip(COLOR_CRIMINAL);
        Criminals::AddCriminal(ped);

        // FIX: limpa animacao de rendicao/handsup antes de fugir, senao o Update
        // cancelava a fuga no mesmo frame e o ped ficava parado rendido.
        ped->SetAnim("", "");
        CLEAR_ACTOR_TASK(ped->ref);
        FLEE_FROM_ACTOR(ped->ref, GetPlayerActor(), 80.0f, GetFleeTaskDurationMs());

        ClosePedMenuIfOpen();
        RUNSTOP_MSG("t_suspect_ran", 3500);
        return;
    }
    } // fim runNowChance

    ped->flags.hasSurrended = true;
    ped->flags.showWidget = true;
    ped->SetCanDoHandsup();
    ped->ShowBlip(COLOR_CRIMINAL);
    Criminals::AddCriminal(ped);
    Partners::OnTargetStopped(ped->ref);

    // Fuga DEPOIS que o individuo para na abordagem (timer comeca ao parar)
    // chance_of_fleeing_during_approach — vale a pe e de dentro da viatura
    // canFleeAfterSurrender (invasao etc.): multiplica por 3
    if (!ped->flags.isHandcuffed && !ped->flags.isKidnapVictim)
    {
        float fleeChance = CHANCE_FLEE_DURING_APPROACH;
        if (ped->flags.canFleeAfterSurrender)
            fleeChance *= 3.0f;
        if (fleeChance > 1.0f) fleeChance = 1.0f;
        if (calculateProbability(fleeChance))
        {
            int minS = FLEE_DURING_APPROACH_MIN_SECONDS;
            int maxS = FLEE_DURING_APPROACH_MAX_SECONDS;
            if (minS < 1) minS = 1;
            if (maxS < minS) maxS = minS;
            int delayMs = getRandomNumber(minS, maxS) * 1000;
            int pedRef = ped->ref;

            WAIT(delayMs, [pedRef]() {
                auto p = Peds::GetPed(pedRef);
                if (!p || !Peds::IsValid(p)) return;
                if (p->flags.isHandcuffed) return;
                if (p->flags.isFleeing) return;
                if (!p->flags.hasSurrended) return;
                if (p->flags.isInconcious || ACTOR_DEAD(p->ref)) return;
                if (p->flags.isBeingFrisked) return;

                p->flags.isFleeing = true;

                if (!IS_CHAR_IN_ANY_CAR(p->ref))
                    PlayPedFleeVoice();
                p->flags.hasSurrended = false;
                p->flags.showWidget = true;
                p->flags.healthWhenStartedFleeing = (float)ACTOR_HEALTH(p->ref);
                p->SetAnim("", "");
                CLEAR_ACTOR_TASK(p->ref);
                FLEE_FROM_ACTOR(p->ref, GetPlayerActor(), 80.0f, GetFleeTaskDurationMs());
                ClosePedMenuIfOpen();
                RUNSTOP_MSG("t_suspect_ran", 3500);
            });
        }
    }
}


void Pullover::FreePed(Ped* ped)
{
    if (!ped || !Peds::IsValid(ped)) return;

    menuDebug->AddLine("~g~free ped");

    Partners::StopAim();

    AudioCollection::PlayAsVoice(audioFreePed);

    ped->flags.showWidget = false;
    ped->flags.hasSurrended = false;
    ped->flags.isFleeing = false;
    if (ACTOR_DEFINED(ped->ref))
        FREEZE_CHAR_POSITION(ped->ref, false);
    ped->ClearAnim();
    CLEAR_ACTOR_TASK(ped->ref);
    ped->HideBlip();
    Criminals::RemoveCriminal(ped);

    // Faz o NPC sair andando (evita ficar parado apos liberar — sequestro etc.)
    if (ACTOR_DEFINED(ped->ref) && !IS_CHAR_IN_ANY_CAR(ped->ref))
    {
        REMOVE_REFERENCES_TO_ACTOR(ped->ref);
        auto pos = ped->GetPosition();
        float ox = (float)getRandomNumber(-40, 40);
        float oy = (float)getRandomNumber(-40, 40);
        TASK_GO_STRAIGHT_TO_COORD(ped->ref, pos.x + ox, pos.y + oy, pos.z, 4, 15000);
    }
}

void Pullover::PulloverVehicle(Vehicle* vehicle)
{
    int playerActor = GET_PLAYER_ACTOR(0);
    bool fromVehicle = IS_CHAR_IN_ANY_CAR(playerActor);
    PulloverVehicle(vehicle, fromVehicle);
}

void Pullover::PulloverVehicle(Vehicle* vehicle, bool fromVehicle)
{
    if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
        return;

    // Garante flags de irregular nos peds antes da ordem de parada
    vehicle->TryInitializePedsInside();

    // Um suspeito que ja fugiu (e sumiu) NAO pode afetar os proximos: limpa lista de fuga invalida
    Chase::PruneInvalid();

    // Veiculo vazio / em fuga / ja marcado: so marca icone. Menu so na maozinha do veiculo (Vehicle.cpp).
    if (!vehicle->HasDriver() && (vehicle->flags.showWidget || Chase::IsVehicleRunningFromCops(vehicle)))
    {
        vehicle->ShowBlip(COLOR_CRIMINAL);
        vehicle->flags.showWidget = true;
        return;
    }

    if (Chase::IsVehicleRunningFromCops(vehicle))
    {
        vehicle->ShowBlip(COLOR_CRIMINAL);
        vehicle->flags.showWidget = true;
        return;
    }

    // Ja abordado: nao abre menu aqui (2a ordem / widget de cima)
    // FIX: so conta como "ja abordado" se a chance de fuga ja foi rolada neste veiculo.
    // Antes, qualquer veiculo com showWidget=true (marcado por outro sistema / sobra de fuga
    // anterior) pulava o sorteio e nunca fugia — so voltava ao normal apos "Abortar ocorrencia".
    if (vehicle->flags.showWidget && vehicle->flags.fleeRolled)
    {
        return;
    }

    // Estado velho de fuga agendada nao pode bloquear este veiculo
    if (!vehicle->flags.fleeRolled)
    {
        vehicle->flags.pendingFleeDriving = false;
        for (int occ : vehicle->GetCurrentOccupants())
        {
            auto p = Peds::GetPed(occ);
            if (p) p->flags.forceStayInVehicle = false;
        }
    }
    vehicle->flags.fleeRolled = true;

    if(vehicle->HasDriver())
    {
        BottomMessage::SetMessage(GetTranslatedText("officer_pullover_vehicle"), 3000);

        if (fromVehicle)
            AudioCollection::PlayAsVoice(audioPulloverCar);
        else
            AudioCollection::PlayAsVoice(audioPulloverPed);
        // Voz do ped so a pe — no veiculo nao toca (pedido do usuario)
    }

    if(vehicle->HasDriver())
    {
        auto driver = Peds::GetPed(vehicle->GetCurrentDriver());
        if (driver && driver->flags.isFleeing)
        {
            vehicle->ShowBlip(COLOR_CRIMINAL);
            vehicle->flags.showWidget = true;
            return;
        }

        // chance_of_fleeing_when_irregular (INI)
        // SO se veiculo irregular. NA HORA da ordem de parar (NAO e o intervalo de abordagem).
        // 0.5 = 50% foge na hora | 1.0 = SEMPRE foge na hora | 0.0 = nunca por irregular
        // Se NAO fugir na hora -> para -> ai rola chance_of_fleeing_driving_during_approach (intervalo)
        {
            // Inclui documento vencido (antes so roubado/placa trocada/chassi raspado contavam)
            bool irregular = IsVehicleIrregular(vehicle);
            if (irregular && driver)
            {
                float fleeChance = CHANCE_FLEE_WHEN_IRREGULAR;
                if (fleeChance < 0.0f) fleeChance = 0.0f;
                if (fleeChance > 1.0f) fleeChance = 1.0f;

                bool willFleeNow = false;
                if (fleeChance >= 0.999f)
                    willFleeNow = true;
                else if (fleeChance > 0.001f)
                    willFleeNow = calculateProbability(fleeChance);

                if (willFleeNow)
                {
                    driver->flags.willSurrender = false;
                    driver->flags.isFleeing = true;
                    driver->flags.willKillCops = calculateProbability(CHANCE_CRIMINAL_KILL_COPS);
                }
                else
                {
                    driver->flags.willSurrender = true;
                    driver->flags.isFleeing = false;
                }
                for (int occ : vehicle->GetCurrentOccupants())
                {
                    auto p = Peds::GetPed(occ);
                    if (!p) continue;
                    p->flags.willSurrender = driver->flags.willSurrender;
                    p->flags.isFleeing = driver->flags.isFleeing;
                    p->flags.willKillCops = driver->flags.willKillCops;
                }
            }
        }

        if(driver && driver->flags.willSurrender == false)
        {
            BottomMessage::SetMessage(GetTranslatedText("suspect_ran_away"), 3000);

            vehicle->ShowBlip(COLOR_CRIMINAL);
            vehicle->flags.showWidget = true;
            Chase::StartChaseWithVehicle(vehicle);

            return;
        }
    }

    vehicle->ShowBlip(COLOR_CRIMINAL);
    vehicle->flags.showWidget = true;

    if(vehicle->HasDriver())
    {
        // Chance de fugir dirigindo DEPOIS de parado (durante a abordagem)
        // Alvo de veiculo roubado na regiao: chance 2x
        bool scheduledFlee = false;
        {
        float fleeChance = CHANCE_FLEE_DRIVING_DURING_APPROACH;
        if (vehicle && vehicle->flags.isNearbyStolenTarget)
            fleeChance *= 2.0f;
        if (fleeChance < 0.0f) fleeChance = 0.0f;
        if (fleeChance > 1.0f) fleeChance = 1.0f;
        if (calculateProbability(fleeChance))
        {
            scheduledFlee = true;
            vehicle->flags.pendingFleeDriving = true;

            // Impede que AICriminal faca o motorista descer antes da fuga (race com vehicle_stopped_exit_seconds)
            for (int occ : vehicle->GetCurrentOccupants())
            {
                auto p = Peds::GetPed(occ);
                if (p) p->flags.forceStayInVehicle = true;
            }

            int minS = FLEE_DRIVING_DURING_APPROACH_MIN_SECONDS;
            int maxS = FLEE_DRIVING_DURING_APPROACH_MAX_SECONDS;
            if (minS < 1) minS = 1;
            if (maxS < minS) maxS = minS;
            int delayMs = getRandomNumber(minS, maxS) * 1000;
            int carRef = vehicle->ref;

            WAIT(delayMs, [carRef]() {
                auto veh = Vehicles::GetVehicle(carRef);
                if (!veh || !Vehicles::IsValid(veh) || !CAR_DEFINED(veh->ref)) return;
                veh->flags.pendingFleeDriving = false;
                if (Chase::IsVehicleRunningFromCops(veh)) return;
                // Liberou / encerrou abordagem: cancela fuga
                if (!veh->flags.showWidget)
                {
                    for (int occ : veh->GetCurrentOccupants())
                    {
                        auto p = Peds::GetPed(occ);
                        if (p) p->flags.forceStayInVehicle = false;
                    }
                    return;
                }
                if (!veh->HasDriver())
                {
                    // Sem motorista: limpa flag e desiste
                    for (int occ : veh->GetCurrentOccupants())
                    {
                        auto p = Peds::GetPed(occ);
                        if (p) p->flags.forceStayInVehicle = false;
                    }
                    return;
                }

                // Garante motor ligado (ordem de parada costumava desligar)
                SET_CAR_ENGINE_OPERATION(veh->ref, true);
                CloseVehicleMenuIfOpen();
                veh->ShowBlip(COLOR_CRIMINAL);
                veh->flags.showWidget = true;
                RUNSTOP_MSG("t_suspect_escaped", 3500);
                Chase::StartChaseWithVehicle(veh);
            });
        }
        } // fim bloco fleeChance

        // So desliga o motor se NAO houver fuga agendada (senao a fuga nunca andava)
        if (!scheduledFlee)
        {
            WAIT(1000, [vehicle]() {
                if (!Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref)) return;
                if (Chase::IsVehicleRunningFromCops(vehicle)) return;
                if (vehicle->flags.pendingFleeDriving) return;
                CAR_TURN_OFF_ENGINE(vehicle->ref);
            });
        }

        WAIT(2500, []() {
            BottomMessage::SetMessage(GetTranslatedText("pullover_get_close_to_vehicle"), 3000);
        });
    } else {
        BottomMessage::SetMessage(GetTranslatedText("pullover_get_close_to_vehicle"), 3000);
    }
}

void Pullover::FreeVehicle(Vehicle* vehicle)
{
    vehicle->HideBlip();
    vehicle->flags.showWidget = false;
    vehicle->flags.pendingFleeDriving = false;
    vehicle->flags.fleeRolled = false;
    for (int occ : vehicle->GetCurrentOccupants())
    {
        auto p = Peds::GetPed(occ);
        if (p) p->flags.forceStayInVehicle = false;
    }

    vehicle->ValidateOwners();
    vehicle->MakeOwnersEnter();

    auto owners = vehicle->GetOwners();
    for(auto pedRef : owners)
    {
        auto ped = Peds::GetPed(pedRef);

        if(ped)
        {
            Criminals::RemoveCriminal(ped);
            ped->HideBlip();
            ped->flags.hasSurrended = false;
            ped->flags.showWidget = false;
        }
    }

    AudioCollection::PlayAsVoice(audioFreePed);

    CleoFunctions::AddWaitForFunction("passengers_enter_vehicle_to_free", [vehicle] () {
        if(!Vehicles::IsValid(vehicle)) return true;

        auto ownersCount = vehicle->GetOwners().size();
        auto ocuppantsCount = vehicle->GetCurrentOccupants().size();

        if(ocuppantsCount >= ownersCount) return true;

        return false;
    }, [vehicle] () {
        if(!Vehicles::IsValid(vehicle)) return;

        auto driverRef = vehicle->GetCurrentDriver();
        
        if(!ACTOR_DEFINED(driverRef)) return;

        auto driver = Peds::GetPed(driverRef);
        if(!driver) return;
        driver->StartDrivingRandomly();
    });
}

int Pullover::FindAimingPed()
{
    for(int ped = 1; ped < 35584; ped++)
    {
        if(PLAYER_AIMING_AT_ACTOR(0, ped))
        {
            aimingPed = ped;
            return ped;
        }
    }
    return NO_PED_FOUND;
}

void Pullover::OpenPedMenu(Ped* ped)
{
    if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref))
        return;

    // Se estava fugindo e abriu o menu (icone da mao), para a fuga e se rende
    if (ped->flags.isFleeing && !ped->flags.isInconcious)
    {
        ped->flags.isFleeing = false;
        ped->flags.hasSurrended = true;
        ped->flags.showWidget = true;
        CLEAR_ACTOR_TASK(ped->ref);
        ped->SetCanDoHandsup();
        ped->ShowBlip(COLOR_CRIMINAL);
        Criminals::AddCriminal(ped);
    }

    const int pedRef = ped->ref;

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_pullover_title"));
    g_currentPedMenuWindow = window;

    if (g_workMode == 2 && ped->flags.isForensicBody)
    {
        auto button = window->AddButton(GetTranslatedText("carry_body"));
        button->onClick->Add([window,ped]() {
            SafeCloseMenuWindow(window);
            if (Escort::IsCarryingSomeone()) { BottomMessage::SetMessage(GetTranslatedText("already_carrying"),3000); return; }
            ped->flags.showWidget=false; ped->flags.isFleeing=false; CLEAR_ACTOR_TASK(ped->ref);
            extern Ped* g_carryingPed; g_carryingPed=ped;
            BottomMessage::SetMessage(GetTranslatedText("carrying_body"),3000);
        });

        auto transportButton = window->AddButton(GetTranslatedText("call_transport_morgue"));
        transportButton->onClick->Add([window,ped]() {
            SafeCloseMenuWindow(window);
            BackupUnits::OpenIMLSelectMenu();
        });

        auto teleportButton = window->AddButton(GetTranslatedText("teleport_to_morgue"));
        teleportButton->onClick->Add([window,ped]() {
            SafeCloseMenuWindow(window);
            extern Ped* g_carryingPed;
            extern Ped* g_escortingPed;
            if (g_carryingPed == ped) g_carryingPed = nullptr;
            if (g_escortingPed == ped) g_escortingPed = nullptr;
            ped->flags.showWidget = false;
            ped->QueueDestroy();
            NotifyForensicBodyRemoved();
            BottomMessage::SetMessage(GetTranslatedText("body_sent_to_morgue"), 3000);
        });
    }
    
    if(ped->flags.isInconcious && !ped->flags.isForensicBody)
    {
        // Paciente de resgate: massagem cardiaca (chance) + reanimar (sempre)
        if (ped->flags.isRescuePatient)
        {
            {
                auto button = window->AddButton(GetTranslatedText("t_cardiac_massage"));
                button->onClick->Add([window, pedRef]() {
                    SafeCloseMenuWindow(window);
                    auto p = Peds::GetPed(pedRef);
                    if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(pedRef)) return;

                    // Parceiros saem do grupo: so o jogador teleporta pro CPR
                    for (auto* partner : Partners::GetPartners())
                    {
                        if (!partner || !Peds::IsValid(partner) || !ACTOR_DEFINED(partner->ref))
                            continue;
                        REMOVE_ACTOR_FROM_GROUP(partner->ref);
                        Partners::SuspendAutoFollow(partner->ref, 12000);
                    }
                    auto tp = GetPedPositionWithOffset(pedRef, ReanimateOffset());
                    SET_CHAR_COORDINATES(GetPlayerActor(), tp.x, tp.y, tp.z);
                    CLEAR_ACTOR_TASK(GetPlayerActor());
                    PERFORM_ANIMATION_AS_ACTOR(GetPlayerActor(), "CPR", "MEDIC", 8.0f, 0, 0, 0, 0, -1);
                    WAIT(6500, []() {
                        auto playerActor = GET_PLAYER_ACTOR(0);
                        auto playerGroup = GET_PLAYER_GROUP(0);
                        for (auto* partner : Partners::GetPartners())
                        {
                            if (!partner || !Peds::IsValid(partner) || !ACTOR_DEFINED(partner->ref))
                                continue;
                            if (IS_CHAR_IN_ANY_CAR(partner->ref))
                                continue;
                            PUT_ACTOR_IN_GROUP_AS_LEADER(partner->ref, playerActor);
                            PUT_ACTOR_IN_GROUP(playerGroup, partner->ref);
                        }
                    });

                    WAIT(6000, [pedRef]() {
                        auto p = Peds::GetPed(pedRef);
                        if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(pedRef)) return;

                        if (calculateProbability(RESCUE_REANIMATE_SUCCESS))
                        {
                            p->flags.isRescuePatient = true;
                            p->Reanimate();
                            p->flags.isInconcious = false;
                            p->flags.showWidget = true;
                            if (ACTOR_DEFINED(pedRef))
                            {
                                SET_ACTOR_HEALTH(pedRef, 1000.0f);
                                CLEAR_ACTOR_TASK(pedRef);
                                p->SetAnim("", "");
                            }
                            p->ShowBlip(CRGBA(50, 200, 50));
                            BottomMessage::SetMessage(GetTranslatedText("t_patient_revived_use_icon_to_continue"), 4000);
                        }
                        else
                        {
                            BottomMessage::SetMessage(GetTranslatedText("t_patient_died"), 4000);
                            p->flags.isRescuePatient = false;
                            p->flags.showWidget = false;
                            p->HideBlip();
                            p->QueueDestroy();
                            // Encerra ocorrencia de resgate
                            extern bool g_onACallout;
                            extern bool g_calloutReached;
                            extern bool g_spawnedCriminals;
                            extern int g_calloutEndGraceMs;
                            extern bool g_rescuePatientSpawned;
                            extern bool g_kidnapRegionActive;
                            g_onACallout = false;
                            g_calloutReached = false;
                            g_spawnedCriminals = false;
                            g_calloutEndGraceMs = 0;
                            g_rescuePatientSpawned = false;
                TryDismissEmergencyIfNoPatients();
                            g_kidnapRegionActive = false;
                        }
                    });
                });
            }

            {
                auto button = window->AddButton(GetTranslatedText("t_reanimate"));
                button->onClick->Add([window, pedRef]() {
                    SafeCloseMenuWindow(window);
                    auto p = Peds::GetPed(pedRef);
                    if (!p || !Peds::IsValid(p)) return;
                    if (calculateProbability(RESCUE_REANIMATE_SUCCESS))
                    {
                        p->flags.isRescuePatient = true;
                        p->Reanimate();
                        p->flags.isInconcious = false;
                        p->flags.showWidget = true;
                        if (ACTOR_DEFINED(pedRef))
                        {
                            SET_ACTOR_HEALTH(pedRef, 1000.0f);
                            CLEAR_ACTOR_TASK(pedRef);
                            p->SetAnim("", "");
                        }
                        p->ShowBlip(CRGBA(50, 200, 50));
                        BottomMessage::SetMessage(GetTranslatedText("t_patient_revived_use_icon_to_continue"), 4000);
                    }
                    else
                    {
                        BottomMessage::SetMessage(GetTranslatedText("t_patient_died"), 4000);
                        p->flags.isRescuePatient = false;
                        p->flags.showWidget = false;
                        p->HideBlip();
                        p->QueueDestroy();
                        extern bool g_onACallout;
                        extern bool g_calloutReached;
                        extern bool g_spawnedCriminals;
                        extern int g_calloutEndGraceMs;
                        extern bool g_rescuePatientSpawned;
                        extern bool g_kidnapRegionActive;
                        g_onACallout = false;
                        g_calloutReached = false;
                        g_spawnedCriminals = false;
                        g_calloutEndGraceMs = 0;
                        g_rescuePatientSpawned = false;
                TryDismissEmergencyIfNoPatients();
                        g_kidnapRegionActive = false;
                    }
                });
            }
            return; // menu exclusivo enquanto inconsciente (resgate)
        }
        else
        {
            {
                auto button = window->AddButton(GetTranslatedText("reanimate_ped"));
                button->onClick->Add([window, pedRef]() {
                    SafeCloseMenuWindow(window);
                    auto p = Peds::GetPed(pedRef);
                    if (!p || !Peds::IsValid(p)) return;
                    p->Reanimate();
                });
            }

            {
                auto button = window->AddButton(GetTranslatedText("t_teleport_to_hospital"));
                button->onClick->Add([window, pedRef]() {
                    SafeCloseMenuWindow(window);
                    auto p = Peds::GetPed(pedRef);
                    if (!p || !Peds::IsValid(p)) return;
                    Criminals::RemoveCriminal(p);
                    p->QueueDestroy();
                });
            }
            {
                auto button = window->AddButton(GetTranslatedText("t_warp_emergency"));
                button->onClick->Add([window, pedRef]() {
                    SafeCloseMenuWindow(window);
                    auto p = Peds::GetPed(pedRef);
                    if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(pedRef)) return;

                    CVector bodyPos = GetPedPosition(pedRef);
                    int teleported = 0;
                    try {
                        for (auto& kv : AIController::pedsAI)
                        {
                            AIPed* ai = kv.second;
                            if (!ai) continue;
                            AIMedic* medic = dynamic_cast<AIMedic*>(ai);
                            if (!medic) continue;
                            int mRef = medic->pedRef;
                            if (mRef <= 0 || !ACTOR_DEFINED(mRef)) continue;
                            if (ACTOR_DEAD(mRef)) continue;

                            CVector mPos = GetPedPosition(mRef);
                            float d = (float)distanceBetweenPoints(bodyPos, mPos);
                            if (d > 250.0f) continue;

                            try {
                                CLEAR_ACTOR_TASK(mRef);
                                SET_CHAR_COORDINATES(mRef, bodyPos.x + 1.2f, bodyPos.y + 0.8f, bodyPos.z);
                                teleported++;
                            } catch (...) {}
                        }
                    } catch (...) {}

                    if (teleported > 0)
                        BottomMessage::SetMessage(GetTranslatedText("t_emergency_warped"), 3000);
                });
            }
        }
    }

    // Paciente de resgate ja reanimado: menu completo de resgate
    if (!ped->flags.isInconcious && ped->flags.isRescuePatient)
    {
        // Resgate: sem "seguir" — so carregar
        {
            auto button = window->AddButton(GetTranslatedText("t_load"));
            button->onClick->Add([window, ped]() {
                SafeCloseMenuWindow(window);
                if (Escort::IsCarryingSomeone())
                {
                    BottomMessage::SetMessage(GetTranslatedText("t_already_carrying_someone"), 3000);
                    return;
                }
                // Para de seguir se estava
                if (g_escortingPed == ped)
                    g_escortingPed = nullptr;
                ped->flags.isFleeing = false;
                ped->flags.beeingEscorted = false;
                CLEAR_ACTOR_TASK(ped->ref);
                // g_carryingPed e setado em OpenEscortWindow; aqui setamos direto
                extern Ped* g_carryingPed;
                g_carryingPed = ped;
                BottomMessage::SetMessage(GetTranslatedText("t_loading_the_patient"), 3000);
            });
        }

        {
            auto button = window->AddButton(GetTranslatedText("t_call_ambulance_for_transport"));
            button->onClick->Add([window, ped]() {
                SafeCloseMenuWindow(window);
                Escort::CallAmbulanceTransport(ped);
            });
        }

        {
            auto button = window->AddButton(GetTranslatedText("t_warp_to_hospital"));
            button->onClick->Add([window, pedRef]() {
                SafeCloseMenuWindow(window);
                auto p = Peds::GetPed(pedRef);
                if (!p || !Peds::IsValid(p)) return;
                // Igual ocorrencia policial: so remove o paciente (player fica onde esta)
                extern Ped* g_carryingPed;
                extern Ped* g_escortingPed;
                if (g_carryingPed == p) g_carryingPed = nullptr;
                if (g_escortingPed == p) g_escortingPed = nullptr;
                p->flags.isRescuePatient = false;
                p->flags.beeingEscorted = false;
                p->flags.showWidget = false;
                p->HideBlip();
                CLEAR_ACTOR_TASK(pedRef);
                p->QueueDestroy();
                BottomMessage::SetMessage(GetTranslatedText("t_patient_at_hospital"), 3000);
                extern bool g_onACallout;
                extern bool g_calloutReached;
                extern bool g_spawnedCriminals;
                extern int g_calloutEndGraceMs;
                extern bool g_rescuePatientSpawned;
                g_onACallout = false;
                g_calloutReached = false;
                g_spawnedCriminals = false;
                g_calloutEndGraceMs = 0;
                g_rescuePatientSpawned = false;
                TryDismissEmergencyIfNoPatients();
            });
        }

        {
            auto button = window->AddButton(GetTranslatedText("t_release"));
            button->onClick->Add([window, pedRef]() {
                SafeCloseMenuWindow(window);
                auto p = Peds::GetPed(pedRef);
                if (!p || !Peds::IsValid(p)) return;
                extern Ped* g_carryingPed;
                extern Ped* g_escortingPed;
                if (g_carryingPed == p) g_carryingPed = nullptr;
                if (g_escortingPed == p) g_escortingPed = nullptr;
                p->flags.isRescuePatient = false;
                p->flags.showWidget = false;
                p->flags.beeingEscorted = false;
                p->HideBlip();
                CLEAR_ACTOR_TASK(pedRef);
                REMOVE_REFERENCES_TO_ACTOR(pedRef);
                BottomMessage::SetMessage(GetTranslatedText("t_patient_released"), 3000);
                extern bool g_onACallout;
                extern bool g_calloutReached;
                extern bool g_spawnedCriminals;
                extern int g_calloutEndGraceMs;
                extern bool g_rescuePatientSpawned;
                g_onACallout = false;
                g_calloutReached = false;
                g_spawnedCriminals = false;
                g_calloutEndGraceMs = 0;
                g_rescuePatientSpawned = false;
                TryDismissEmergencyIfNoPatients();
            });
        }

        {
            auto button = window->AddButton("~y~" + GetTranslatedText("close"));
            button->onClick->Add([window]() {
                SafeCloseMenuWindow(window);
            });
        }
        return; // menu exclusivo do paciente de resgate
    }

    if(ped->flags.isInconcious == false)
    {
        auto button = window->AddButton(GetTranslatedText("ask_for_id"));
        button->onClick->Add([window, pedRef]() {
            SafeCloseMenuWindow(window);

            BottomMessage::SetMessage(GetTranslatedText("dialog_ask_for_id"), 3000);

            AudioCollection::PlayAsVoice(audioAskRG, [pedRef]() {
                auto p = Peds::GetPed(pedRef);
                if (!p || !Peds::IsValid(p)) return;
                p->flags.shownRG = true;
                // Estilo painel: pop-up + consulta automatica
                // Estilo classico (ou ambos): ainda pode abrir o cartao RG se UseClassic
                if (FriskPanel::UsePanel() && !FriskPanel::UseClassic())
                {
                    DocsWindow::ShowRG(p);
                }
                else if (FriskPanel::UsePanel() && FriskPanel::UseClassic())
                {
                    // ambos: painel+consulta e tambem cartao
                    DocsWindow::ShowRG(p);
                    RGWindow::CreateRG(p);
                }
                else
                {
                    RGWindow::CreateRG(p);
                }
            });
        });
    }

    if(ped->flags.isInconcious == false)
    {
        auto button = window->AddButton(GetTranslatedText("ask_for_license"));
        button->onClick->Add([window, pedRef]() {
            SafeCloseMenuWindow(window);
            g_blockInteractions = true;

            BottomMessage::SetMessage(GetTranslatedText("dialog_ask_for_license"), 3000);

            AudioCollection::PlayAsVoice(audioAskCNH, [pedRef]() {
                g_blockInteractions = false;
                auto p = Peds::GetPed(pedRef);
                if (!p || !Peds::IsValid(p)) return;
                if (FriskPanel::UsePanel() && !FriskPanel::UseClassic())
                {
                    DocsWindow::ShowCNH(p);
                }
                else if (FriskPanel::UsePanel() && FriskPanel::UseClassic())
                {
                    DocsWindow::ShowCNH(p);
                    CNHWindow::CreateCNH(p);
                }
                else
                {
                    CNHWindow::CreateCNH(p);
                }
            });
        });
    }

    if(ped->flags.isInconcious == false)
    {
        if(ped->vehicleOwned > 0)
        {
            auto vehicle = Vehicles::GetVehicle(ped->vehicleOwned);
            int vehicleRef = vehicle ? vehicle->ref : -1;

            auto button = window->AddButton(GetTranslatedText("ask_for_registration"));
            button->onClick->Add([window, pedRef, vehicleRef]() {
                SafeCloseMenuWindow(window);

                auto p = Peds::GetPed(pedRef);
                auto v = Vehicles::GetVehicle(vehicleRef);
                if (!p || !Peds::IsValid(p) || !v || !Vehicles::IsValid(v)) return;

                if(v->originalDoc.isStolen)
                {
                    BottomMessage::SetMessage(GetTranslatedText("t_i_dont_have_vehicle_papers"), 3000);
                } else {
                    BottomMessage::SetMessage(GetTranslatedText("dialog_ask_for_registration"), 3000);
                    
                    g_blockInteractions = true;

                    AudioCollection::PlayAsVoice(audioAskCRLV, [pedRef, vehicleRef]() {
                        g_blockInteractions = false;
                        auto p2 = Peds::GetPed(pedRef);
                        auto v2 = Vehicles::GetVehicle(vehicleRef);
                        if (!p2 || !Peds::IsValid(p2) || !v2 || !Vehicles::IsValid(v2)) return;
                        DocsWindow::ShowCRLV(p2, v2);
                    });
                }
            });
        }
    }

    if(ped->flags.isInconcious == false)
    {
        auto button = window->AddButton(GetTranslatedText("t_breathalyzer"));
        button->onClick->Add([window, pedRef]() {
            SafeCloseMenuWindow(window);
            auto p = Peds::GetPed(pedRef);
            if (!p || !Peds::IsValid(p)) return;
            Bafometro::PerformTest(p);
        });
    }

    if(ped->flags.isInconcious == false)
    {
        auto button = window->AddButton(GetTranslatedText("t_talk"));
        button->onClick->Add([window, pedRef]() {
            SafeCloseMenuWindow(window);
            auto p = Peds::GetPed(pedRef);
            if (!p || !Peds::IsValid(p)) return;
            Conversas::OpenConversarMenu(p);
        });
    }

    if(ped->flags.isInconcious == false)
    {
        auto button = window->AddButton(GetTranslatedText("t_order_approach"));
        button->onClick->Add([window, pedRef]() {
            SafeCloseMenuWindow(window);
            auto p = Peds::GetPed(pedRef);
            if (!p || !Peds::IsValid(p)) return;
            Partners::ApproachPed(p->ref);
            if (g_partnerAutoApproachEnabled)
                Pullover::StartAutoApproach(p->ref);   // V98: revista + RG (10 s) + conversa (10 s) sozinho
        });
    }

    if(ped->flags.isInconcious == false)
    {
        auto button = window->AddButton(GetTranslatedText("frisk_ped"));
        button->onClick->Add([window, pedRef]() {
            SafeCloseMenuWindow(window);
            auto p = Peds::GetPed(pedRef);
            if (!p || !Peds::IsValid(p)) return;
            p->flags.isBeingFrisked = true; // impede fuga durante a revista
            p->flags.showBackCheckpoint = true;
            p->flags.canShowFriskMenu = true;
        });
    }

    if(ped->flags.isInconcious == false)
    {
        auto button = window->AddButton(GetTranslatedText("t_order_frisk"));
        button->onClick->Add([window, pedRef]() {
            SafeCloseMenuWindow(window);
            auto p = Peds::GetPed(pedRef);
            if (!p || !Peds::IsValid(p)) return;
            p->flags.isBeingFrisked = true; // impede fuga durante a revista do parceiro
            MandarRevistarPed(p);
        });
    }

    // Apreender: so apos revista
    if (ped->flags.hasBeenFrisked)
    {
        auto button = window->AddButton(GetTranslatedText("t_impound"));
        button->onClick->Add([window, pedRef]() {
            SafeCloseMenuWindow(window);
            auto p = Peds::GetPed(pedRef);
            if (!p || !Peds::IsValid(p)) return;
            FriskWindow::OpenSeizeForPed(p);
        });
    }
    
    if(ped->flags.isInconcious == false)
    {
        auto button = window->AddButton(GetTranslatedText("escort_ped"));
        button->onClick->Add([window, pedRef]() {
            SafeCloseMenuWindow(window);
            auto p = Peds::GetPed(pedRef);
            if (!p || !Peds::IsValid(p)) return;
            Escort::OpenEscortWindow(p);
        });
    }

    if(ped->flags.isInconcious == false)
    {
        // Nova opção "Posição" — agrupa mão na cabeça / mão pra trás / deitar / normal
        {
            auto button = window->AddButton(GetTranslatedText("t_position"));
            button->onClick->Add([window, pedRef]() {
                SafeCloseMenuWindow(window);
                auto p = Peds::GetPed(pedRef);
                if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(p->ref)) return;

                auto* posWindow = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_position"));
                g_currentPedMenuWindow = posWindow;
                posWindow->AddText(GetTranslatedText("t_choose_the_position"));

                // Ao mudar posicao o menu NAO fecha
                auto btnHead = posWindow->AddButton(GetTranslatedText("hands_on_head"));
                btnHead->onClick->Add([pedRef]() {
                    auto pp = Peds::GetPed(pedRef);
                    if (!pp || !Peds::IsValid(pp) || !ACTOR_DEFINED(pp->ref)) return;
                    FREEZE_CHAR_POSITION(pp->ref, false);
                    AudioCollection::PlayAsVoice(audioPutHandsHead);
                    pp->SetAnim("handscower", "PED");
                    pp->flags.isFleeing = false;
                });

                auto btnBehind = posWindow->AddButton(GetTranslatedText("hands_behind"));
                btnBehind->onClick->Add([pedRef]() {
                    auto pp = Peds::GetPed(pedRef);
                    if (!pp || !Peds::IsValid(pp) || !ACTOR_DEFINED(pp->ref)) return;
                    FREEZE_CHAR_POSITION(pp->ref, false);
                    AudioCollection::PlayAsVoice(audioPutHandsBehind);
                    pp->SetAnim("bomber", "PED");
                    pp->flags.isFleeing = false;
                });

                auto btnLie = posWindow->AddButton(GetTranslatedText("t_lie_on_the_ground"));
                btnLie->onClick->Add([pedRef]() {
                    auto pp = Peds::GetPed(pedRef);
                    if (!pp || !Peds::IsValid(pp) || !ACTOR_DEFINED(pp->ref)) return;
                    FREEZE_CHAR_POSITION(pp->ref, false);
                    pp->SetAnim("car_hookertalk", "PED");
                    pp->flags.isFleeing = false;
                    AudioCollection::PlayAsVoice(audioLieDown);
                });

                auto btnNormal = posWindow->AddButton(GetTranslatedText("t_default"));
                btnNormal->onClick->Add([pedRef]() {
                    auto pp = Peds::GetPed(pedRef);
                    if (!pp || !Peds::IsValid(pp) || !ACTOR_DEFINED(pp->ref)) return;
                    // Fica parado no lugar (sem andar)
                    CLEAR_ACTOR_TASK(pp->ref);
                    pp->SetAnim("", "");
                    FREEZE_CHAR_POSITION(pp->ref, true);
                    pp->flags.isFleeing = false;
                });

                // Voltar = retorna ao menu de abordagem (nao fecha tudo)
                auto btnClose = posWindow->AddButton(GetTranslatedText("t_back"));
                btnClose->onClick->Add([posWindow, pedRef]() {
                    SafeCloseMenuWindow(posWindow);
                    auto pp = Peds::GetPed(pedRef);
                    if (pp && Peds::IsValid(pp) && ACTOR_DEFINED(pp->ref))
                        Pullover::OpenPedMenu(pp);
                });
            });
        }

        {
            auto button = window->AddButton(GetTranslatedText("t_handcuff"));
            button->onClick->Add([window, pedRef]() {
                SafeCloseMenuWindow(window);
                auto p = Peds::GetPed(pedRef);
                if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(p->ref)) return;

                auto* cuffWindow = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_handcuff"));
                g_currentPedMenuWindow = cuffWindow;

                auto btnSelf = cuffWindow->AddButton(GetTranslatedText("t_handcuff"));
                btnSelf->onClick->Add([cuffWindow, pedRef]() {
                    SafeCloseMenuWindow(cuffWindow);
                    auto pp = Peds::GetPed(pedRef);
                    if (!pp || !Peds::IsValid(pp)) return;
                    pp->flags.isHandcuffed = true;
                    pp->flags.isFleeing = false;
                    pp->SetAnim("bomber", "PED");
                    if (audioHandcuff)
                    {
                        auto a = audioHandcuff->GetRandomAudio();
                        if (a)
                            a->Play();
                        else
                            fileLog->Error("handcuff.wav nao carregado (coloque em assets/audios/officer/handcuff.wav)");
                    }
                    BottomMessage::SetMessage(GetTranslatedText("t_suspect_handcuffed"), 3000);
                });

                auto btnOrder = cuffWindow->AddButton(GetTranslatedText("t_order_handcuff"));
                btnOrder->onClick->Add([cuffWindow, pedRef]() {
                    SafeCloseMenuWindow(cuffWindow);
                    auto pp = Peds::GetPed(pedRef);
                    if (!pp || !Peds::IsValid(pp)) return;
                    Pullover::MandarAlgemarPed(pp);
                });

                auto btnBack = cuffWindow->AddButton(GetTranslatedText("t_back"));
                btnBack->onClick->Add([cuffWindow, pedRef]() {
                    SafeCloseMenuWindow(cuffWindow);
                    auto pp = Peds::GetPed(pedRef);
                    if (pp && Peds::IsValid(pp) && ACTOR_DEFINED(pp->ref))
                        Pullover::OpenPedMenu(pp);
                });
            });
        }
    }

    if(ped->flags.isInconcious == false)
    {
        if(ped->vehicleOwned > 0)
        {
            auto vehicle = Vehicles::GetVehicle(ped->vehicleOwned);
            int vehicleRef = vehicle ? vehicle->ref : -1;

            auto button = window->AddButton(GetTranslatedText("t_release_2"));
            button->onClick->Add([window, vehicleRef]() {
                SafeCloseMenuWindow(window);
                auto v = Vehicles::GetVehicle(vehicleRef);
                if(!v || !Vehicles::IsValid(v))
                {
                    BottomMessage::SetMessage(GetTranslatedText("t_an_error_ocurred"), 2000);
                    return;
                }
                FreeVehicle(v);
            });
        } else {
            auto button = window->AddButton(GetTranslatedText("t_release_2"));
            button->onClick->Add([window, pedRef]() {
                SafeCloseMenuWindow(window);
                auto p = Peds::GetPed(pedRef);
                if (!p || !Peds::IsValid(p)) return;
                FreePed(p);
            });
        }
    }


    {
        auto button = window->AddButton("~y~" + GetTranslatedText("close"));
        button->onClick->Add([window]() {
            SafeCloseMenuWindow(window);
        });
    }
}

void Pullover::OpenVehicleMenu(Vehicle* vehicle)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_pullover_title"));
    g_currentVehicleMenuWindow = window;
    
    bool vehicleIsEmpty = vehicle->GetCurrentOccupants().size() == 0;

    if(vehicleIsEmpty == false)
    {
        auto button = window->AddButton(GetTranslatedText("ask_leave_vehicle"));
        button->onClick->Add([window, vehicle]() {
            // Um unico Close (antes dava double-destroy e crash no MenuSZK)
            SafeCloseMenuWindow(window);
            
            AudioCollection::PlayAsVoice(audioExitVehicleHandsUp, [vehicle]() {

                auto ocuppants = vehicle->GetCurrentOccupants();
            
                vehicle->SetOwners();
                vehicle->MakeAllOccupantsLeaveReliable();   // V220: motorista E passageiro (garupa da moto) descem, com conferencia

                // Cancela fuga de carro (motorista desceu)
                vehicle->flags.showWidget = false;

                for(auto pedRef : ocuppants)
                {
                    auto ped = Peds::GetPed(pedRef);
                    if (!ped) continue;

                    Criminals::AddCriminal(ped);
                    ped->ShowBlip(COLOR_CRIMINAL);
                    ped->flags.showWidget = true;
                    // Garante icone apos sair do carro (as vezes some no frame seguinte)
                    WAIT(300, [pedRef]() {
                        auto p = Peds::GetPed(pedRef);
                        if (p && Peds::IsValid(p) && ACTOR_DEFINED(pedRef) && !p->IsInAnyCar())
                        {
                            p->flags.showWidget = true;
                            // Algemado: parado com mao pra tras, sem andar
                            if (p->flags.isHandcuffed)
                            {
                                try {
                                    CLEAR_ACTOR_TASK(pedRef);
                                    p->flags.isFleeing = false;
                                    p->SetAnim("bomber", "PED");
                                    FREEZE_CHAR_POSITION(pedRef, true);
                                } catch (...) {}
                            }
                        }
                    });

                    // Sequestro / armados: reagem (IA de combate), nao ficam parados com mao pra cima
                    if (ped->flags.willKillCops || !ped->flags.willSurrender)
                    {
                        ped->flags.hasSurrended = false;
                        ped->flags.willKillCops = true;
                        CLEAR_ACTOR_TASK(ped->ref);
                    }
                    else
                    {
                        ped->flags.hasSurrended = true;
                        if (ped->flags.isHandcuffed && ACTOR_DEFINED(ped->ref))
                        {
                            try {
                                CLEAR_ACTOR_TASK(ped->ref);
                                ped->SetAnim("bomber", "PED");
                                FREEZE_CHAR_POSITION(ped->ref, true);
                            } catch (...) {}
                        }
                        else
                            ped->SetCanDoHandsup();
                    }
                }

            });
        });
    }

    if(vehicleIsEmpty == false)
    {
        auto button = window->AddButton(GetTranslatedText("ask_move_to_the_right"));
        button->onClick->Add([window, vehicle]() {
            SafeCloseMenuWindow(window);
            
            AskVehicleToMoveToTheRight(vehicle);
        });
    }

    if(vehicleIsEmpty == false)
    {
        auto button = window->AddButton(GetTranslatedText("t_breathalyzer"));
        button->onClick->Add([window, vehicle]() {
            SafeCloseMenuWindow(window);
            // Testa o motorista (primeiro ocupante)
            auto occupants = vehicle->GetCurrentOccupants();
            if (occupants.empty())
            {
                BottomMessage::SetMessage(GetTranslatedText("t_no_occupant_in_vehicle"), 2500);
                return;
            }
            auto ped = Peds::GetPed(occupants[0]);
            if (!ped || !Peds::IsValid(ped))
            {
                BottomMessage::SetMessage(GetTranslatedText("t_invalid_suspect"), 2500);
                return;
            }
            Bafometro::PerformTest(ped);
        });
    }

    if(vehicleIsEmpty)
    {
        auto button = window->AddButton(GetTranslatedText("call_tow_truck"));
        button->onClick->Add([window, vehicle]() {
            SafeCloseMenuWindow(window);
            
            auto owners = vehicle->GetOwners();

            for(auto pedRef : owners)
            {
                auto ped = Peds::GetPed(pedRef);
                if(!ped) continue;
                ped->vehicleOwned = -1;
                ped->UpdateSeatPosition();
            }

            vehicle->flags.showWidget = false;

            auto audio = audioRequestTowTruck->GetRandomAudio();

            RadioWindow::RadioAnimBegin();
            RadioSounds::PlayAudioNowDontAttach(audio);
            
            WaitForAudioFinish(audio, [vehicle]() {
                RadioWindow::RadioAnimEnd();
                CallTowTruck(vehicle);
            });
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("check_vehicle"));
        button->onClick->Add([window, vehicle]() {
            SafeCloseMenuWindow(window);

            DocsWindow::ShowVehicleVisualInfo(vehicle);
        });
    }

    // Porta-malas: so se existir ini em data/police_vehicles/trunks/{modelId}.ini
    if (PoliceVehicles::HasTrunkConfig(vehicle->GetModelId()))
    {
        auto button = window->AddButton(GetTranslatedText("customize_trunk"));
        button->onClick->Add([window, vehicle]() {
            SafeCloseMenuWindow(window);

            if (!vehicle) return;
            if (!vehicle->trunk)
                vehicle->trunk = new Trunk(vehicle->ref);

            const int vref = vehicle->ref;
            // Preview de 2 peds (sem WAIT interno) + abre menu de edicao
            vehicle->trunk->CreatePreviewPeds();
            Trunk::OpenCustomizeMenu(vref);
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_apply_ticket"));
        button->onClick->Add([window, vehicle]() {
            SafeCloseMenuWindow(window);
            TicketWindow::Open(vehicle);
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_search_vehicle"));
        button->onClick->Add([window, vehicle]() {
            SafeCloseMenuWindow(window);
            StartFriskVehicle(vehicle);
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_order_vehicle_search"));
        button->onClick->Add([window, vehicle]() {
            SafeCloseMenuWindow(window);
            MandarRevistarVehicle(vehicle);
        });
    }

    if (vehicle->flags.hasBeenFrisked)
    {
        auto button = window->AddButton(GetTranslatedText("t_impound"));
        button->onClick->Add([window, vehicle]() {
            SafeCloseMenuWindow(window);
            FriskWindow::OpenSeizeForVehicle(vehicle);
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_move_vehicle"));
        button->onClick->Add([window, vehicle]() {
            SafeCloseMenuWindow(window);
            TeleportVehicleInFrontOfPlayer(vehicle);
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_teleport_to_impound_lot"));
        button->onClick->Add([window, vehicle]() {
            SafeCloseMenuWindow(window);
            TeleportVehicleToPatio(vehicle);
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_release_2"));
        button->onClick->Add([window, vehicle]() {
            SafeCloseMenuWindow(window);

            FreeVehicle(vehicle);
        });
    }

    if (!vehicleIsEmpty)
    {
        auto button = window->AddButton(GetTranslatedText("t_passenger_options"));
        int vehRef = vehicle->ref;
        button->onClick->Add([window, vehRef]() {
            SafeCloseMenuWindow(window);
            auto* v = Vehicles::GetVehicle(vehRef);
            if (!v || !Vehicles::IsValid(v)) return;
            Pullover::OpenPassengerSelectMenu(v);
        });
    }

    {
        auto button = window->AddButton("~y~" + GetTranslatedText("close"));
        button->onClick->Add([window]() {
            SafeCloseMenuWindow(window);
        });
    }
}

// V104: escolher motorista/passageiro de um veiculo abordado
void Pullover::OpenPassengerSelectMenu(Vehicle* vehicle)
{
    if (!vehicle || !Vehicles::IsValid(vehicle)) return;
    const int vehRef = vehicle->ref;

    int driverRef = vehicle->GetCurrentDriver();
    std::vector<int> occupants = vehicle->GetCurrentOccupants();

    std::vector<std::pair<std::string,int>> entries; // rotulo, pedRef
    bool driverAdded = false;
    if (driverRef > 0 && std::find(occupants.begin(), occupants.end(), driverRef) != occupants.end())
    {
        entries.push_back({GetTranslatedText("t_driver"), driverRef});
        driverAdded = true;
    }
    int n = 0;
    for (int r : occupants)
    {
        if (driverAdded && r == driverRef) continue;
        if (n >= 3) break;
        n++;
        entries.push_back({GetTranslatedText("t_passenger") + " " + std::to_string(n), r});
    }

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_passenger_options"));

    for (auto& e : entries)
    {
        int pedRef = e.second;
        auto button = window->AddButton(e.first);
        button->onClick->Add([window, pedRef, vehRef]() {
            SafeCloseMenuWindow(window);
            auto p = Peds::GetPed(pedRef);
            if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(pedRef)) return;
            Pullover::OpenPassengerPedMenu(p, vehRef);
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_back"));
        button->onClick->Add([window, vehRef]() {
            SafeCloseMenuWindow(window);
            auto* v = Vehicles::GetVehicle(vehRef);
            if (!v || !Vehicles::IsValid(v)) return;
            Pullover::OpenVehicleMenu(v);
        });
    }
}

// V104: menu de abordagem de pedestre SEM widget, so RG / CNH / Conversar / Voltar
void Pullover::OpenPassengerPedMenu(Ped* ped, int vehicleRef)
{
    if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) return;
    const int pedRef = ped->ref;

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_pullover_title"));
    g_currentPedMenuWindow = window;

    {
        auto button = window->AddButton(GetTranslatedText("ask_for_id"));
        button->onClick->Add([window, pedRef]() {
            SafeCloseMenuWindow(window);
            BottomMessage::SetMessage(GetTranslatedText("dialog_ask_for_id"), 3000);
            AudioCollection::PlayAsVoice(audioAskRG, [pedRef]() {
                auto p = Peds::GetPed(pedRef);
                if (!p || !Peds::IsValid(p)) return;
                p->flags.shownRG = true;
                if (FriskPanel::UsePanel() && !FriskPanel::UseClassic())
                    DocsWindow::ShowRG(p);
                else if (FriskPanel::UsePanel() && FriskPanel::UseClassic())
                {
                    DocsWindow::ShowRG(p);
                    RGWindow::CreateRG(p);
                }
                else
                    RGWindow::CreateRG(p);
            });
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("ask_for_license"));
        button->onClick->Add([window, pedRef]() {
            SafeCloseMenuWindow(window);
            g_blockInteractions = true;
            BottomMessage::SetMessage(GetTranslatedText("dialog_ask_for_license"), 3000);
            AudioCollection::PlayAsVoice(audioAskCNH, [pedRef]() {
                g_blockInteractions = false;
                auto p = Peds::GetPed(pedRef);
                if (!p || !Peds::IsValid(p)) return;
                if (FriskPanel::UsePanel() && !FriskPanel::UseClassic())
                    DocsWindow::ShowCNH(p);
                else if (FriskPanel::UsePanel() && FriskPanel::UseClassic())
                {
                    DocsWindow::ShowCNH(p);
                    CNHWindow::CreateCNH(p);
                }
                else
                    CNHWindow::CreateCNH(p);
            });
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_talk"));
        button->onClick->Add([window, pedRef]() {
            SafeCloseMenuWindow(window);
            auto p = Peds::GetPed(pedRef);
            if (!p || !Peds::IsValid(p)) return;
            Conversas::OpenConversarMenu(p);
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_back"));
        button->onClick->Add([window, vehicleRef]() {
            SafeCloseMenuWindow(window);
            auto* v = Vehicles::GetVehicle(vehicleRef);
            if (!v || !Vehicles::IsValid(v)) return;
            Pullover::OpenVehicleMenu(v);
        });
    }
}

void Pullover::CallTowTruck(Vehicle* vehicle)
{
    fileLog->Log("Pullover: CallTowTruck");

    int towModelId = 578;
    int driverId = 50;

    ModelLoader::AddModelToLoad(towModelId);
    ModelLoader::AddModelToLoad(driverId);

    ModelLoader::LoadAll([towModelId, driverId, vehicle]() {
        
        fileLog->Log("spawning tow truck...");

        auto playerPosition = GetPlayerPosition();
        auto spawnPosition = GET_CLOSEST_CAR_NODE(playerPosition.x, playerPosition.y + 100, playerPosition.z);

        auto towRef = CREATE_CAR_AT(towModelId, spawnPosition.x, spawnPosition.y, spawnPosition.z);
        if (!CAR_DEFINED(towRef)) { BottomMessage::SetMessage(GetTranslatedText("t_failed_to_create_tow_truck"),3000); return; }
        auto towTruck = Vehicles::RegisterVehicle(towRef);
        if (!towTruck) { BottomMessage::SetMessage(GetTranslatedText("t_failed_to_register_tow_truck"),3000); return; }

        towTruck->ShowBlip(COLOR_YELLOW);
        // Guincho = mesmo padrao da viatura de reforco: motor + sirene + bit giroflex, reaplicado todo frame
        SET_CAR_ENGINE_OPERATION(towRef, true);
        ENABLE_CAR_SIREN(towRef, TOW_TRUCK_SIREN);
        if (towTruck->ptr) { uint8_t* flags=(uint8_t*)((uintptr_t)towTruck->ptr+0x42D+4); *flags |= 0x80; }
        BackupUnits::AddGiroflexOnlyCar(towRef, TOW_TRUCK_SIREN);

        auto driverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(towRef, PedType::CivFemale, driverId);
        Peds::RegisterPed(driverRef);

        auto targetPosition = GET_CLOSEST_CAR_NODE(playerPosition.x, playerPosition.y, playerPosition.z);

        ScriptTask* taskDrive = new ScriptTask("drive");

        taskDrive->onBegin = [towRef, targetPosition]() {
            if (CAR_DEFINED(towRef)) { ENABLE_CAR_SIREN(towRef, TOW_TRUCK_SIREN); auto v=Vehicles::GetVehicle(towRef); if (v && v->ptr) { uint8_t* flags=(uint8_t*)((uintptr_t)v->ptr+0x42D+4); *flags |= 0x80; } }
            SET_CAR_MAX_SPEED(towRef, 20.0f);
            SET_CAR_TRAFFIC_BEHAVIOUR(towRef, DrivingMode::AvoidCars);
            CAR_DRIVE_TO(towRef, targetPosition.x, targetPosition.y, targetPosition.z);
        };
        taskDrive->onExecute = [towTruck, targetPosition]() {
            
            if(!Vehicles::IsValid(towTruck)) return SCRIPT_CANCEL;

            if(RadioWindow::m_cancelServices) return SCRIPT_CANCEL;

            auto distance = DistanceFromVehicle(towTruck->ref, targetPosition);

            if(distance < 10.0f) return SCRIPT_SUCCESS;

            return SCRIPT_KEEP_GOING;
        };
        taskDrive->onCancel = [towTruck]() {
            TopMessage::ClearMessage();

            if(!Vehicles::IsValid(towTruck)) return;

            BottomMessage::SetMessage(GetTranslatedText("t_tow_truck_cancelled"), 3000);

            if(Vehicles::IsValid(towTruck))
            {
                towTruck->QueueDestroy(true);
            }
        };
        taskDrive->onComplete = [vehicle, towTruck]() {
            
            TopMessage::ClearMessage();

            //

            CVector offset = CVector(0, -0.5, 0.6);

            if(Vehicles::IsValid(vehicle))
            {
                ATTACH_CAR_TO_CAR(vehicle->ref, towTruck->ref, offset.x, offset.y, offset.z, 0, 0, 0);
            }

            if (Vehicles::IsValid(vehicle))
                vehicle->HideBlip();

            // Veiculo no guincho: reforco/viaturas param de seguir e vao embora
            BackupUnits::DismissBackupAfterTow();

            ScriptTask* taskLeave = new ScriptTask("task_leave");
            taskLeave->onBegin = [towTruck]() {
                if (!Vehicles::IsValid(towTruck) || !CAR_DEFINED(towTruck->ref)) return;
                SET_CAR_ENGINE_OPERATION(towTruck->ref, true);
                ScriptTask::MakeVehicleLeave(towTruck->ref);
            };
            taskLeave->onExecute = [towTruck]() {
                if(!Vehicles::IsValid(towTruck)) return SCRIPT_CANCEL;

                auto towPosition = GetCarPosition(towTruck->ref);
                auto distance = DistanceFromPed(GetPlayerActor(), towPosition);

                menuDebug->AddLine("leave, " + std::to_string(distance));

                if(distance > 120.0f) return SCRIPT_SUCCESS;

                return SCRIPT_KEEP_GOING;
            };
            taskLeave->onComplete = [vehicle, towTruck]() {
                //on complete

                if(Vehicles::IsValid(vehicle))
                {
                    vehicle->QueueDestroy(true);
                }
                
                if(Vehicles::IsValid(towTruck))
                {
                    towTruck->QueueDestroy(true);
                }
            };
            taskLeave->Start();

        };
        taskDrive->Start();

        TopMessage::SetMessage(GetTranslatedText("wait_for_tow_truck"));
    });
}

void Pullover::AskVehicleToMoveToTheRight(Vehicle* vehicle)
{
    // Comportamento antigo: pedir para encostar a direita do proprio carro
    if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
        return;

    AudioCollection::PlayAsVoice(audioMoveVehicleToRight);

    auto stopPosition = GetCarPositionWithOffset(vehicle->ref, CVector(5.0f, 7.0f, 0));
    
    auto sphere = CREATE_SPHERE(stopPosition.x, stopPosition.y, stopPosition.z, 1.0f);

    SET_CAR_ENGINE_OPERATION(vehicle->ref, true);
    SET_CAR_TRAFFIC_BEHAVIOUR(vehicle->ref, DrivingMode::StopForCars);
    SET_CAR_MAX_SPEED(vehicle->ref, 30.0f);
    CAR_DRIVE_TO(vehicle->ref, stopPosition.x, stopPosition.y, stopPosition.z);

    WAIT(2000, [sphere]() {
        DESTROY_SPHERE(sphere);
    });
}


void Pullover::TeleportVehicleInFrontOfPlayer(Vehicle* vehicle)
{
    // Teleporta a viatura para a frente de onde o player esta olhando.
    // Mantem o heading original do carro (nao gira).
    // Z = Z do player. Sem no de rua.
    if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
    {
        BottomMessage::SetMessage(GetTranslatedText("t_invalid_vehicle"), 2500);
        return;
    }

    int playerActor = GET_PLAYER_ACTOR(0);
    if (!ACTOR_DEFINED(playerActor))
        return;

    if (vehicle->IsPlayerInside())
    {
        BottomMessage::SetMessage(GetTranslatedText("t_leave_the_vehicle_first"), 2500);
        return;
    }

    int carRef = vehicle->ref;

    SET_CAR_MAX_SPEED(carRef, 0.0f);
    SET_CAR_ENGINE_OPERATION(carRef, false);
    for (int pedRef : vehicle->GetCurrentOccupants())
    {
        if (ACTOR_DEFINED(pedRef))
            CLEAR_ACTOR_TASK(pedRef);
    }

    auto playerPos = GetPedPosition(playerActor);
    const float distFront = 3.0f; // metade da distancia anterior (6m)

    float hRad = GET_CHAR_HEADING(playerActor) * (3.14159265f / 180.0f);
    float x = playerPos.x - sinf(hRad) * distFront;
    float y = playerPos.y + cosf(hRad) * distFront;
    float z = playerPos.z;

    // Mantem orientacao atual do veiculo (nao aplica SET_CAR_Z_ANGLE)
    auto applyPos = [vehicle, x, y, z](bool unfreeze) {
        if (!Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
            return;

        int carRef = vehicle->ref;
        FREEZE_CAR_POSITION(carRef, true);
        PUT_CAR_AT(carRef, x, y, z);

        if (vehicle->ptr)
        {
            CVehicle* pVeh = (CVehicle*)vehicle->ptr;
            CMatrix* mat = SZK_GetMatrix(pVeh);
            if (mat)
            {
                // so posicao — preserva right/forward/up (nao gira)
#ifdef AML64
                mat->pos.x = x;   mat->pos.y = y;   mat->pos.z = z;
#else
                mat->m_pos.x = x; mat->m_pos.y = y; mat->m_pos.z = z;
                mat->pos.x = x;   mat->pos.y = y;   mat->pos.z = z;
                mat->px = x;      mat->py = y;      mat->pz = z;
#endif
            }
            CSimpleTransform* place = SZK_GetPlacement(pVeh);
            if (place)
            {
                SZK_PLACE_POS(place).x = x;
                SZK_PLACE_POS(place).y = y;
                SZK_PLACE_POS(place).z = z;
                // nao altera place->heading
            }
        }

        if (unfreeze)
        {
            FREEZE_CAR_POSITION(carRef, false);
            SET_CAR_ENGINE_OPERATION(carRef, true);
        }
    };

    applyPos(false);

    WAIT(0, [applyPos]() {
        applyPos(false);
    });

    WAIT(50, [applyPos]() {
        applyPos(true);
        BottomMessage::SetMessage(GetTranslatedText("t_vehicle_moved"), 2000);
    });
}

void Pullover::StartFriskVehicle(Vehicle* vehicle)
{
    if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
    {
        BottomMessage::SetMessage(GetTranslatedText("t_invalid_vehicle"), 2500);
        return;
    }

    BottomMessage::SetMessage(GetTranslatedText("t_get_close_to_the_vehicle"), 3000);

    CleoFunctions::AddCondition([vehicle](std::function<void()> complete, std::function<void()> cancel) {
        if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
        {
            cancel();
            return;
        }

        auto playerActor = GET_PLAYER_ACTOR(0);
        auto dist = DistanceFromPed(playerActor, GetCarPosition(vehicle->ref));

        if (dist > 15.0f)
        {
            BottomMessage::SetMessage(GetTranslatedText("t_too_far_from_vehicle"), 2500);
            cancel();
            return;
        }

        if (dist < 3.0f)
            complete();
    }, [vehicle]() {
        if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
            return;

        auto playerActor = GET_PLAYER_ACTOR(0);

        if (!HAS_ANIMATION_LOADED("gangs"))
            LOAD_ANIMATION("gangs");

        // Nao usa freeze: no mobile freeze cancela/impede a IFP
        CLEAR_ACTOR_TASK(playerActor);
        PERFORM_ANIMATION_AS_ACTOR(playerActor, "hndshkfa_swt", "gangs", 8.0f, 0, 0, 0, 0, -1);

        WAIT(2800, [vehicle]() {
            if (Vehicles::IsValid(vehicle) && CAR_DEFINED(vehicle->ref))
                FriskWindow::OpenForVehicle(vehicle);
        });
    }, []() {
        // cancel
    });
}

void Pullover::MandarRevistarVehicle(Vehicle* vehicle)
{
    if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
    {
        BottomMessage::SetMessage(GetTranslatedText("t_invalid_vehicle"), 2500);
        return;
    }

    auto carPos = vehicle->GetPosition();
    Ped* partner = Partners::GetClosestPartnerOnFoot(carPos);

    if (!partner)
    {
        BottomMessage::SetMessage(GetTranslatedText("t_no_partners"), 3000);
        return;
    }

    int partnerHandle = partner->ref;
    int carRef = vehicle->ref;

    if (!HAS_ANIMATION_LOADED("gangs"))
        LOAD_ANIMATION("gangs");

    BottomMessage::SetMessage(GetTranslatedText("t_partner_searching_vehicle"), 2500);

    REMOVE_ACTOR_FROM_GROUP(partnerHandle);
    Partners::SuspendAutoFollow(partnerHandle, 12000);
    CLEAR_ACTOR_TASK(partnerHandle);

    // Posiciona ao lado do porta-malas / traseira do carro
    auto nearTrunk = GetCarPositionWithOffset(carRef, CVector(0.0f, -3.2f, 0.0f));
    SET_CHAR_COORDINATES(partnerHandle, nearTrunk.x, nearTrunk.y, nearTrunk.z);
    float heading = GET_CAR_Z_ANGLE(carRef);
    SET_CHAR_HEADING(partnerHandle, heading);

    CLEAR_ACTOR_TASK(partnerHandle);
    PERFORM_ANIMATION_AS_ACTOR(partnerHandle, "hndshkfa_swt", "gangs", 8.0f, 1, 0, 0, 0, 8500);

    WAIT(2500, [vehicle]() {
        if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
            return;
        FriskWindow::OpenForVehicle(vehicle);
    });

    WAIT(8500, [partnerHandle]() {
        if (!ACTOR_DEFINED(partnerHandle))
            return;

        CLEAR_ACTOR_TASK(partnerHandle);

        // V98: depois de revistar o parceiro fica parado (nao volta a seguir ate o jogador mandar seguir)
        Partners::HoldPartnerStill(partnerHandle);
    });
}

void Pullover::MandarRevistarPed(Ped* ped, bool silent)
{
    // Fluxo: tira do grupo + clear task -> posiciona -> anim IFP (SEM freeze) -> devolve ao grupo
    if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref))
    {
        BottomMessage::SetMessage(GetTranslatedText("t_invalid_pedestrian"), 2500);
        return;
    }

    auto pedPos = GetPedPosition(ped->ref);
    Ped* partner = Partners::GetClosestPartnerOnFoot(pedPos);

    if (!partner)
    {
        BottomMessage::SetMessage(GetTranslatedText("t_no_partners"), 3000);
        ped->flags.isBeingFrisked = false;
        return;
    }

    int partnerHandle = partner->ref;
    int pedHandle = ped->ref;

    ped->flags.isBeingFrisked = true;

    if (!HAS_ANIMATION_LOADED("gangs"))
        LOAD_ANIMATION("gangs");

    BottomMessage::SetMessage(GetTranslatedText("t_partner_frisking"), 2000);

    // Tira do grupo para a IA de seguir não puxar ele do lugar
    REMOVE_ACTOR_FROM_GROUP(partnerHandle);
    Partners::SuspendAutoFollow(partnerHandle, 12000);
    CLEAR_ACTOR_TASK(partnerHandle);

    Partners::OnFriskStarted(partnerHandle, pedHandle);

    // Posiciona atras do pedestre (~0.9m)
    auto heading = GET_CHAR_HEADING(pedHandle);
    auto newPos = GetPedPositionWithOffset(pedHandle, CVector(0.0f, -0.9f, 0.0f));

    SET_CHAR_COORDINATES(partnerHandle, newPos.x, newPos.y, newPos.z);
    SET_CHAR_HEADING(partnerHandle, heading);

    // Animacao mais longa (~ +5s): loop ligado, tempo estendido
    CLEAR_ACTOR_TASK(partnerHandle);
    PERFORM_ANIMATION_AS_ACTOR(partnerHandle, "hndshkfa_swt", "gangs", 8.0f, 1, 0, 0, 0, 8500);

    // Abre o menu de revista durante a animacao (na auto abordagem so aparece o pop-up da revista, sem menu)
    WAIT(2500, [ped, silent]() {
        if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref))
            return;
        if (silent)
        {
            // Auto abordagem: marca como revistado e mostra o pop-up da revista (sem menu, sem bloquear o jogo)
            FriskWindow::ShowPedPopup(ped);
            return;
        }
        FriskWindow::OpenForPed(ped);
    });

    // Depois da animacao: limpa task e o parceiro FICA PARADO (V98: antes voltava ao grupo e seguia o jogador)
    WAIT(8500, [partnerHandle]() {
        Partners::OnFriskEnded();
        if (!ACTOR_DEFINED(partnerHandle))
            return;

        CLEAR_ACTOR_TASK(partnerHandle);
        Partners::HoldPartnerStill(partnerHandle);
    });
}

// ---------------------------------------------------------------------------------------------------------------
// V98: AUTO ABORDAGEM (menu de testes > parceiros). "Mandar aproximar" com a opcao ligada:
//   parceiro chega -> faz a revista sozinho -> 10 s depois pede o RG -> 10 s depois toca uma conversa aleatoria.
// Tudo com o menu fechado; depois disso o jogador abre o menu e escolhe o que quiser.
// ---------------------------------------------------------------------------------------------------------------
static int s_autoApproachToken = 0;

static Ped* AutoApproachPed(int pedRef, int token)
{
    if (token != s_autoApproachToken) return nullptr;   // outra auto abordagem comecou: esta para
    Ped* p = Peds::GetPed(pedRef);
    if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(p->ref) || p->IsDeadOrInconcious()) return nullptr;
    return p;
}

static void AutoApproachFinish(int pedRef, int token)
{
    Ped* p = Peds::GetPed(pedRef);
    if (p && Peds::IsValid(p) && token == s_autoApproachToken)
        p->flags.isBeingFrisked = false;   // libera o individuo (a revista automatica nao tem menu para soltar)
}

// V99: cada etapa e uma funcao; a ordem e o tempo vem do menu "Auto abordagem" (g_autoApproachOrder / g_autoApproachDelaySec)
static void AutoStepAskDoc(int pedRef, int token, bool cnh)
{
    Ped* p = AutoApproachPed(pedRef, token);
    if (!p) return;
    BottomMessage::SetMessage(GetTranslatedText(cnh ? "dialog_ask_for_license" : "dialog_ask_for_id"), 3000);
    AudioCollection::PlayAsVoice(cnh ? audioAskCNH : audioAskRG, [pedRef, token, cnh]() {
        Ped* p3 = AutoApproachPed(pedRef, token);
        if (!p3) return;
        if (!cnh) p3->flags.shownRG = true;
        auto show = [cnh](Ped* q) { if (cnh) DocsWindow::ShowCNH(q); else DocsWindow::ShowRG(q); };
        auto classic = [cnh](Ped* q) { if (cnh) CNHWindow::CreateCNH(q); else RGWindow::CreateRG(q); };
        if (FriskPanel::UsePanel() && !FriskPanel::UseClassic())
            show(p3);
        else if (FriskPanel::UsePanel() && FriskPanel::UseClassic())
        {
            show(p3);
            classic(p3);
        }
        else
            classic(p3);
    });
}

static void AutoRunStep(int stepId, int pedRef, int token)
{
    Ped* p = AutoApproachPed(pedRef, token);
    if (!p) return;
    switch (stepId)
    {
        case AA_FRISK: Pullover::MandarRevistarPed(p, true); break;   // mesma animacao/fala do "Mandar revistar", sem abrir o painel
        case AA_RG:    AutoStepAskDoc(pedRef, token, false); break;
        case AA_CNH:   AutoStepAskDoc(pedRef, token, true); break;
        case AA_TALK:  Conversas::StartRandomConversation(p); break;
        default: break;
    }
}

// Executa as etapas na ordem; o tempo de cada etapa conta do INICIO dela ate o inicio da proxima.
static void AutoRunSequence(std::shared_ptr<std::vector<int>> steps, size_t idx, int pedRef, int token)
{
    if (token != s_autoApproachToken) return;
    if (idx >= steps->size())
    {
        // solta o individuo so depois que a animacao da revista (8,5 s) acabou, mesmo se a ultima etapa tem tempo curto
        WAIT(9000, [pedRef, token]() { AutoApproachFinish(pedRef, token); });
        return;
    }
    if (!AutoApproachPed(pedRef, token))
    {
        AutoApproachFinish(pedRef, token);
        return;
    }
    const int stepId = (*steps)[idx];
    AutoRunStep(stepId, pedRef, token);
    int delayMs = g_autoApproachDelaySec[stepId] * 1000;
    if (delayMs < 0) delayMs = 0;
    WAIT(delayMs, [steps, idx, pedRef, token]() { AutoRunSequence(steps, idx + 1, pedRef, token); });
}

void Pullover::StartAutoApproach(int pedRef)
{
    if (Partners::GetPartners().empty()) return;

    // etapas ligadas, ordenadas por ordem (empate: ordem fixa revista, RG, CNH, conversa)
    auto steps = std::make_shared<std::vector<int>>();
    for (int o = 1; o <= 5; o++)
        for (int id = 0; id < AA_COUNT; id++)
            if (g_autoApproachOrder[id] == o) steps->push_back(id);
    if (steps->empty()) return;

    const int token = ++s_autoApproachToken;

    auto start = std::make_shared<std::function<void(int)>>();
    std::weak_ptr<std::function<void(int)>> weak = start;   // fraco: o proprio WAIT segura a funcao viva (sem ciclo)
    *start = [pedRef, token, weak, steps](int elapsedMs) {
        Ped* p = AutoApproachPed(pedRef, token);
        if (!p) return;

        // V99: espera a APROXIMACAO TERMINAR de verdade (antes a revista comecava com o parceiro ainda andando e a
        // pose de espera cortava a animacao). Depois +1 s para a pose de espera nao sobrescrever a animacao da revista.
        CVector pedPos = GetPedPosition(p->ref);
        const float arrive = (PARTNER_APPROACH_DIST_CM / 100.0f) + 2.5f;
        const bool arrived = !Partners::IsApproachRunning() && Partners::AnyPartnerNear(pedPos, arrive);
        if (!arrived && elapsedMs < 25000)
        {
            if (auto self = weak.lock())
                WAIT(250, [self, elapsedMs]() { (*self)(elapsedMs + 250); });
            return;
        }

        WAIT(1000, [steps, pedRef, token]() { AutoRunSequence(steps, 0, pedRef, token); });
    };
    (*start)(0);
}

void Pullover::MandarAlgemarPed(Ped* ped)
{
    if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref))
    {
        BottomMessage::SetMessage(GetTranslatedText("t_invalid_pedestrian"), 2500);
        return;
    }

    auto pedPos = GetPedPosition(ped->ref);
    Ped* partner = Partners::GetClosestPartnerOnFoot(pedPos);

    if (!partner)
    {
        BottomMessage::SetMessage(GetTranslatedText("t_no_partners_nearby"), 3000);
        return;
    }

    int partnerHandle = partner->ref;
    int pedHandle = ped->ref;

    // Impede fuga durante a algema
    ped->flags.isBeingFrisked = true;
    ped->flags.isFleeing = false;

    BottomMessage::SetMessage(GetTranslatedText("t_partner_handcuffing"), 2000);

    // Tira do grupo para a IA de seguir nao puxar ele do lugar
    REMOVE_ACTOR_FROM_GROUP(partnerHandle);
    Partners::SuspendAutoFollow(partnerHandle, 12000);
    CLEAR_ACTOR_TASK(partnerHandle);

    // Mesmo offset da revista (~atras do individuo)
    auto heading = GET_CHAR_HEADING(pedHandle);
    auto newPos = GetPedPositionWithOffset(pedHandle, CVector(0.0f, -0.9f, 0.0f));
    SET_CHAR_COORDINATES(partnerHandle, newPos.x, newPos.y, newPos.z);
    SET_CHAR_HEADING(partnerHandle, heading);
    CLEAR_ACTOR_TASK(partnerHandle);

    // Som da algema no individuo
    if (audioHandcuff)
    {
        auto a = audioHandcuff->GetRandomAudio();
        if (a)
            a->Play();
        else
            fileLog->Error("handcuff.wav nao carregado (coloque em assets/audios/officer/handcuff.wav)");
    }

    ped->flags.isHandcuffed = true;
    ped->SetAnim("bomber", "PED");

    // 2 segundos parado no offset, depois volta ao grupo (sem anim extra)
    WAIT(2000, [partnerHandle, pedHandle]() {
        auto pp = Peds::GetPed(pedHandle);
        if (pp && Peds::IsValid(pp))
            pp->flags.isBeingFrisked = false;

        if (!ACTOR_DEFINED(partnerHandle))
            return;

        CLEAR_ACTOR_TASK(partnerHandle);

        auto playerActor = GET_PLAYER_ACTOR(0);
        auto playerGroup = GET_PLAYER_GROUP(0);
        PUT_ACTOR_IN_GROUP_AS_LEADER(partnerHandle, playerActor);
        PUT_ACTOR_IN_GROUP(playerGroup, partnerHandle);

        BottomMessage::SetMessage(GetTranslatedText("t_suspect_handcuffed"), 3000);
    });
}

void Pullover::TeleportVehicleToPatio(Vehicle* vehicle)
{
    // Nome "patio": na pratica DESTROI o veiculo com checks (nao teleporta)
    if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
    {
        BottomMessage::SetMessage(GetTranslatedText("t_invalid_vehicle"), 2500);
        return;
    }

    // Nao destroi se o player estiver dentro
    if (vehicle->IsPlayerInside())
    {
        BottomMessage::SetMessage(GetTranslatedText("t_leave_the_vehicle_first"), 2500);
        return;
    }

    int carRef = vehicle->ref;

    // Limpa ocupantes atuais do carro (se ainda estiverem dentro)
    auto occupants = vehicle->GetCurrentOccupants();
    for (int pedRef : occupants)
    {
        if (!ACTOR_DEFINED(pedRef)) continue;
        if (IS_CHAR_IN_ANY_CAR(pedRef))
        {
            // tira do carro com seguranca
            // (CLEAR + deixar o destroy do veiculo cuidar depois)
            CLEAR_ACTOR_TASK(pedRef);
        }
    }

    vehicle->flags.showWidget = false;
    vehicle->HideBlip();

    // Desvincula owners. Abordados que JA SAIRAM do carro mantem widget/icone.
    auto owners = vehicle->GetOwners();
    for (int pedRef : owners)
    {
        auto ped = Peds::GetPed(pedRef);
        if (!ped || !Peds::IsValid(ped)) continue;

        ped->vehicleOwned = -1;

        bool stillInThisCar = false;
        if (ACTOR_DEFINED(pedRef) && ped->IsInAnyCar())
        {
            int pedCar = ped->GetCurrentCar();
            if (pedCar == carRef)
                stillInThisCar = true;
        }

        if (stillInThisCar)
        {
            // Ainda dentro: some com o carro
            Criminals::RemoveCriminal(ped);
            ped->flags.showWidget = false;
            ped->HideBlip();
        }
        else
        {
            // Ja abordado a pe: mantem (ou restaura) widget
            if (Criminals::IsCriminal(ped) || ped->flags.hasSurrended || ped->flags.isHandcuffed)
            {
                ped->flags.showWidget = true;
                if (!ped->flags.showBlip)
                    ped->ShowBlip(COLOR_CRIMINAL);
            }
        }
    }

    vehicle->QueueDestroy(false);

    BottomMessage::SetMessage(GetTranslatedText("t_vehicle_sent_to_impound"), 3000);
}
