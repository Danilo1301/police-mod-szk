#include "PoliceBase.h"

#include "CleoFunctions.h"
#include "Vehicles.h"
#include "BottomMessage.h"
#include "Peds.h"
#include "Partners.h"
#include "Escort.h"
#include "Criminals.h"
#include "MapIcons.h"

PoliceBase::PoliceBase()
{
    leaveCriminalCheckpoint = Checkpoints::CreateCheckpoint(CVector(0, 0, 0));
    leaveCriminalCheckpoint->onEnterCheckpoint = []() {
        auto playerActor = GetPlayerActor();

        // A pe carregando criminoso: entrega direto (sem precisar de viatura)
        if (Escort::IsCarryingSomeone())
        {
            auto deliverOne = [](Ped*& slot) {
                if (!slot || !Peds::IsValid(slot)) { slot = nullptr; return 0; }
                Ped* ped = slot;
                slot = nullptr;
                ped->flags.beeingEscorted = false;
                ped->flags.isFleeing = false;
                if (ACTOR_DEFINED(ped->ref))
                {
                    try {
                        FREEZE_CHAR_POSITION(ped->ref, false);
                        CLEAR_ACTOR_TASK(ped->ref);
                    } catch (...) {}
                }
                Criminals::RemoveCriminal(ped);
                WAIT(500, [ped]() {
                    if (ped) ped->QueueDestroy();
                });
                return 1;
            };
            extern Ped* g_carryingPed2;
            int n = 0;
            n += deliverOne(g_carryingPed);
            n += deliverOne(g_carryingPed2);
            if (n > 0)
            {
                if (n == 1)
                    BottomMessage::SetMessage(GetTranslatedText("t_the_suspect_was_handed_to_justice"), 3000);
                else
                    BottomMessage::SetMessage(GetTranslatedText("t_suspects_to_justice_prefix") + std::to_string(n) + GetTranslatedText("t_suspects_to_justice_suffix"), 3000);
                Partners::OnCustodyDelivered();
                return;
            }
        }

        auto vehicleRef = GetVehiclePedIsUsing(playerActor);

        if(vehicleRef <= 0)
        {
            BottomMessage::SetMessage(GetTranslatedText("t_you_are_not_in_a_vehicle"), 2000);
            return;
        }

        auto vehicle = Vehicles::GetVehicle(vehicleRef);
        if (!vehicle) return;

        std::vector<Ped*> pedsEscorted;

        auto passengers = vehicle->GetCurrentPassengers();
        for(auto passengerRef : passengers)
        {
            auto ped = Peds::GetPed(passengerRef);
            if (!ped) continue;

            if(ped->flags.beeingEscorted)
            {
                pedsEscorted.push_back(ped);
            }
        }

        if (vehicle->trunk)
            vehicle->trunk->CheckForNulls();

        bool hasPedsInTrunk = vehicle->trunk && vehicle->trunk->GetPedsInTrunk().size() > 0;

        if(pedsEscorted.size() == 0 && !hasPedsInTrunk)
        {
            BottomMessage::SetMessage(GetTranslatedText("t_you_are_not_transporting_a_suspect"), 2000);
            return;
        }

        int numSuspects = 0;

        for(auto ped : pedsEscorted)
        {
            numSuspects++;

            // Libera o reforco de ficar no banco (senao o Update recoloca)
            ped->flags.beeingEscorted = false;
            ped->LeaveCar();

            WAIT(3000, [ped]() {
                ped->QueueDestroy();
            });
        }

        auto pedsInTrunkCopy = vehicle->trunk->GetPedsInTrunk();

        for(auto pedRef : pedsInTrunkCopy)
        {
            numSuspects++;
            vehicle->trunk->RemovePed(pedRef);

            auto ped = Peds::GetPed(pedRef);

            WAIT(2000, [ped]() {
                ped->QueueDestroy();
            });
        }

        if(numSuspects == 1)
        {
            BottomMessage::SetMessage(GetTranslatedText("t_the_suspect_was_handed_to_justice"), 3000);
        Partners::OnCustodyDelivered();
        } else {
            BottomMessage::SetMessage(GetTranslatedText("t_suspects_to_justice_prefix") + std::to_string(pedsEscorted.size()) + GetTranslatedText("t_suspects_to_justice_suffix"), 3000);
        Partners::OnCustodyDelivered();
        }

        //BottomMessage::AddMessage("Recompensa: ~g~R$ 0", 3000);
    };

    getPartnerCheckpoint = Checkpoints::CreateCheckpoint(CVector(0, 0, 0));
    getPartnerCheckpoint->onEnterCheckpoint = []() {

        auto vehicleRef = GetVehiclePedIsUsing(GetPlayerActor());
        if(vehicleRef > 0)
        {
            BottomMessage::SetMessage(GetTranslatedText("error_cant_be_inside_vehicle"), 3000);
            return;
        }

        Partners::CreateSpawnPartnerMenu();
    };
}

