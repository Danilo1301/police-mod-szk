#include "ModPolicia.h"
#include "Pullover.h"

#include "DualPatrol.h"
#include "Vehicle.h"
#include "Vehicles.h"
#include "CleoFunctions.h"
#include "RadioWindow.h"
#include "BackupUnits.h"
#include "GasolineSystem.h"

bool ModPolicia::IsRadioOpen()
{
    // MainContainer existe depois do Initialize; so conta como aberto se VISIVEL
    return RadioWindow::MainContainer != nullptr && RadioWindow::MainContainer->isVisible;
}

bool ModPolicia::IsMenuOpen()
{
    // Nao bloquear o painel do Giroflex.
    // So considera "menu aberto" quando o radio do policia esta visivel.
    // (MainContainer != null sozinho quebrava o painel — ele sempre existe apos init)
    return RadioWindow::MainContainer != nullptr && RadioWindow::MainContainer->isVisible;
}

bool ModPolicia::HasDualPatrolUnits()
{
    // (V216) so DualPatrol; veiculos estaticos de emergencia nao entram na integracao do Giroflex
    return DualPatrol::HasAnyUnit();
}

int ModPolicia::GetDualPatrolVehicles(int* outHandles, int* outModels, int maxCount)
{
    if (!outHandles || maxCount <= 0)
        return 0;

    int n = 0;
    // DualPatrol
    for (auto* vehicle : DualPatrol::escortVehicles)
    {
        if (n >= maxCount)
            break;

        // CRASH FIX (v103): escortVehicles pode ter ponteiro ja destruido entre uma limpeza e outra
        // (o GiroflexVSL chama isso a cada frame, antes do DualPatrol::Update limpar a lista).
        // Ler vehicle->ref de objeto liberado dava handle lixo e o CAR_DEFINED (opcode 056E) crashava.
        // IsValid so confere o ponteiro no mapa de veiculos vivos, sem tocar no objeto antes disso.
        if (!vehicle || !Vehicles::IsValid(vehicle))
            continue;

        // Integracao do Giroflex: SO viaturas do DualPatrol. Helicoptero (favela/Aguia/orbit) fica de fora.
        if (!vehicle->flags.isDualPatrol || DualPatrol::IsHeliUnit(vehicle))
            continue;

        int h = vehicle->ref;
        if (h <= 0)
            continue;

        if (!CAR_DEFINED(h))
            continue;

        outHandles[n] = h;
        if (outModels)
            outModels[n] = vehicle->GetModelId();
        n++;
    }
    // (V216) Veiculos estaticos de emergencia NAO entram mais: a sirene/luzes do Giroflex so sincronizam com viaturas do DualPatrol.
    return n;
}

static ModPolicia modPoliciaLocal;
IModPolicia* modPolicia = &modPoliciaLocal;

bool ModPolicia::HasPulloverTarget(float maxDistance, bool requireInFront)
{
    try {
        return Pullover::HasClosestTarget(maxDistance, requireInFront);
    } catch (...) {
        return false;
    }
}

void ModPolicia::TryPulloverFromController(float maxDistance, bool requireInFront)
{
    try {
        // Nao abrir menu (igual maozinha / abordagem antiga do painel)
        Pullover::SetAllowOpenMenu(false);
        Pullover::TryPulloverClosestTarget(maxDistance, requireInFront);
    } catch (...) {
    }
}

int ModPolicia::GetDualPatrolEscortHandles(int* outHandles, int maxCount)
{
    // Barato de proposito (o LightsFuncs chama varias vezes por segundo): so copia a lista pronta do DualPatrol.
    // Nada de opcode nem de varrer escortVehicles aqui; o LightsFuncs valida cada handle no pool do jogo.
    if (!outHandles || maxCount <= 0)
        return 0;
    try {
        return DualPatrol::GetHandleSnapshot(outHandles, maxCount);
    } catch (...) {
        return 0;
    }
}

int ModPolicia::GetFuelInterfaceVersion()
{
    return 1;
}

bool ModPolicia::GetFuelHudInfo(float* outPercent)
{
    // Barato de proposito (chamado todo quadro pelo VitalsSurvivalTW): so le valores ja calculados pelo GasolineSystem.
    try {
        float pct = 0.0f;
        const bool ok = GasolineSystem::GetHudFuelInfo(pct);
        if (outPercent) *outPercent = pct;
        return ok;
    } catch (...) {
        return false;
    }
}

void ModPolicia::SetExternalFuelHud(bool external)
{
    try {
        GasolineSystem::SetExternalHud(external);
    } catch (...) {
    }
}
