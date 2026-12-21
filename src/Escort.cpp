#include <chrono>
#include <memory>
#include "RadioWindow.h"
#include "Trunk.h"
#include "Escort.h"
#include "PoliceVehicles.h"
#include "AudioCollection.h"
#include "IMultiRemap.h"

extern IMultiRemap* multiRemap;
#include "callouts/ScientificPoliceCallout.h"

#include "CleoFunctions.h"
#include "TopMessage.h"
#include "Vehicles.h"
#include "Peds.h"
#include "ScriptTask.h"
#include "BottomMessage.h"
#include "Criminals.h"
#include "ModelLoader.h"
#include "PoliceVehicleData.h"
#include <map>
#include <vector>
#include <string>
#include "BackupUnits.h"

// V224: policiais que desceram da viatura de conducao (inclui quem nao esta na lista de "owners").
// Antes so os owners voltavam pra viatura: o outro policial ficava parado no local e a viatura ia embora sem ele.
static std::map<int, std::vector<int>> g_transportCrew;

Ped* g_escortingPed = nullptr;
Ped* g_carryingPed = nullptr;
Ped* g_carryingPed2 = nullptr;

bool g_pedWasInAVehicle = false;
static bool g_transportInProgress = false;
static int g_transportCarRef = 0;

void Escort::Update()
{
    bool playerActor = GetPlayerActor();
    bool isInCar = IS_CHAR_IN_ANY_CAR(playerActor);

    if (g_pedWasInAVehicle != isInCar)
    {
        g_pedWasInAVehicle = isInCar;
        if (isInCar)
            OnPlayerEnterVehicle();
    }

    auto updateCarried = [](Ped* ped, float sideX) {
        if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) return;
        int playerActor = GetPlayerActor();
        // Frente do player + lateral (sideX: -0.3 esq, 0 meio, +0.3 dir)
        auto pos = GetPedPositionWithOffset(playerActor, CVector(sideX, 1.1f, 0));
        ped->SetPosition(pos);
        try {
            float heading = GET_CHAR_HEADING(playerActor);
            SET_CHAR_HEADING(ped->ref, heading);
            if (ped->flags.isHandcuffed)
            {
                if (!ped->IsPerformingAnimation("bomber"))
                    ped->SetAnim("bomber", "PED");
            }
        } catch (...) {}
    };

    if (g_carryingPed || g_carryingPed2)
    {
        // Dois: 0.3m esquerda e 0.3m direita | Um so: centro
        if (g_carryingPed && g_carryingPed2)
        {
            updateCarried(g_carryingPed, -0.3f);
            updateCarried(g_carryingPed2, 0.3f);
        }
        else if (g_carryingPed)
            updateCarried(g_carryingPed, 0.0f);
        else
            updateCarried(g_carryingPed2, 0.0f);
    }
}

void Escort::OpenEscortWindow(Ped* ped)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_escort"));
    
    {
        auto button = window->AddButton(GetTranslatedText("escort_carry"));
        button->onClick->Add([window, ped]() {
            window->Close();

            if(g_carryingPed)
            {
                BottomMessage::SetMessage(GetTranslatedText("error_already_escorting"), 3000);
                return;
            }
            if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref))
                return;

            // 1) Algemar silencioso (sem som, sem mensagem) — impede corrida
            ped->flags.isHandcuffed = true;
            ped->flags.isFleeing = false;
            ped->flags.canFleeAfterSurrender = false;
            // NAO esconde o widget
            // ped->flags.showWidget permanece como estava
            try {
                CLEAR_ACTOR_TASK(ped->ref);
                FREEZE_CHAR_POSITION(ped->ref, false);
                ped->SetAnim("bomber", "PED"); // mao pra tras (igual algema)
            } catch (...) {}

            // 2) Depois de 500ms, inicia o carregar
            const int pedRef = ped->ref;
            WAIT(500, [pedRef]() {
                auto p = Peds::GetPed(pedRef);
                if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(pedRef))
                    return;
                if (g_carryingPed)
                    return; // ja esta carregando outro

                // Mantem algemado / sem fuga
                p->flags.isHandcuffed = true;
                p->flags.isFleeing = false;
                p->flags.canFleeAfterSurrender = false;
                // Widget continua (nao some)
                try {
                    if (!p->IsPerformingAnimation("bomber"))
                        p->SetAnim("bomber", "PED");
                } catch (...) {}

                g_carryingPed = p;
                BottomMessage::SetMessage(GetTranslatedText("carrying_suspect"), 3000);
            });
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("escort_follow"));
        button->onClick->Add([window, ped]() {
            window->Close();

            if(Escort::IsEscortingSomeone())
            {
                BottomMessage::SetMessage(GetTranslatedText("error_already_escorting"), 3000);
                return;
            }

            // So zera chance de correr — sem algema automatica
            if (ped)
            {
                ped->flags.isFleeing = false;
                ped->flags.canFleeAfterSurrender = false;
            }
            ped->flags.showWidget = false;

            Escort::EscortPed(ped);
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("call_transport"));
        button->onClick->Add([window, ped]() {
            window->Close();
            // So zera chance de correr — sem algema automatica
            if (ped)
            {
                ped->flags.isFleeing = false;
                ped->flags.canFleeAfterSurrender = false;
            }
            Escort::CallTransportVehicle(ped);
        });
    }

    if (ped->flags.isInconcious == false)
    {
        auto button = window->AddButton(GetTranslatedText("t_teleport_to_prison"));
        button->onClick->Add([window, ped]() {
            window->Close();

            if (g_carryingPed == ped)
                g_carryingPed = nullptr;
            if (g_carryingPed2 == ped)
                g_carryingPed2 = nullptr;
            if (g_escortingPed == ped)
                g_escortingPed = nullptr;

            Criminals::RemoveCriminal(ped);
            ped->QueueDestroy();
            BottomMessage::SetMessage(GetTranslatedText("t_suspect_was_arrested"), 3000);
        });
    }

    {
        auto button = window->AddButton("~r~" + GetTranslatedText("close"));
        button->onClick->Add([window]() {
            window->Close();
        });
    }
}

