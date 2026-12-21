#include "HospitalBase.h"

#include "CleoFunctions.h"
#include "Vehicles.h"
#include "BottomMessage.h"
#include "Peds.h"
#include "Callouts.h"
#include "MapIcons.h"

// Tempo parado no circulo para entregar o paciente
static float HospitalHoldMs() { return (float)(RESCUE_HOSPITAL_HOLD_MS > 500 ? RESCUE_HOSPITAL_HOLD_MS : 3000); }

static void DeliverPatientsFromVehicle(Vehicle* vehicle)
{
    if (!vehicle) return;

    std::vector<Ped*> patients;

    auto passengers = vehicle->GetCurrentPassengers();
    for (auto passengerRef : passengers)
    {
        auto ped = Peds::GetPed(passengerRef);
        if (!ped || !Peds::IsValid(ped)) continue;
        if (ped->flags.isRescuePatient)
            patients.push_back(ped);
    }

    if (vehicle->trunk)
    {
        vehicle->trunk->CheckForNulls();
        for (auto pedRef : vehicle->trunk->GetPedsInTrunk())
        {
            auto ped = Peds::GetPed(pedRef);
            if (ped && Peds::IsValid(ped) && ped->flags.isRescuePatient)
                patients.push_back(ped);
        }
    }

    if (patients.empty())
        return;

    for (auto ped : patients)
    {
        if (vehicle->trunk)
            vehicle->trunk->RemovePed(ped->ref);
        ped->LeaveCar();
        ped->flags.isRescuePatient = false;
        ped->flags.beeingEscorted = false;
        ped->flags.showWidget = false;
        ped->HideBlip();

        WAIT(2500, [ped]() {
            if (ped && Peds::IsValid(ped))
                ped->QueueDestroy();
        });
    }

    BottomMessage::SetMessage(GetTranslatedText("t_patient_at_hospital"), 4000);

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
}

HospitalBase::HospitalBase()
{
    leavePatientCheckpoint = Checkpoints::CreateCheckpoint(CVector(0, 0, 0));
    if (leavePatientCheckpoint)
        leavePatientCheckpoint->radius = 4.0f;

    leavePatientHeliCheckpoint = Checkpoints::CreateCheckpoint(CVector(0, 0, 0));
    if (leavePatientHeliCheckpoint)
        leavePatientHeliCheckpoint->radius = 4.0f;
}

static bool VehicleHasRescuePatient(Vehicle* vehicle)
{
    if (!vehicle) return false;
    for (auto pr : vehicle->GetCurrentPassengers())
    {
        auto ped = Peds::GetPed(pr);
        if (ped && ped->flags.isRescuePatient) return true;
    }
    if (vehicle->trunk)
    {
        vehicle->trunk->CheckForNulls();
        for (auto pr : vehicle->trunk->GetPedsInTrunk())
        {
            auto ped = Peds::GetPed(pr);
            if (ped && ped->flags.isRescuePatient) return true;
        }
    }
    return false;
}

static void TickHold(float& holdMs, Checkpoint* cp, CVector currentPosition, Vehicle* vehicle)
{
    if (!cp) return;

    if (cp->IsInRange(currentPosition))
    {
        float dt = menuSZK ? (float)menuSZK->deltaTime : 50.0f;
        holdMs += dt;
        if (holdMs >= HospitalHoldMs())
        {
            holdMs = 0.0f;
            DeliverPatientsFromVehicle(vehicle);
        }
    }
    else
    {
        holdMs = 0.0f;
    }
}

void HospitalBase::SyncCheckpoints()
{
    const float kBaseRadius = 4.0f;
    const float r = ScaledCircleRadius(kBaseRadius, HOSPITAL_CIRCLE_SCALE);
    const bool hide = HOSPITAL_HIDE_CIRCLE != 0;

    hasLeaveHeli = !IsZero(leavePatientHeliPosition);

    // Sem "deixar vitima" definido e sem circulo de heli: o blip do hospital serve de circulo
    if (!IsZero(leavePatientPosition))
        groundEffectivePosition = leavePatientPosition;
    else if (!hasLeaveHeli)
        groundEffectivePosition = basePosition;
    else
        groundEffectivePosition = CVector(0, 0, 0);
    hasLeaveGround = !IsZero(groundEffectivePosition);

    if (leavePatientCheckpoint)
    {
        leavePatientCheckpoint->position = groundEffectivePosition;
        leavePatientCheckpoint->radius = r;
        leavePatientCheckpoint->hidden = hide || !hasLeaveGround;
    }
    if (leavePatientHeliCheckpoint)
    {
        leavePatientHeliCheckpoint->position = leavePatientHeliPosition;
        leavePatientHeliCheckpoint->radius = r;
        leavePatientHeliCheckpoint->hidden = hide || !hasLeaveHeli;
    }
}

void HospitalBase::Update()
{
    SyncCheckpoints();

    auto vehicleRef = GetVehiclePedIsUsing(GetPlayerActor());
    if (vehicleRef <= 0)
    {
        groundHoldMs = 0.0f;
        heliHoldMs = 0.0f;
        return;
    }

    auto vehicle = Vehicles::GetVehicle(vehicleRef);
    if (!VehicleHasRescuePatient(vehicle))
    {
        groundHoldMs = 0.0f;
        heliHoldMs = 0.0f;
        return;
    }

    auto currentPosition = GetCarPosition(vehicleRef);

    if (hasLeaveGround && leavePatientCheckpoint)
    {
        TickHold(groundHoldMs, leavePatientCheckpoint, currentPosition, vehicle);
    }

    if (hasLeaveHeli && leavePatientHeliCheckpoint)
    {
        TickHold(heliHoldMs, leavePatientHeliCheckpoint, currentPosition, vehicle);
    }
}

void HospitalBase::OnPostDrawRadar()
{
    if (IsZero(basePosition)) return;
    void* tex = MapIcons::Get(iconFile, textureHospitalDP);
    if (tex == nullptr) return;
    if (!ShouldDrawRadarIcon(basePosition, LOCATION_BLIP_MAX_DIST)) return;
    menuSZK->DrawTextureOnRadar(tex, basePosition, CRGBA(255, 255, 255), ApplyBlipSize(50.0f));
}

void HospitalBase::OnDraw()
{
    // Apenas radar (OnPostDrawRadar). Sem blip no meio da tela.
}