void PoliceBase::SyncCheckpoints()
{
    const float kBaseRadius = 2.0f;
    const float r = ScaledCircleRadius(kBaseRadius, POLICE_CIRCLE_SCALE);
    const bool hide = POLICE_HIDE_CIRCLE != 0;

    if (leaveCriminalCheckpoint)
    {
        leaveCriminalCheckpoint->position = leaveCriminalPosition;
        leaveCriminalCheckpoint->radius = r;
        leaveCriminalCheckpoint->hidden = hide || IsZero(leaveCriminalPosition);
    }
    if (getPartnerCheckpoint)
    {
        getPartnerCheckpoint->position = getPartnerPosition;
        getPartnerCheckpoint->radius = r;
        getPartnerCheckpoint->hidden = hide || IsZero(getPartnerPosition);
    }
}

void PoliceBase::Update()
{
    SyncCheckpoints();

    auto playerActor = GetPlayerActor();
    auto vehicleRef = GetVehiclePedIsUsing(playerActor);
    
    auto currentPosition = vehicleRef > 0 ? GetCarPosition(vehicleRef) : GetPlayerPosition();

    // Posicao 0,0,0 = nao definida: nao dispara checkpoint
    if (!IsZero(leaveCriminalPosition)) leaveCriminalCheckpoint->CheckEntered(currentPosition);
    if (!IsZero(getPartnerPosition)) getPartnerCheckpoint->CheckEntered(currentPosition);
}

void PoliceBase::OnPostDrawRadar()
{
    auto position = basePosition;
    if (IsZero(position)) return;
    if (!ShouldDrawRadarIcon(position, LOCATION_BLIP_MAX_DIST)) return;
    mszk::ITexture* tex = MapIcons::Get(iconFile, texturePoliceDP);
    if (!tex) return;
    ui::DrawTextureOnRadar(tex, position, CRGBA(255, 255, 255), ApplyBlipSize(50.0f));
}

void PoliceBase::OnDraw()
{
    // Blip 3D (mundo) da delegacia: so perto (LOCATION_BLIP_MAX_DIST), so com a opcao ligada.
    // NAO depende de SHOW_BLIP_3D_EMERGENCY / SHOW_BLIP_3D_CRIMINAL. Nao mexe no radar.
    if (SHOW_BLIP_3D_STATION == 0) return;
    if (IsZero(basePosition)) return;
    if (IsGamePausedForRadar()) return;

    if (!g_playerPosition) return;
    float dx = basePosition.x - g_playerPosition->x;
    float dy = basePosition.y - g_playerPosition->y;
    float maxDist = LOCATION_BLIP_MAX_DIST;
    if (maxDist > 0.0f && (dx * dx + dy * dy) > (maxDist * maxDist)) return;

    auto position = basePosition;
    position.z += 1.8f;
    mszk::ITexture* tex = MapIcons::Get(iconFile, texturePoliceDP);
    if (!tex) return;
    ui::DrawTextureOnWorld(tex, position, CRGBA(255, 255, 255), CVector2D(100, 100));
}