void Escort::OpenCarryingPedOptions(Ped* ped)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_escort"));
    
    {
        auto button = window->AddButton(GetTranslatedText("stop_carry"));
        button->onClick->Add([window]() {
            window->Close();

            g_carryingPed = nullptr;
            g_carryingPed2 = nullptr;
        });
    }

    {
        bool isRescue = g_carryingPed && g_carryingPed->flags.isRescuePatient;
        bool isForensic = g_carryingPed && g_carryingPed->flags.isForensicBody;
        auto button = window->AddButton((isRescue || isForensic) ? GetTranslatedText("t_put_in_police_car") : GetTranslatedText("put_ped_in_trunk"));
        button->onClick->Add([window]() {
            window->Close();

            auto vehicle = GetClosestOpenTrunk();

            if(!vehicle)
            {
                bool rescue = g_carryingPed && g_carryingPed->flags.isRescuePatient;
                bool forensic = g_carryingPed && g_carryingPed->flags.isForensicBody;
                BottomMessage::SetMessage((rescue || forensic)
                    ? "~r~O paciente nao esta perto de um veiculo"
                    : "~r~O suspeito nao esta perto de um porta malas", 3000);
                return;
            }

            if (vehicle->trunk)
            {
                vehicle->trunk->CheckForNulls();
                int already = (int)vehicle->trunk->GetPedsInTrunk().size();
                int adding = (g_carryingPed ? 1 : 0) + (g_carryingPed2 ? 1 : 0);
                if (already + adding > vehicle->trunk->GetCapacity())
                {
                    BottomMessage::SetMessage(GetTranslatedText("t_police_car_full"), 3000);
                    return;
                }
            }

            bool wasForensic = (g_carryingPed && g_carryingPed->flags.isForensicBody)
                || (g_carryingPed2 && g_carryingPed2->flags.isForensicBody);
            if (g_carryingPed)
            {
                vehicle->trunk->AddPedToTrunk(g_carryingPed->ref);
                g_carryingPed = nullptr;
            }
            if (g_carryingPed2)
            {
                vehicle->trunk->AddPedToTrunk(g_carryingPed2->ref);
                g_carryingPed2 = nullptr;
            }
            if (wasForensic)
                NotifyForensicBodyRemoved();
            BackupUnits::DismissStaticEmergency();
        });
    }

    {
        auto button = window->AddButton("~r~" + GetTranslatedText("close"));
        button->onClick->Add([window]() {
            window->Close();
        });
    }
}

void Escort::EscortPed(Ped* _ped)
{
    auto oldPed = _ped;

    //

    auto modelId = GET_ACTOR_MODEL(oldPed->ref);
    auto position = oldPed->GetPosition();

    auto newPedRef = CREATE_ACTOR_PEDTYPE(PedType::Special, modelId, position.x, position.y, position.z - 0.8f);
    auto newPed = Peds::RegisterPed(newPedRef);

    newPed->CopyFrom(*oldPed);
    newPed->ClearAnim();
    newPed->flags.isFleeing = false;
    newPed->flags.willSurrender = true;
    REMOVE_REFERENCES_TO_ACTOR(newPed->ref);

    oldPed->DestroyImmediate();
    
    //

    g_escortingPed = newPed;

    // Resgate: sem mensagem de seguir (pedido do user)
    if (!newPed->flags.isRescuePatient)
        TopMessage::SetMessage(GetTranslatedText("escort_to_cop_vehicle"));
    
    //

    ScriptTask* taskEnter = new ScriptTask("enter");
    taskEnter->SetStartAgainIfTimeout(3000);
    taskEnter->onBegin = [newPed]() {
        if(newPed->isEnteringCar) return;

        //BottomMessage::SetMessage(GetTranslatedText("t_make_it_follow"), 1000);

        CLEAR_ACTOR_TASK(newPed->ref);
        TASK_FOLLOW_FOOTSTEPS(newPed->ref, GetPlayerActor());
    };
    taskEnter->onExecute = [newPed, taskEnter]() {        
        if(!Peds::IsValid(newPed)) return SCRIPT_CANCEL;

        if(newPed->IsInAnyCar()) return SCRIPT_SUCCESS;

        if(taskEnter->totalTimeElapsed > 70000)
        {
            return SCRIPT_CANCEL;
        }

        // Nao reaplica follow se player ja entrou no veiculo / ped esta entrando
        if (newPed->isEnteringCar) return SCRIPT_KEEP_GOING;
        if (IS_CHAR_IN_ANY_CAR(GetPlayerActor())) return SCRIPT_KEEP_GOING;

        if (ACTOR_DEFINED(newPed->ref))
        {
            newPed->flags.isFleeing = false;
            if ((taskEnter->totalTimeElapsed % 2500) < 50)
            {
                CLEAR_ACTOR_TASK(newPed->ref);
                TASK_FOLLOW_FOOTSTEPS(newPed->ref, GetPlayerActor());
            }
        }

        return SCRIPT_KEEP_GOING;
    };
    taskEnter->onCancel = []() {
        TopMessage::ClearMessage();
    };
    taskEnter->onComplete = []() {
    };
    taskEnter->Start();
}

