#include "RadioExtrasWindow.h"
#include "TrafficControl.h"
#include "BottomMessage.h"
#include "Callouts.h"
#include "callouts/ArmoredCarRobberyCallout.h"
#include "Criminals.h"
#include "Chase.h"
#include "BackupUnits.h"
#include "Vehicles.h"
#include "Peds.h"
#include "DualPatrol.h"
#include "Partners.h"
#include "AIController.h"
#include "CleoFunctions.h"

#include <unordered_set>

extern bool g_onACallout;
extern bool g_calloutReached;
extern bool g_spawnedCriminals;
extern bool g_kidnapRegionActive;

static void OpenAbortConfirmWindow()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_abort_everyone_2"));

    {
        auto button = window->AddButton(GetTranslatedText("t_abort"));
        button->onClick->Add([window]() {
            // Fecha menu antes de limpar (evita SIGILL)
            WAIT(0, [window]() {
                if (window) window->Close();
            });

            WAIT(50, []() {
                // --- Estado de ocorrencia ---
                g_onACallout = false;
                g_calloutReached = false;
                g_spawnedCriminals = false;
                g_kidnapRegionActive = false;
                g_customCalloutEndMessage.clear();
                g_bankRobberyHeliActive = false;
                g_bankRobberyHeliCarRef = -1;
                g_armoredSecCarRef = -1;
                g_armoredCrimCarRef = -1;

                // Remove blip/marker amarelo da ocorrencia no mapa
                ClearActiveCalloutMarker();

                // --- Criminosos ---
                auto criminals = *Criminals::GetCriminals();
                for (auto criminal : criminals)
                {
                    if (!criminal) continue;
                    Criminals::RemoveCriminal(criminal);
                    AIController::RemoveAIsFromPed(criminal);
                    criminal->HideBlip();
                    criminal->QueueDestroy();
                }

                // --- Chase ---
                Chase::AbortChase();

                // Protegidos: comboio DualPatrol + parceiros
                std::unordered_set<Vehicle*> protectedVehicles;
                for (auto v : DualPatrol::escortVehicles)
                {
                    if (v) protectedVehicles.insert(v);
                }

                std::unordered_set<Ped*> protectedPeds;
                for (auto p : Partners::GetPartners())
                {
                    if (p) protectedPeds.insert(p);
                }

                // --- Reforco / backup ---
                {
                    auto backups = BackupUnits::backupVehicles;
                    for (auto vehicle : backups)
                    {
                        if (!vehicle) continue;
                        if (protectedVehicles.count(vehicle)) continue;

                        AIController::RemoveAIsFromVehicle(vehicle);
                        for (auto owner : vehicle->GetOwners())
                        {
                            auto ped = Peds::GetPed(owner);
                            if (!ped) continue;
                            if (protectedPeds.count(ped)) continue;
                            AIController::RemoveAIsFromPed(ped);
                            ped->QueueDestroy();
                        }
                        vehicle->HideBlip();
                        vehicle->QueueDestroy(false);
                    }
                    BackupUnits::backupVehicles.clear();
                }

                // --- Veiculos de ocorrencia / chase / criminosos (nao comboio) ---
                {
                    auto map = Vehicles::GetVehiclesMap();
                    int playerCar = -1;
                    if (IS_CHAR_IN_ANY_CAR(GetPlayerActor()))
                        playerCar = GetVehiclePedIsUsing(GetPlayerActor());

                    for (auto& kv : map)
                    {
                        Vehicle* vehicle = kv.second;
                        if (!vehicle) continue;
                        if (protectedVehicles.count(vehicle)) continue;
                        if (playerCar > 0 && vehicle->ref == playerCar) continue;

                        // So limpa se tem blip de criminal/ocorrencia, widget, ou sem dono de parceiro
                        bool isCalloutRelated =
                            vehicle->flags.showWidget ||
                            vehicle->flags.showBlip ||
                            Chase::IsVehicleRunningFromCops(vehicle);

                        // Ocupantes criminosos / mortos
                        bool hasCriminalOrDead = false;
                        for (auto pedRef : vehicle->GetCurrentOccupants())
                        {
                            auto ped = Peds::GetPed(pedRef);
                            if (!ped) continue;
                            if (protectedPeds.count(ped)) { hasCriminalOrDead = false; break; }
                            // se for criminal marcado ou morto
                            hasCriminalOrDead = true;
                        }

                        if (!isCalloutRelated && !hasCriminalOrDead)
                            continue;

                        AIController::RemoveAIsFromVehicle(vehicle);
                        for (auto owner : vehicle->GetOwners())
                        {
                            auto ped = Peds::GetPed(owner);
                            if (!ped) continue;
                            if (protectedPeds.count(ped)) continue;
                            AIController::RemoveAIsFromPed(ped);
                            ped->QueueDestroy();
                        }
                        vehicle->HideBlip();
                        vehicle->QueueDestroy(false);
                    }
                }

                // --- Peds mortos / criminosos no chao (exceto parceiros) ---
                {
                    // ja removemos da lista de criminosos; varre peds registrados se houver API
                    // (Peds map)
                }

                Chase::vehiclesInChase.clear();

                // Remove blips restantes de peds/veiculos da ocorrencia (exceto parceiros/comboio)
                {
                    for (auto& kv : Vehicles::GetVehiclesMap())
                    {
                        auto vehicle = kv.second;
                        if (!vehicle) continue;
                        if (protectedVehicles.count(vehicle)) continue;
                        vehicle->HideBlip();
                        vehicle->flags.showWidget = false;
                    }
                    for (auto& kv : Peds::GetPedsMap())
                    {
                        auto ped = kv.second;
                        if (!ped) continue;
                        if (protectedPeds.count(ped)) continue;
                        ped->HideBlip();
                        ped->flags.showWidget = false;
                    }
                }

                // Garante marker limpo de novo (caso algum task tenha recriado)
                ClearActiveCalloutMarker();

                BottomMessage::SetMessage(GetTranslatedText("t_abort_callouts_and_backup_cleared"), 4000);
            });
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_back_2"));
        button->onClick->Add([window]() {
            WAIT(0, [window]() {
                if (window) window->Close();
                RadioExtrasWindow::OpenWindow();
            });
        });
    }
}

void RadioExtrasWindow::OpenWindow()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_extra_options"));

    {
        auto button = window->AddButton(GetTranslatedText("t_stop_or_release_traffic"));
        button->onClick->Add([window]() {
            bool on = !TrafficControl::IsEnabled();
            TrafficControl::SetEnabled(on);
            if (on)
                BottomMessage::SetMessage(GetTranslatedText("t_traffic_stopped"), 2500);
            else
                BottomMessage::SetMessage(GetTranslatedText("t_traffic_normal"), 2500);
            WAIT(0, [window]() {
                if (window) window->Close();
            });
        });
    }

    // V198: Reduzir velocidade (embaixo de "Parar/Liberar transito")
    {
        auto button = window->AddButton(GetTranslatedText("t_reduce_speed"));
        button->onClick->Add([window]() {
            bool on = !TrafficControl::IsSlowEnabled();
            TrafficControl::SetSlowEnabled(on);
            if (on)
                BottomMessage::SetMessage(GetTranslatedText("t_speed_reduced"), 2500);
            else
                BottomMessage::SetMessage(GetTranslatedText("t_speed_normal"), 2500);
            WAIT(0, [window]() {
                if (window) window->Close();
            });
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_abort_everyone"));
        button->onClick->Add([window]() {
            WAIT(0, [window]() {
                if (window) window->Close();
                OpenAbortConfirmWindow();
            });
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_close_2"));
        button->onClick->Add([window]() {
            WAIT(0, [window]() {
                if (window) window->Close();
            });
        });
    }
}