static void EscortPutPedInVehicleBackSeat(Ped* ped, Vehicle* vehicle)
{
    // Fluxo igual ao 1.0.2 (funcionava): ultimo assento livre de PASSAGEIRO + EnterVehicle.
    // Nao usa motorista (seat 0). Nao faz LeaveCar/WARP agressivo.
    if (!ped || !Peds::IsValid(ped) || !vehicle || !Vehicles::IsValid(vehicle))
        return;
    if (!ACTOR_DEFINED(ped->ref) || !CAR_DEFINED(vehicle->ref))
        return;

    int maxPassengers = CAR_MAX_PASSENGERS(vehicle->ref);
    int lastFreeSeat = -1; // indice CLEO de passageiro (0=dianteiro, 1+=tras)

    for (int seatID = 0; seatID <= maxPassengers; seatID++)
    {
        if (CAR_PASSENGER_SEAT_FREE(vehicle->ref, seatID))
            lastFreeSeat = seatID; // ultimo livre (prefere tras se existir)
    }

    if (lastFreeSeat == -1)
    {
        BottomMessage::SetMessage(GetTranslatedText("t_no_free_seat"), 3000);
        return;
    }

    // Ped::EnterVehicle: seatId 0 = motorista | seatId >= 1 = passageiro (CLEO = seatId-1)
    // lastFreeSeat+1 garante nunca motorista
    ped->flags.isFleeing = false;
    CLEAR_ACTOR_TASK(ped->ref);
    ped->ClearAnim();
    ped->EnterVehicle(vehicle->ref, lastFreeSeat + 1);

    CleoFunctions::AddWaitForFunction("escort_wait_to_enter", [ped]() {
        if (!Peds::IsValid(ped)) return true;
        if (ped->IsInAnyCar()) return true;
        return false;
    }, [ped]() {
        if (!Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) return;
        SET_CHAR_STAY_IN_CAR_WHEN_JACKED(ped->ref, true);
        g_escortingPed = nullptr;
        ped->flags.beeingEscorted = true;
        ped->flags.isFleeing = false;
        TopMessage::ClearMessage();
        if (ped->flags.isRescuePatient)
            BottomMessage::SetMessage(GetTranslatedText("t_take_patient_to_marked_hospital"), 5000);
        else
            BottomMessage::SetMessage(GetTranslatedText("escort_to_police_base"), 5000);
    });

    TopMessage::ClearMessage();
}

void Escort::OnPlayerEnterVehicle()
{
    auto vehicleRef = GetVehiclePedIsUsing(GetPlayerActor());
    auto vehicle = Vehicles::GetVehicle(vehicleRef);

    if (!vehicle) return;
    if (!g_escortingPed) return;

    TopMessage::ClearMessage();

    auto ped = g_escortingPed;
    if (!ped || !Peds::IsValid(ped)) return;

    // Igual fluxo policial: menu para mandar entrar no banco de tras (nao auto / nao motorista)
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        ped->flags.isRescuePatient ? "Paciente" : GetTranslatedText("window_escort"));

    {
        auto button = window->AddButton(GetTranslatedText("t_put_in_back_seat"));
        button->onClick->Add([window, ped, vehicle]() {
            window->Close();
            if (!ped || !Peds::IsValid(ped) || !vehicle || !Vehicles::IsValid(vehicle)) return;
            EscortPutPedInVehicleBackSeat(ped, vehicle);
        });
    }
    {
        auto button = window->AddButton("~r~" + GetTranslatedText("close"));
        button->onClick->Add([window]() {
            window->Close();
        });
    }
}

bool Escort::IsEscortingSomeone()
{
    return g_escortingPed != nullptr;
}

bool Escort::IsCarryingSomeone()
{
    return g_carryingPed != nullptr || g_carryingPed2 != nullptr;
}

bool Escort::IsPedBeeingCarried(Ped* ped)
{
    return ped == g_carryingPed || ped == g_carryingPed2;
}

Vehicle* Escort::GetClosestOpenTrunk()
{
    Ped* carried = g_carryingPed ? g_carryingPed : g_carryingPed2;
    if (!carried) return nullptr;

    auto pedPosition = carried->GetPosition();
    bool specialCarry = carried->flags.isForensicBody || carried->flags.isRescuePatient
        || carried->flags.isInconcious;

    auto vehicles = Vehicles::GetAllCarsInSphere(pedPosition, 14.0f);

    Vehicle* best = nullptr;
    float bestDist = 9999.0f;

    for (auto vehicle : vehicles)
    {
        if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
            continue;

        int modelId = vehicle->GetModelId();
        bool hasCfg = PoliceVehicles::HasTrunkConfig(modelId);
        // Resgate / cientifica / inconsciente: aceita viatura/ambulancia mesmo sem ini de trunk
        bool emergencyModel = (modelId == 416 || modelId == 407 || modelId == 596 || modelId == 597
            || modelId == 598 || modelId == 599 || modelId == 490 || modelId == 523 || modelId == 528);
        if (!hasCfg && !(specialCarry && emergencyModel))
            continue;
        // Garante objeto trunk
        if (!vehicle->trunk)
            continue;

        CVector trunkPos;
        if (vehicle->trunkCheckpoint)
            trunkPos = vehicle->trunkCheckpoint->position;
        else
            trunkPos = GetCarPositionWithOffset(vehicle->ref, vehicle->trunkOffset);

        float d = distanceBetweenPoints(pedPosition, trunkPos);
        float maxD = specialCarry ? 5.0f : 3.5f;
        if (d < maxD && d < bestDist)
        {
            bestDist = d;
            best = vehicle;
        }
    }

    return best;
}

void Escort::RemoveTrunkPedAndCarry(Vehicle* vehicle)
{
    if (!vehicle || !vehicle->trunk) return;
    if (IsCarryingSomeone())
    {
        BottomMessage::SetMessage(GetTranslatedText("already_carrying"), 3000);
        return;
    }

    vehicle->trunk->CheckForNulls();
    auto peds = vehicle->trunk->GetPedsInTrunk();
    if (peds.empty())
    {
        BottomMessage::SetMessage(GetTranslatedText("t_trunk_empty"), 2500);
        return;
    }

    // Aleatorio entre os que estao no porta-malas
    int pick = (int)(rand() % (int)peds.size());
    if (pick < 0) pick = 0;
    if (pick >= (int)peds.size()) pick = (int)peds.size() - 1;
    int pedRef = peds[pick];

    vehicle->trunk->RemovePed(pedRef, true); // silent + RefreshSeats no restante

    auto ped = Peds::GetPed(pedRef);
    if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(pedRef))
        return;

    ped->flags.isFleeing = false;
    ped->flags.canFleeAfterSurrender = false;
    ped->flags.beeingEscorted = false;
    // Mantem widget: pode colocar de novo na viatura ou levar a prisao
    ped->flags.showWidget = true;
    if (ACTOR_DEFINED(pedRef))
    {
        try {
            CLEAR_ACTOR_TASK(pedRef);
            FREEZE_CHAR_POSITION(pedRef, false); // carregar precisa mover
        } catch (...) {}
    }

    g_carryingPed = ped;
    BottomMessage::SetMessage(GetTranslatedText("carrying_suspect"), 3000);
}


void Escort::RemoveBothTrunkPedsAndCarry(Vehicle* vehicle)
{
    if (!vehicle || !vehicle->trunk) return;
    if (IsCarryingSomeone())
    {
        BottomMessage::SetMessage(GetTranslatedText("already_carrying"), 3000);
        return;
    }

    vehicle->trunk->CheckForNulls();
    auto peds = vehicle->trunk->GetPedsInTrunk();
    if (peds.empty())
    {
        BottomMessage::SetMessage(GetTranslatedText("t_trunk_empty"), 2500);
        return;
    }

    // Se so 1: mesmo fluxo de tirar um (centro)
    if (peds.size() == 1)
    {
        RemoveTrunkPedAndCarry(vehicle);
        return;
    }

    // Tira os dois (copia refs antes de remover)
    int a = peds[0];
    int b = peds[1];
    // Se tiver mais de 2, so os dois primeiros da lista
    vehicle->trunk->RemovePed(a, true);
    vehicle->trunk->RemovePed(b, true);

    auto setup = [](int pedRef, Ped*& slot) {
        auto ped = Peds::GetPed(pedRef);
        if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(pedRef))
        {
            slot = nullptr;
            return;
        }
        ped->flags.isFleeing = false;
        ped->flags.canFleeAfterSurrender = false;
        ped->flags.beeingEscorted = false;
        ped->flags.showWidget = true; // widget pra recolocar / prisao
        try {
            CLEAR_ACTOR_TASK(pedRef);
            FREEZE_CHAR_POSITION(pedRef, false);
        } catch (...) {}
        slot = ped;
    };

    setup(a, g_carryingPed);
    setup(b, g_carryingPed2);
    BottomMessage::SetMessage(GetTranslatedText("carrying_suspect"), 3000);
}

void Escort::OpenRemoveTrunkPedMenu(Vehicle* vehicle)
{
    if (!vehicle || !vehicle->trunk) return;
    vehicle->trunk->CheckForNulls();
    if (!vehicle->trunk->HasPedsInside()) return;

    // Se ainda esta em modo edicao (fechou com X sem limpar), limpa preview e sai
    extern int g_trunkEditingVehicleRef;
    if (g_trunkEditingVehicleRef == vehicle->ref)
    {
        Trunk::EndTrunkEdit(vehicle->ref);
        return;
    }

    const int n = (int)vehicle->trunk->GetPedsInTrunk().size();

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("window_trunk_remove"));

    // Viatura de conducao / ambulancia com gente no porta-malas: precisa poder MANDAR a viatura embora
    // (antes so aparecia "tirar do porta-malas" e nao dava para levar o individuo)
    if (vehicle->flags.isTransportUnit)
    {
        bool isAmbulance = (vehicle->GetModelId() == 416);
        auto button = window->AddButton(isAmbulance ? GetTranslatedText("t_take_patient") : GetTranslatedText("t_take_suspect"));
        button->onClick->Add([window, vehicle]() {
            window->Close();
            Escort::TransportTakeAndLeave(vehicle);
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_remove_criminal"));
        button->onClick->Add([window, vehicle]() {
            window->Close();
            Escort::RemoveTrunkPedAndCarry(vehicle);
        });
    }
    if (n >= 2)
    {
        auto button = window->AddButton(GetTranslatedText("t_remove_both"));
        button->onClick->Add([window, vehicle]() {
            window->Close();
            Escort::RemoveBothTrunkPedsAndCarry(vehicle);
        });
    }
    {
        auto button = window->AddButton("~r~" + GetTranslatedText("close"));
        button->onClick->Add([window]() { window->Close(); });
    }
}


void Escort::CallTransportVehicle(Ped* criminal)
{
    OpenTransportSelectMenu(criminal);
}

void Escort::CallAmbulanceTransport(Ped* patient)
{
    if (!patient || !Peds::IsValid(patient) || !ACTOR_DEFINED(patient->ref))
        return;

    // Ambulancia automatica (mesmo fluxo da viatura pra conduzir)
    static PoliceVehicleData amb;
    amb.vehicleModelId = 416;
    amb.skinModelId = 274;
    amb.occupants = 1;
    amb.name = "Ambulancia";
    amb.trunkDisabled = false;
    amb.trunkOffset = CVector(0.0f, -4.0f, 0.0f);
    amb.trunkSeatPosition = CVector(0.30f, -2.60f, 0.90f);
    amb.remaps.clear();

    patient->flags.isRescuePatient = true;
    SpawnTransportUnit(&amb, patient);
}

void Escort::OpenTransportSelectMenu(Ped* criminal)
{
    if (!criminal || !Peds::IsValid(criminal) || !ACTOR_DEFINED(criminal->ref))
    {
        BottomMessage::SetMessage(GetTranslatedText("t_invalid_suspect"), 2500);
        return;
    }

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_transport"));

    if (PoliceVehicles::transportVehicles.empty())
    {
        window->AddText(GetTranslatedText("t_no_car_in_transport_folder"));
    }
    else
    {
        for (size_t i = 0; i < PoliceVehicles::transportVehicles.size(); i++)
        {
            PoliceVehicleData* unit = &PoliceVehicles::transportVehicles[i];
            auto button = window->AddButton(unit->name.empty() ? (GetTranslatedText("t_police_car_number_prefix") + std::to_string(unit->vehicleModelId)) : unit->name);
            button->onClick->Add([window, unit, criminal]() {
                window->Close();
                Escort::SpawnTransportUnit(unit, criminal);
            });
        }
    }

    auto btnClose = window->AddButton("~y~" + GetTranslatedText("close"));
    btnClose->onClick->Add([window]() { window->Close(); });
}

void Escort::SpawnTransportUnit(PoliceVehicleData* unit, Ped* criminal)
{
    if (!unit || !criminal || !Peds::IsValid(criminal) || !ACTOR_DEFINED(criminal->ref))
        return;

    // Resgate usa o audio de solicitar ambulancia no local.
    // Transporte policial continua usando o audio de chamar viatura para conduzir.
    if (criminal->flags.isRescuePatient)
    {
        if (audioRequestAmbulance)
        {
            auto a = audioRequestAmbulance->GetRandomAudio();
            if (a) AudioCollection::PlayAsVoice(audioRequestAmbulance);
        }
    }
    else if (audioRequestTransport)
    {
        auto a = audioRequestTransport->GetRandomAudio();
        if (a)
        {
            RadioWindow::RadioAnimBegin();
            AudioCollection::PlayAsVoice(audioRequestTransport, []() { RadioWindow::RadioAnimEnd(); });
        }
    }

    if (g_carryingPed == criminal)
        g_carryingPed = nullptr;
    if (g_carryingPed2 == criminal)
        g_carryingPed2 = nullptr;
    if (g_escortingPed == criminal)
        g_escortingPed = nullptr;

    criminal->flags.showWidget = false;
    criminal->flags.isHandcuffed = true;
    criminal->flags.isFleeing = false;
    CLEAR_ACTOR_TASK(criminal->ref);
    // Mesma posicao/anim de algemado, parado ate a viatura chegar e ate "Levar individuo"
    criminal->SetAnim("bomber", "PED");
    FREEZE_CHAR_POSITION(criminal->ref, true);

    if (criminal->flags.isRescuePatient)
        BottomMessage::SetMessage(GetTranslatedText("calling_ambulance"), 3000);
    else
        BottomMessage::SetMessage(GetTranslatedText("calling_transport"), 3000);

    int vehicleModelId = unit->vehicleModelId;
    int pedModelId = unit->skinModelId;
    int occupants = unit->occupants;
    if (occupants < 1) occupants = 1;
    if (occupants > 4) occupants = 4;
    std::vector<std::string> remaps = unit->remaps;

    auto position = criminal->GetPosition();
    auto spawnPosition = GET_CLOSEST_CAR_NODE(position.x + 120.0f, position.y, position.z);
    auto targetPosition = GET_CLOSEST_CAR_NODE(position.x, position.y, position.z);
    int criminalRef = criminal->ref;

    // Copia dados de trunk do unit
    CVector trunkOff = unit->trunkOffset;
    CVector trunkSeat = unit->trunkSeatPosition;
    bool trunkDis = unit->trunkDisabled;

    ModelLoader::AddModelToLoad(vehicleModelId);
    ModelLoader::AddModelToLoad(pedModelId, true);
    ModelLoader::LoadAll([vehicleModelId, pedModelId, occupants, remaps, spawnPosition, targetPosition, criminalRef, trunkOff, trunkSeat, trunkDis]() {
        if (!HAS_MODEL_LOADED(vehicleModelId))
        {
            REQUEST_MODEL(vehicleModelId);
            LOAD_REQUESTED_MODELS();
        }
        if (!HAS_MODEL_LOADED(vehicleModelId))
        {
            BottomMessage::SetMessage(GetTranslatedText("t_police_car_model_not_loaded"), 3000);
            auto c = Peds::GetPed(criminalRef);
            if (c && Peds::IsValid(c) && ACTOR_DEFINED(c->ref))
                FREEZE_CHAR_POSITION(c->ref, false);
            return;
        }

        auto carRef = CREATE_CAR_AT(vehicleModelId, spawnPosition.x, spawnPosition.y, spawnPosition.z);
        if (!CAR_DEFINED(carRef))
        {
            BottomMessage::SetMessage(GetTranslatedText("t_failed_to_create_police_car"), 2500);
            return;
        }
        auto car = Vehicles::RegisterVehicle(carRef);
        if (!car) return;   // V219
        car->flags.isTransportUnit = true;
        car->flags.showWidget = false;

        static std::map<int, PoliceVehicleData> s_transportDataByCar;
        PoliceVehicleData td;
        td.vehicleModelId = vehicleModelId;
        td.skinModelId = pedModelId;
        td.occupants = occupants;
        td.trunkDisabled = trunkDis;
        td.trunkOffset = trunkOff;
        td.trunkSeatPosition = trunkSeat;
        s_transportDataByCar[carRef] = td;
        car->policeVehicleData = &s_transportDataByCar[carRef];
        car->trunkOffset = trunkOff;

        PoliceVehicles::ApplyUnitRemap(carRef, remaps);   // V228

        auto driverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(carRef, PedType::Special, pedModelId);
        Peds::RegisterPed(driverRef);
        int nPass = occupants - 1;
        int maxPass = CAR_MAX_PASSENGERS(carRef);   // V219: nunca mais passageiros que bancos
        if (maxPass >= 0 && nPass > maxPass) nPass = maxPass;
        std::vector<int> passRefs;
        for (int i = 0; i < nPass; i++)
        {
            auto pr = CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT(carRef, PedType::Special, pedModelId, i);
            if (pr <= 0 || !ACTOR_DEFINED(pr)) continue;   // V219
            Peds::RegisterPed(pr);
            passRefs.push_back(pr);
        }
        car->SetOwners();
        car->ShowBlip(COLOR_POLICE);
        ENABLE_CAR_SIREN(carRef, true);
        SET_CAR_ENGINE_OPERATION(carRef, true);

        // Mantem criminoso algemado
        auto crim = Peds::GetPed(criminalRef);
        if (crim && Peds::IsValid(crim) && ACTOR_DEFINED(crim->ref))
        {
            crim->SetAnim("bomber", "PED");
            FREEZE_CHAR_POSITION(crim->ref, true);
        }

        ScriptTask* taskDrive = new ScriptTask("transport_arrive");
        taskDrive->onBegin = [carRef, targetPosition]() {
            if (!CAR_DEFINED(carRef)) return;
            SET_CAR_MAX_SPEED(carRef, 25.0f);
            SET_CAR_TRAFFIC_BEHAVIOUR(carRef, DrivingMode::AvoidCars);
            ENABLE_CAR_SIREN(carRef, true);
            CAR_DRIVE_TO(carRef, targetPosition.x, targetPosition.y, targetPosition.z);
        };
        // V97: velocidade e chegada iguais a v74 (25 durante todo o trajeto, sem freio/teto de velocidade na aproximacao).
        // A v96 baixava o teto pra 9 e depois 5 quando faltavam <40 m / <22 m e a viatura engatinhava ate o individuo.
        // Mantido da v96 (sem mexer na velocidade): tambem considera "chegou" se estiver a <=10 m do individuo.
        auto startedAt = std::make_shared<std::chrono::steady_clock::time_point>(std::chrono::steady_clock::now());
        // Distancia escolhida no menu de teste (0 = Padrao: comportamento original, nada muda)
        const int customStopDist = TRANSPORT_STOP_DISTANCE;
        struct CloseApproachState { int reissueMs = 0; int stuckMs = 0; bool started = false; };
        auto approach = std::make_shared<CloseApproachState>();
        taskDrive->onExecute = [carRef, targetPosition, criminalRef, startedAt, customStopDist, approach]() {
            if (!CAR_DEFINED(carRef)) return SCRIPT_CANCEL;

            if (customStopDist > 0)
            {
                // Modo distancia personalizada: so considera "chegou" pela distancia real ate o individuo.
                auto cc = Peds::GetPed(criminalRef);
                if (cc && Peds::IsValid(cc) && ACTOR_DEFINED(cc->ref))
                {
                    const CVector cpos = cc->GetPosition();
                    const float distC = DistanceFromVehicle(carRef, cpos);
                    const float want = (float)customStopDist;
                    if (distC <= want)
                        return SCRIPT_SUCCESS;

                    const int dt = menuSZK ? menuSZK->deltaTime : 50;

                    // Perto do no da rua mas ainda longe do individuo: acelera um pouco e chega mais perto,
                    // dirigindo ate a posicao real dele (reemite no maximo 1x a cada 2 s, sem spam)
                    if (distC < 45.0f)
                    {
                        approach->reissueMs += dt;
                        if (!approach->started || approach->reissueMs >= 2000)
                        {
                            approach->started = true;
                            approach->reissueMs = 0;
                            SET_CAR_MAX_SPEED(carRef, 14.0f);
                            SET_CAR_TRAFFIC_BEHAVIOUR(carRef, DrivingMode::AvoidCars);
                            CAR_DRIVE_TO(carRef, cpos.x, cpos.y, cpos.z);
                        }

                        // Travou/parou antes de chegar (obstaculo): se ja esta a ate 15 m, considera chegou
                        if (CAR_SPEED(carRef) < 0.3f)
                        {
                            approach->stuckMs += dt;
                            if (approach->stuckMs >= 4000 && distC <= 15.0f)
                                return SCRIPT_SUCCESS;
                        }
                        else
                        {
                            approach->stuckMs = 0;
                        }
                    }

                    auto elapsedC = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - *startedAt).count();
                    if (elapsedC > 90 && distC < 30.0f)
                        return SCRIPT_SUCCESS;

                    return SCRIPT_KEEP_GOING;
                }
                // individuo invalido: cai no comportamento original abaixo
            }

            if (DistanceFromVehicle(carRef, targetPosition) < 12.0f)
                return SCRIPT_SUCCESS;

            auto c = Peds::GetPed(criminalRef);
            if (c && Peds::IsValid(c) && ACTOR_DEFINED(c->ref))
            {
                float distPed = DistanceFromVehicle(carRef, c->GetPosition());
                if (distPed <= 10.0f)
                    return SCRIPT_SUCCESS;

                // Trava de seguranca: preso ha mais de 90 s mas ja perto (<30 m) do individuo -> considera chegou
                auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - *startedAt).count();
                if (elapsed > 90 && distPed < 30.0f)
                    return SCRIPT_SUCCESS;
            }

            return SCRIPT_KEEP_GOING;
        };
        taskDrive->onCancel = [criminalRef]() {
            auto c = Peds::GetPed(criminalRef);
            if (c && Peds::IsValid(c) && ACTOR_DEFINED(c->ref))
                FREEZE_CHAR_POSITION(c->ref, false);
        };
        taskDrive->onComplete = [carRef, criminalRef]() {
            if (!CAR_DEFINED(carRef)) return;
            auto car = Vehicles::GetVehicle(carRef);
            if (!car) return;

            SET_CAR_MAX_SPEED(carRef, 0.0f);
            // Mantem giroflex/sirene ligados no local
            ENABLE_CAR_SIREN(carRef, true);

            // Criminoso continua algemado e parado
            auto c = Peds::GetPed(criminalRef);
            if (c && Peds::IsValid(c) && ACTOR_DEFINED(c->ref))
            {
                c->SetAnim("bomber", "PED");
                FREEZE_CHAR_POSITION(c->ref, true);
                c->flags.showWidget = true;
            }

            // Policiais descem (TODOS, motorista e passageiros) e ficam parados
            {
                std::vector<int> crew;
                for (auto r : car->GetCurrentOccupants())
                {
                    if (r <= 0 || !ACTOR_DEFINED(r)) continue;
                    if (r == GetPlayerActor()) continue;
                    if (r == criminalRef) continue;
                    crew.push_back(r);
                }
                for (auto r : car->GetOwners())
                    if (r > 0 && std::find(crew.begin(), crew.end(), r) == crew.end()) crew.push_back(r);
                g_transportCrew[carRef] = crew;
            }
            car->MakeAllOccupantsLeaveReliable();

            CleoFunctions::AddWaitForFunction("transport_cops_out_freeze", [carRef]() {
                if (!CAR_DEFINED(carRef)) return true;
                auto veh = Vehicles::GetVehicle(carRef);
                if (!veh) return true;
                // espera todos os owners fora
                for (auto r : veh->GetOwners())
                {
                    auto p = Peds::GetPed(r);
                    if (p && Peds::IsValid(p) && ACTOR_DEFINED(p->ref) && IS_CHAR_IN_ANY_CAR(p->ref))
                        return false;
                }
                return true;
            }, [carRef]() {
                if (!CAR_DEFINED(carRef)) return;
                auto veh = Vehicles::GetVehicle(carRef);
                if (!veh) return;
                for (auto r : veh->GetOwners())
                {
                    auto p = Peds::GetPed(r);
                    if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(p->ref)) continue;
                    CLEAR_ACTOR_TASK(p->ref);
                    FREEZE_CHAR_POSITION(p->ref, true);
                }
                ENABLE_CAR_SIREN(carRef, true);
            });

            car->flags.isTransportUnit = true;
            car->flags.showWidget = true;

            auto crim2 = Peds::GetPed(criminalRef);
            bool rescue = crim2 && crim2->flags.isRescuePatient;
            BottomMessage::SetMessage(rescue
                ? "~b~Ambulancia no local — use o icone do veiculo"
                : "~b~Viatura no local — use o icone do veiculo", 4000);
        };
        taskDrive->Start();
    });
}

// "Levar individuo / paciente": coloca quem esta perto no porta-malas e manda a viatura embora.
// Usada tanto pelo menu da viatura vazia quanto pelo menu do porta-malas (quando ja tem alguem la dentro).
void Escort::TransportTakeAndLeave(Vehicle* vehicle)
{
    if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
        return;

    bool isAmbulance = (vehicle->GetModelId() == 416);

    // Audio opcional ao levar
    if (audioTransportTakeSuspect)
    {
        auto a = audioTransportTakeSuspect->GetRandomAudio();
        if (a) AudioCollection::PlayAsVoice(audioTransportTakeSuspect);
    }

    bool had = false;
    if (vehicle->trunk)
    {
        // Coloca no porta-malas/veiculo: criminosos OU pacientes de resgate
        auto carPos = vehicle->GetPosition();
        for (auto& kv : Peds::GetPedsMap())
        {
            auto ped = kv.second;
            if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) continue;
            if (ped->IsInAnyCar()) continue;
            bool ok = ped->flags.isHandcuffed || Criminals::IsCriminal(ped) || ped->flags.hasSurrended
                || ped->flags.isRescuePatient || ped->flags.isForensicBody;
            if (!ok) continue;
            float dist = distanceBetweenPoints(carPos, ped->GetPosition());
            if (dist > 12.0f) continue;

            FREEZE_CHAR_POSITION(ped->ref, false);
            ped->flags.showWidget = false;
            bool wasForensic = ped->flags.isForensicBody;
            if (vehicle->trunk)
                vehicle->trunk->AddPedToTrunk(ped->ref);
            if (wasForensic)
                NotifyForensicBodyRemoved();
            had = true;
        }
        if (vehicle->trunk->HasPedsInside())
            had = true;
    }

    Escort::TransportLeave(vehicle, had);
    if (had && isAmbulance)
        BottomMessage::SetMessage(GetTranslatedText("t_patient_on_the_way_to_hospital"), 3500);
}

void Escort::OpenTransportVehicleMenu(Vehicle* vehicle)
{
    if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
        return;

    bool isAmbulance = (vehicle->GetModelId() == 416);
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        isAmbulance ? "Ambulancia" : "Viatura de conducao");

    auto btnLevar = window->AddButton(isAmbulance ? GetTranslatedText("t_take_patient") : GetTranslatedText("t_take_suspect"));
    btnLevar->onClick->Add([window, vehicle]() {
        window->Close();
        Escort::TransportTakeAndLeave(vehicle);
    });

    auto btnClose = window->AddButton("~y~" + GetTranslatedText("close"));
    btnClose->onClick->Add([window]() { window->Close(); });
}

void Escort::TransportLeave(Vehicle* vehicle, bool hadSuspect)
{
    if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
        return;

    int carRef = vehicle->ref;
    vehicle->flags.showWidget = false;

    // Se tinha criminoso/paciente no porta-malas, remove ja (some junto com a saida)
    if (vehicle->trunk && vehicle->trunk->HasPedsInside())
    {
        // Remove peds do trunk antes de ir embora
        // (destruiçao final do veiculo limpa o resto)
        for (auto& kv : Peds::GetPedsMap())
        {
            auto ped = kv.second;
            if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) continue;
            bool ok = ped->flags.isHandcuffed || Criminals::IsCriminal(ped) || ped->flags.hasSurrended
                || ped->flags.isRescuePatient || ped->flags.isForensicBody;
            if (!ok) continue;
            // so peds que estao no trunk deste veiculo
            if (ped->IsInAnyCar()) {
                int pedCar = ped->GetCurrentCar();
                if (pedCar == carRef) {
                    Criminals::RemoveCriminal(ped);
                    ped->QueueDestroy();
                }
            }
        }
    }

    // Descongela e sobe
    for (auto r : vehicle->GetOwners())
    {
        auto p = Peds::GetPed(r);
        if (p && Peds::IsValid(p) && ACTOR_DEFINED(p->ref))
            FREEZE_CHAR_POSITION(p->ref, false);
    }
    // V224: descongela tambem quem desceu e nao e "owner"
    {
        auto it = g_transportCrew.find(carRef);
        if (it != g_transportCrew.end())
            for (auto r : it->second)
                if (r > 0 && ACTOR_DEFINED(r)) FREEZE_CHAR_POSITION(r, false);
    }
    ENABLE_CAR_SIREN(carRef, true);
    vehicle->MakeOwnersEnter();

    CleoFunctions::AddWaitForFunction("transport_cops_in", [carRef]() {
        if (!CAR_DEFINED(carRef)) return true;
        auto veh = Vehicles::GetVehicle(carRef);
        if (!veh) return true;
        return veh->IsAllOwnersInside();
    }, [carRef, hadSuspect]() {
        if (!CAR_DEFINED(carRef)) return;
        auto veh = Vehicles::GetVehicle(carRef);
        if (!veh) return;

        if (hadSuspect)
            BottomMessage::SetMessage(GetTranslatedText("t_suspect_transported"), 3500);

        // V224: policial que desceu e nao entrou de volta (nao era "owner") e posto no banco livre; sem banco, e removido.
        {
            auto it = g_transportCrew.find(carRef);
            if (it != g_transportCrew.end())
            {
                int maxPass = CAR_MAX_PASSENGERS(carRef);
                int seat = 0;
                for (auto r : it->second)
                {
                    if (r <= 0 || !ACTOR_DEFINED(r)) continue;
                    if (IS_CHAR_IN_ANY_CAR(r)) continue;       // ja esta dentro de algum carro
                    FREEZE_CHAR_POSITION(r, false);
                    CLEAR_ACTOR_TASK(r);
                    if (seat < maxPass)
                        WARP_CHAR_INTO_CAR_AS_PASSENGER(r, carRef, seat++);
                    else
                    {
                        auto stray = Peds::GetPed(r);
                        if (stray) stray->QueueDestroy();
                    }
                }
                g_transportCrew.erase(it);
            }
        }

        // Sai com giroflex ligado
        ENABLE_CAR_SIREN(carRef, true);
        SET_CAR_ENGINE_OPERATION(carRef, true);
        for (auto r : veh->GetOwners())
        {
            auto p = Peds::GetPed(r);
            if (p && Peds::IsValid(p) && ACTOR_DEFINED(p->ref))
                FREEZE_CHAR_POSITION(p->ref, false);
        }
        auto driver = Peds::GetPed(veh->GetCurrentDriver());
        if (driver)
            ScriptTask::DriveAwayFast(carRef, 0); // sai rapido e reemite o destino se parar
        veh->flags.isTransportUnit = false;

        // Some a 170m do player (viatura + criminoso/paciente)
        CleoFunctions::AddWaitForFunction("transport_despawn", [carRef]() {
            if (!CAR_DEFINED(carRef)) return true;
            auto veh = Vehicles::GetVehicle(carRef);
            if (!veh) return true;
            float dist = distanceBetweenPoints(veh->GetPosition(), GetPlayerPosition());
            return dist > 170.0f;
        }, [carRef]() {
            if (!CAR_DEFINED(carRef)) return;
            auto veh = Vehicles::GetVehicle(carRef);
            if (!veh) return;

            // 1) Peds no porta-malas (trunk) — muitas vezes nao contam como IsInAnyCar
            if (veh->trunk && veh->trunk->HasPedsInside())
            {
                auto trunkPeds = veh->trunk->GetPedsInTrunk(); // copia
                for (int pedRef : trunkPeds)
                {
                    auto ped = Peds::GetPed(pedRef);
                    if (!ped || !Peds::IsValid(ped)) continue;
                    Criminals::RemoveCriminal(ped);
                    if (ACTOR_DEFINED(ped->ref))
                        ped->QueueDestroy();
                }
                veh->trunk->RemoveAllPeds(true); // silent: sem msg "saiu do porta malas"
            }

            // 2) Qualquer ped ligado a este carro (ocupante / criminoso / paciente)
            for (auto& kv : Peds::GetPedsMap())
            {
                auto ped = kv.second;
                if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) continue;
                bool inThisCar = ped->IsInAnyCar() && ped->GetCurrentCar() == carRef;
                bool ok = ped->flags.isHandcuffed || Criminals::IsCriminal(ped) || ped->flags.hasSurrended
                    || ped->flags.isRescuePatient || ped->flags.isForensicBody;
                if (inThisCar || (ok && distanceBetweenPoints(ped->GetPosition(), veh->GetPosition()) < 8.0f))
                {
                    Criminals::RemoveCriminal(ped);
                    ped->QueueDestroy();
                }
            }

            // 3) Destroi viatura e ocupantes restantes (policiais)
            veh->QueueDestroy(true);
        });
    });
}
