#include "GpsAutoRoute.h"
#include "TestWindow.h"
#include "BackupUnits.h"
#include "PoliceVehicles.h"

#include "CleoFunctions.h"
#include "ModelLoader.h"
#include "Peds.h"
#include "BottomMessage.h"
#include "TopMessage.h"
#include "Chase.h"
#include "Callouts.h"
#include "Vehicles.h"
#include "Partners.h"
#include "ModData.h"
#include "DispatchPanel.h"
#include "GasolineSystem.h"
#include "FuelAttendant.h"
#include "RadioSounds.h"
#include "SeatbeltSystem.h"
#include "PoliceMod.h"
#include "ExtraFunc1System.h"
#include "TwilightAnimMenu.h"
#include "PartnersWidgetSystem.h"
#include "LightsLockDoorSystem.h"
#include "MotorSystem.h"
#include "BoardComputer.h"
#include "PanelBackgroundSystem.h"
#include "WidgetUIGlobals.h"
#include "PoliceBases.h"
#include "Hospital.h"
#include "DutyStart.h"
#include "MapIcons.h"
#include <functional>
#include <type_traits>

// definido mais abaixo (editores genericos)
template <class W>
static void AddCircleOptions(W* window, int* scaleVar, int* hideVar, std::function<void()> onChange);

void TestWindow::OpenWindow()
{
    static int calloutIndex = 0;
    TestWindow::CleanupReanimatePreview();
    // Garante que o menu mostra o que esta salvo no ini
    modData->LoadSettings();

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, GetTranslatedText("t_police_mod_tests"), "");

    {
        window->AddButton(GetTranslatedText("t_equip"), [window]() {
            window->Close();

            g_onService = true;
            TestEquip();
        });
    }

    window->AddButton(GetTranslatedText("t_duty_start_menu"), [window]() {
        window->Close();
        DutyStart::OpenSettingsMenu();
    });

    // Computador de bordo: so o botao do menu proprio (X/Y/tamanho ficam la dentro)
    {
        window->AddButton(GetTranslatedText("t_board_computer") + " (+)", [window]() {
            window->Close();
            BoardComputer::OpenMenu();
        });
    }

    // Servico: sessao apenas (nao salva)
    {
        static int serviceInt = 0;
        serviceInt = g_onService ? 1 : 0;
        auto item = window->AddIntOptions(GetTranslatedText("t_duty_off_on"), &serviceInt, 0, 1, 1);
        item->onValueChange->Add([]() {
            g_onService = (serviceInt == 1);
            if (g_onService)
                BottomMessage::SetMessage(GetTranslatedText("t_on_duty_callouts_active"), 2500);
            else
            {
                // Fora de servico: desliga radio de viaturas (igual resgate)
                RadioSounds::StopCurrent();
                BottomMessage::SetMessage(GetTranslatedText("t_off_duty_no_callouts"), 2500);
            }
        });
    }

    // Estilo: 0=Padrao 1=Novo 2=Ambos  — IntRange le o valor real (SetOptionIndex do MenuSZK falha)
    {
        auto item = window->AddIntOptions(GetTranslatedText("t_style"), &CALLOUT_UI_STYLE, 0, 2, 1);
        item->onValueChange->Add([]() {
            if (CALLOUT_UI_STYLE < 0) CALLOUT_UI_STYLE = 0;
            if (CALLOUT_UI_STYLE > 2) CALLOUT_UI_STYLE = 2;
            modData->SaveSettings();
            const std::string names[] = { GetTranslatedText("t_default"), GetTranslatedText("t_style_new_callout"), GetTranslatedText("t_style_both") };
            BottomMessage::SetMessage(std::string(GetTranslatedText("t_style_label")) + names[CALLOUT_UI_STYLE], 2000);
        });
    }

    // Estilo consulta (revista/RG/CNH/veiculo/bafometro)
    {
        auto item = window->AddIntOptions(GetTranslatedText("t_query_style"), &FRISK_UI_STYLE, 0, 2, 1);
        item->onValueChange->Add([]() {
            if (FRISK_UI_STYLE < 0) FRISK_UI_STYLE = 0;
            if (FRISK_UI_STYLE > 2) FRISK_UI_STYLE = 2;
            modData->SaveSettings();
            const std::string names[] = { GetTranslatedText("t_style_default_menu"), GetTranslatedText("t_style_new_panel"), GetTranslatedText("t_style_both") };
            BottomMessage::SetMessage(std::string(GetTranslatedText("t_query_label")) + names[FRISK_UI_STYLE], 2000);
        });
    }

    // Max de pop-ups simultaneos (1..5)
    {
        auto item = window->AddIntOptions("Max pop-ups", &FRISK_UI_MAX_POPUPS, 1, 5, 1);
        item->onValueChange->Add([]() {
            if (FRISK_UI_MAX_POPUPS < 1) FRISK_UI_MAX_POPUPS = 1;
            if (FRISK_UI_MAX_POPUPS > 5) FRISK_UI_MAX_POPUPS = 5;
            modData->SaveSettings();
            BottomMessage::SetMessage(GetTranslatedText("t_max_popups") + std::to_string(FRISK_UI_MAX_POPUPS), 2000);
        });
    }

    // Espaco entre pop-ups (0..50)
    {
        auto item = window->AddIntOptions(GetTranslatedText("t_popup_spacing_option"), &FRISK_UI_POPUP_GAP, 0, 50, 1);
        item->onValueChange->Add([]() {
            if (FRISK_UI_POPUP_GAP < 0) FRISK_UI_POPUP_GAP = 0;
            if (FRISK_UI_POPUP_GAP > 50) FRISK_UI_POPUP_GAP = 50;
            modData->SaveSettings();
            BottomMessage::SetMessage(GetTranslatedText("t_popup_spacing") + std::to_string(FRISK_UI_POPUP_GAP), 2000);
        });
    }

    // Tempo dos pop-ups (s)
    {
        static int popupDurationSec = 8;
        popupDurationSec = FRISK_UI_DURATION_MS / 1000;
        if (popupDurationSec < 3) popupDurationSec = 3;
        if (popupDurationSec > 60) popupDurationSec = 60;
        auto item = window->AddIntOptions(GetTranslatedText("t_popup_time_seconds"), &popupDurationSec, 3, 60, 1);
        item->onValueChange->Add([]() {
            FRISK_UI_DURATION_MS = popupDurationSec * 1000;
            modData->SaveSettings();
            BottomMessage::SetMessage(GetTranslatedText("t_popup_time") + std::to_string(popupDurationSec) + "s", 2000);
        });
    }



    // Tempo do aviso em segundos (mostra segundos, salva ms)
    {
        static int durationSec = 12;
        durationSec = CALLOUT_UI_DURATION_MS / 1000;
        if (durationSec < 3) durationSec = 3;
        if (durationSec > 60) durationSec = 60;
        auto item = window->AddIntOptions(GetTranslatedText("t_notice_time_seconds"), &durationSec, 3, 60, 1);
        item->onValueChange->Add([]() {
            CALLOUT_UI_DURATION_MS = durationSec * 1000;
            modData->SaveSettings();
            BottomMessage::SetMessage(GetTranslatedText("t_notice_time") + std::to_string(durationSec) + "s", 2000);
        });
    }

    // Pos X — MenuSZK IntRange ignora addBy (sempre +1), forca passo 10 no callback
    {
        static int lastPosX = 0;
        lastPosX = CALLOUT_UI_POS_X;
        auto item = window->AddIntOptions(GetTranslatedText("t_callout_pos_x"), &CALLOUT_UI_POS_X, -50000, 50000, 10);
        item->onValueChange->Add([]() {
            int cur = CALLOUT_UI_POS_X;
            if (cur == lastPosX + 1)
                CALLOUT_UI_POS_X = lastPosX + 10;
            else if (cur == lastPosX - 1)
                CALLOUT_UI_POS_X = lastPosX - 10;
            if (CALLOUT_UI_POS_X > 50000) CALLOUT_UI_POS_X = 50000;
            if (CALLOUT_UI_POS_X < -50000) CALLOUT_UI_POS_X = -50000;
            // alinha em multiplo de 10
            CALLOUT_UI_POS_X = (CALLOUT_UI_POS_X / 10) * 10;
            lastPosX = CALLOUT_UI_POS_X;
            modData->SaveSettings();
            DispatchPanel::ApplyLayout();
        });
    }

    // Pos Z — mesmo passo 10 (usa POS_Y no codigo)
    {
        static int lastPosZ = 0;
        lastPosZ = CALLOUT_UI_POS_Y;
        auto item = window->AddIntOptions(GetTranslatedText("t_callout_pos_z"), &CALLOUT_UI_POS_Y, -50000, 50000, 10);
        item->onValueChange->Add([]() {
            int cur = CALLOUT_UI_POS_Y;
            if (cur == lastPosZ + 1)
                CALLOUT_UI_POS_Y = lastPosZ + 10;
            else if (cur == lastPosZ - 1)
                CALLOUT_UI_POS_Y = lastPosZ - 10;
            if (CALLOUT_UI_POS_Y > 50000) CALLOUT_UI_POS_Y = 50000;
            if (CALLOUT_UI_POS_Y < -50000) CALLOUT_UI_POS_Y = -50000;
            CALLOUT_UI_POS_Y = (CALLOUT_UI_POS_Y / 10) * 10;
            lastPosZ = CALLOUT_UI_POS_Y;
            modData->SaveSettings();
            DispatchPanel::ApplyLayout();
        });
    }

    // Tamanho
    {
        auto item = window->AddIntOptions(GetTranslatedText("t_callout_size"), &CALLOUT_UI_SIZE, 0, 100, 5);
        item->onValueChange->Add([]() {
            modData->SaveSettings();
            DispatchPanel::ApplyLayout();
        });
    }

    // Animacao: 0=Off 1=Cima 2=Baixo 3=Esq 4=Dir 5=Fade
    {
        auto item = window->AddIntOptions(GetTranslatedText("t_animation"), &CALLOUT_UI_ANIM, 0, 5, 1);
        item->onValueChange->Add([]() {
            if (CALLOUT_UI_ANIM < 0) CALLOUT_UI_ANIM = 0;
            if (CALLOUT_UI_ANIM > 5) CALLOUT_UI_ANIM = 5;
            modData->SaveSettings();
            const std::string names[] = { GetTranslatedText("t_anim_off"), GetTranslatedText("t_anim_from_top"), GetTranslatedText("t_anim_from_bottom"), GetTranslatedText("t_anim_from_left"), GetTranslatedText("t_anim_from_right"), GetTranslatedText("t_anim_fade") };
            BottomMessage::SetMessage(std::string(GetTranslatedText("t_animation_label")) + names[CALLOUT_UI_ANIM], 2000);
        });
    }

    // Tempo da animacao — MenuSZK IntRange ignora addBy (sempre +1), forca passo 50 no callback
    {
        static int lastAnimMs = 0;
        lastAnimMs = CALLOUT_UI_ANIM_MS;
        auto item = window->AddIntOptions(GetTranslatedText("t_animation_time_ms"), &CALLOUT_UI_ANIM_MS, 100, 1500, 50);
        item->onValueChange->Add([]() {
            int cur = CALLOUT_UI_ANIM_MS;
            if (cur == lastAnimMs + 1)
                CALLOUT_UI_ANIM_MS = lastAnimMs + 50;
            else if (cur == lastAnimMs - 1)
                CALLOUT_UI_ANIM_MS = lastAnimMs - 50;
            if (CALLOUT_UI_ANIM_MS > 1500) CALLOUT_UI_ANIM_MS = 1500;
            if (CALLOUT_UI_ANIM_MS < 100) CALLOUT_UI_ANIM_MS = 100;
            // alinha em multiplo de 50
            CALLOUT_UI_ANIM_MS = (CALLOUT_UI_ANIM_MS / 50) * 50;
            if (CALLOUT_UI_ANIM_MS < 100) CALLOUT_UI_ANIM_MS = 100;
            lastAnimMs = CALLOUT_UI_ANIM_MS;
            modData->SaveSettings();
            BottomMessage::SetMessage(GetTranslatedText("t_anim_time") + std::to_string(CALLOUT_UI_ANIM_MS) + "ms", 2000);
        });
    }

    // Badge codigo: 0=911 1=190 2=192 3=193 4=197 5=153
    {
        auto item = window->AddIntOptions(GetTranslatedText("t_badge_code"), &CALLOUT_UI_BADGE_CODE, 0, CALLOUT_UI_BADGE_CODE_COUNT - 1, 1);
        item->onValueChange->Add([]() {
            if (CALLOUT_UI_BADGE_CODE < 0) CALLOUT_UI_BADGE_CODE = 0;
            if (CALLOUT_UI_BADGE_CODE >= CALLOUT_UI_BADGE_CODE_COUNT) CALLOUT_UI_BADGE_CODE = CALLOUT_UI_BADGE_CODE_COUNT - 1;
            modData->SaveSettings();
            DispatchPanel::ApplyLayout();
            BottomMessage::SetMessage(std::string(GetTranslatedText("t_badge_label")) + GetCalloutBadgeText(), 2000);
        });
    }

    {
        auto item = window->AddIntOptions(GetTranslatedText("t_callout_id_label"), &calloutIndex, 0, CalloutRegistry::m_callouts.size() - 1, 1);
    }

    {
        window->AddButton(GetTranslatedText("callout_spawn"), [window]() {
            window->Close();

            auto callouts = CalloutRegistry::m_callouts;
            auto ptr = callouts[calloutIndex];;

            Callouts::BroadcastCallout(ptr);
        });
    }

    {
        window->AddButton(GetTranslatedText("t_freeze_criminals"), [window]() {
            window->Close();

            auto vehicles = Chase::vehiclesInChase;

            for(auto vehicle : vehicles)
            {
                if (!Vehicles::IsValid(vehicle)) continue;
                SET_CAR_MAX_SPEED(vehicle->ref, 0);
            }

            BottomMessage::SetMessage(GetTranslatedText("t_velocity_limited_to_0"), 2000);
        });
    }

    {
        window->AddButton(GetTranslatedText("t_spawn_dangerous_ped"), [window]() {
            window->Close();
            
            BottomMessage::SetMessage(GetTranslatedText("t_spawning_pedestrian_that_reacts"), 3000);

            ModelLoader::AddModelToLoad(80);
            ModelLoader::LoadAll([]() {

                auto playerPosition = GetPlayerPosition();
                auto pedPath = STORE_PED_PATH_COORDS_CLOSEST_TO(playerPosition.x, playerPosition.y, playerPosition.z);

                auto pedRef = CREATE_ACTOR_PEDTYPE(PedType::CivMale, 80, pedPath.x, pedPath.y, pedPath.z);
                auto ped = Peds::RegisterPed(pedRef);
                ped->flags.willSurrender = false;

                ped->ShowBlip(CRGBA(0, 255, 255));
            });
        });
    }

    {
        window->AddButton(GetTranslatedText("t_accept_callout"), [window]() {
            window->Close();
            
            Callouts::AcceptCallout();
        });
    }

    {
        window->AddButton(GetTranslatedText("t_partner"), [window]() {
            window->Close();
            
            Partners::CreateSpawnPartnerMenu();
        });
    }

    {
        window->AddButton(GetTranslatedText("t_create_chase_car"), [window]() {
            window->Close();
            
            ModelLoader::AddModelToLoad(404);
            ModelLoader::AddModelToLoad(15);
            ModelLoader::LoadAll([]() {

                auto playerPosition = GetPlayerPosition();
                auto spawnPosition = GET_CLOSEST_CAR_NODE(playerPosition.x, playerPosition.y, playerPosition.z);

                auto carRef = CREATE_CAR_AT(404, spawnPosition.x, spawnPosition.y, spawnPosition.z);
                auto car = Vehicles::RegisterVehicle(carRef);

                auto driverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(carRef, PedType::Special, 15);
                auto driver = Peds::RegisterPed(driverRef);

                auto passengerRef = CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT(carRef, PedType::Special, 15, 0);
                auto passenger = Peds::RegisterPed(passengerRef);

                car->originalDoc.isStolen = true;
                car->TryInitializePedsInside();
                car->ShowBlip(CRGBA(0, 255, 255));

                driver->flags.willSurrender = false;
                passenger->flags.willSurrender = false;
            });
        });
    }

    {
        window->AddButton(GetTranslatedText("t_gas"), [window]() {
            window->Close();
            GasolineSystem::OpenTestMenu();
        });

        window->AddButton(GetTranslatedText("t_credits"), [window]() {
            window->Close();
            GasolineSystem::OpenCreditosMenu();
        });

        window->AddButton(GetTranslatedText("t_refuel"), [window]() {
            window->Close();
            FuelAttendant::OpenFuelTestMenu();   // V233: submenu (abastecer + configurar NPC abastecer)
        });
    }

    {
    }

    // Distancia da viatura de conduzir: Padrao (nao altera nada) / 3 / 5 / 7 / 10 metros do individuo
    {
        auto opt = window->AddOptions(GetTranslatedText("t_transport_car_distance"));
        opt->AddOption(0, GetTranslatedText("t_default"));
        opt->AddOption(3, "3 m");
        opt->AddOption(5, "5 m");
        opt->AddOption(7, "7 m");
        opt->AddOption(10, "10 m");
        int idx = 0;
        if (TRANSPORT_STOP_DISTANCE == 3) idx = 1;
        else if (TRANSPORT_STOP_DISTANCE == 5) idx = 2;
        else if (TRANSPORT_STOP_DISTANCE == 7) idx = 3;
        else if (TRANSPORT_STOP_DISTANCE == 10) idx = 4;
        opt->SetOptionIndex(idx);
        opt->onValueChange->Add([opt]() {
            TRANSPORT_STOP_DISTANCE = opt->GetCurrentOptionValue();
            modData->SaveSettings();
        });
    }

    {
        static int autoBackup = 1;
        autoBackup = AUTO_BACKUP_ENABLED;
        auto opt = window->AddOptions(GetTranslatedText("t_auto_backup"));
        opt->AddOption(0, "Off");
        opt->AddOption(1, "On");
        opt->SetOptionIndex(AUTO_BACKUP_ENABLED != 0 ? 1 : 0);
        opt->onValueChange->Add([opt]() {
            AUTO_BACKUP_ENABLED = opt->GetCurrentOptionValue();
            if (AUTO_BACKUP_ENABLED != 0) AUTO_BACKUP_ENABLED = 1;
            modData->SaveSettings();
            if (AUTO_BACKUP_ENABLED)
                BottomMessage::SetMessage(GetTranslatedText("t_auto_backup_on"), 2000);
            else
                BottomMessage::SetMessage(GetTranslatedText("t_auto_backup_off"), 2000);
        });
    }

    {
        
    {
        auto opt = window->AddOptions(GetTranslatedText("t_mute_voice_check_vehicle"));
        opt->AddOption(0, "Off");
        opt->AddOption(1, "On");
        opt->SetOptionIndex(SILENCE_VEHICLE_CHECK_VOICE != 0 ? 1 : 0);
        opt->onValueChange->Add([opt]() {
            SILENCE_VEHICLE_CHECK_VOICE = opt->GetCurrentOptionValue();
            if (SILENCE_VEHICLE_CHECK_VOICE != 0) SILENCE_VEHICLE_CHECK_VOICE = 1;
            modData->SaveSettings();
        });
    }


        {
            auto opt = window->AddOptions(GetTranslatedText("t_gps_auto_callout"));
            opt->AddOption(0, "Off");
            opt->AddOption(1, "On");
            opt->AddOption(2, "On 2");
            opt->SetOptionIndex(GPS_AUTO_ROUTE_ENABLED == 2 ? 2 : (GPS_AUTO_ROUTE_ENABLED != 0 ? 1 : 0));
            opt->onValueChange->Add([opt]() {
                int v = opt->GetCurrentOptionValue();
                GPS_AUTO_ROUTE_ENABLED = (v == 2) ? 2 : (v != 0 ? 1 : 0);
                modData->SaveSettings();
                if (GPS_AUTO_ROUTE_ENABLED == 2)
                {
                    GpsAutoRoute::Clear();
                    BottomMessage::SetMessage(GetTranslatedText("t_gps_auto_on2"), 2000);
                }
                else if (GPS_AUTO_ROUTE_ENABLED)
                {
                    GpsAutoRoute::Clear();
                    BottomMessage::SetMessage(GetTranslatedText("t_gps_auto_on"), 2000);
                }
                else
                {
                    GpsAutoRoute::Clear();
                    BottomMessage::SetMessage(GetTranslatedText("t_gps_auto_off"), 2000);
                }
            });
        }

        {
            auto opt = window->AddOptions(GetTranslatedText("t_msg_ran_stopped"));
            opt->AddOption(0, "Off");
            opt->AddOption(1, "On");
            opt->SetOptionIndex(SHOW_RUN_STOP_MESSAGES != 0 ? 1 : 0);
            opt->onValueChange->Add([opt]() {
                SHOW_RUN_STOP_MESSAGES = opt->GetCurrentOptionValue() != 0 ? 1 : 0;
                modData->SaveSettings();
            });
        }

        {
            // V98: liga/desliga TODAS as mensagens na tela (padrao On = mostrando)
            auto opt = window->AddOptions(GetTranslatedText("t_screen_messages"));
            opt->AddOption(0, "Off");
            opt->AddOption(1, "On");
            opt->SetOptionIndex(SHOW_SCREEN_MESSAGES != 0 ? 1 : 0);
            opt->onValueChange->Add([opt]() {
                SHOW_SCREEN_MESSAGES = opt->GetCurrentOptionValue() != 0 ? 1 : 0;
                if (!SHOW_SCREEN_MESSAGES) { BottomMessage::ClearMessages(); TopMessage::ClearMessage(); }
                modData->SaveSettings();
            });
        }

        window->AddButton(GetTranslatedText("t_reanimate_position"), [window]() {
            window->Close();
            TestWindow::OpenReanimatePosMenu();
        });

        window->AddButton(GetTranslatedText("t_set_police_station"), [window]() {
            window->Close();
            TestWindow::OpenDelegaciaListMenu();
        });

        window->AddButton(GetTranslatedText("t_set_hospital"), [window]() {
            window->Close();
            TestWindow::OpenHospitalListMenu();
        });

        window->AddButton(GetTranslatedText("t_set_gas_station"), [window]() {
            window->Close();
            TestWindow::OpenGasStationListMenu();
        });

        {
            static int stationBlip3d = 1;
            stationBlip3d = SHOW_BLIP_3D_STATION != 0 ? 1 : 0;
            auto item = window->AddIntOptions(GetTranslatedText("t_show_police_station_3d_blip"), &stationBlip3d, 0, 1, 1);
            item->onValueChange->Add([]() {
                SHOW_BLIP_3D_STATION = (stationBlip3d == 1) ? 1 : 0;
                modData->SaveSettings();
            });
        }

        window->AddButton(GetTranslatedText("t_auxiliary_functions"), [window]() {
            window->Close();
            TestWindow::OpenAuxFunctionsMenu();
        });

        window->AddButton(GetTranslatedText("t_location_settings") + " (+)", [window]() {
            window->Close();
            TestWindow::OpenQTHConfigMenu();
        });

        {
            auto heliMsg = window->AddOptions(GetTranslatedText("t_heli_messages"));
            heliMsg->AddOption(0, GetTranslatedText("t_off"));
            heliMsg->AddOption(1, GetTranslatedText("t_on"));
            heliMsg->SetOptionIndex(HELI_MESSAGES_ENABLED != 0 ? 1 : 0);
            heliMsg->onValueChange->Add([heliMsg]() {
                HELI_MESSAGES_ENABLED = heliMsg->GetCurrentOptionValue() == 1 ? 1 : 0;
                modData->SaveSettings();
            });
        }

        window->AddButton(GetTranslatedText("t_widgets"), [window]() {
            window->Close();
            TestWindow::OpenWidgetsMenu();
        });


    // Guincho: sirene ligada (padrao) ou so luz/giroflex
    {
        static int towSirenInt = 1;
        towSirenInt = TOW_TRUCK_SIREN ? 1 : 0;
        auto item = window->AddIntOptions(GetTranslatedText("t_tow_siren_option"), &towSirenInt, 0, 1, 1);
        item->onValueChange->Add([]() {
            TOW_TRUCK_SIREN = (towSirenInt == 1);
            modData->SaveSettings();
            BottomMessage::SetMessage(TOW_TRUCK_SIREN
                ? "~w~Guincho: ~g~sirene + giroflex"
                : "~w~Guincho: ~y~so luz (sirene mutada)", 2500);
        });
    }

        // Teste: Parceiros (widget + extras "parceiro sair da viatura")
        window->AddButton(GetTranslatedText("t_test_partners"), [window]() {
            window->Close();
            PartnersWidgetSystem::OpenTestPartnersMenu();
        });
    }
{
        window->AddButton("~r~" + GetTranslatedText("close"), [window]() {
            modData->SaveSettings();
            window->Close();
        });
    }

    {
        window->AddButton(GetTranslatedText("t_window_start_position"), [window]()
        {
            static int posX = 480;
            static int posY = 680;
            posX = (int)g_defaultMenuPosition.x;
            posY = (int)g_defaultMenuPosition.y;
            auto w = menuSZK->CreateWindow((float)posX, (float)posY, 700, GetTranslatedText("t_windows_position"), "");
            if (!w) return;
            auto info1 = w->AddItem(GetTranslatedText("t_windows_position_help"));
            (void)info1;
            auto rx = w->AddIntOptions(GetTranslatedText("t_position_x"), &posX, 0, 1200, 10);
            if (rx) {
                rx->onValueChange->Add([]() {
                    g_defaultMenuPosition.x = (float)posX;
                });
            }
            auto ry = w->AddIntOptions(GetTranslatedText("t_position_y"), &posY, 0, 1200, 10);
            if (ry) {
                ry->onValueChange->Add([]() {
                    g_defaultMenuPosition.y = (float)posY;
                });
            }
            static int posScale = 100;
            posScale = (int)g_defaultMenuScale;
            auto rw = w->AddIntOptions(GetTranslatedText("t_window_size_percent"), &posScale, 50, 150, 10);
            if (rw) {
                rw->onValueChange->Add([]() {
                    g_defaultMenuScale = (float)posScale;
                    ApplyDefaultMenuScale();
                });
            }
            w->AddButton(GetTranslatedText("t_save_to_settings"), [w]() {
                g_defaultMenuPosition.x = (float)posX;
                g_defaultMenuPosition.y = (float)posY;
                g_defaultMenuScale = (float)posScale;
                ApplyDefaultMenuScale();
                if (modData) modData->SaveSettings();
                if (w) w->Close();
            });
            w->AddButton(GetTranslatedText("t_close_red"), [w]() { if (w) w->Close(); });
        });
    }

}


// ----------------------------------------------------------------------
// V223: Configurar "mandar QTH" — unidades escolhidas saem primeiro no reforco
// ----------------------------------------------------------------------
void TestWindow::OpenQTHConfigMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        GetTranslatedText("t_location_settings"), "");

    auto opt = window->AddOptions(GetTranslatedText("t_location_priority"));
    opt->AddOption(0, GetTranslatedText("t_off"));
    opt->AddOption(1, GetTranslatedText("t_on"));
    opt->SetOptionIndex(QTH_PRIORITY_ENABLED != 0 ? 1 : 0);
    opt->onValueChange->Add([opt]() {
        QTH_PRIORITY_ENABLED = opt->GetCurrentOptionValue() == 1 ? 1 : 0;
        modData->SaveSettings();
        BottomMessage::SetMessage(GetTranslatedText(QTH_PRIORITY_ENABLED ? "t_location_priority_on" : "t_location_priority_off"), 2000);
    });

    window->AddButton(GetTranslatedText("t_location_choose_vehicles") + " (+)", [window]() {
        window->Close();
        TestWindow::OpenQTHUnitCategoryMenu();
    });

    window->AddButton("~y~" + GetTranslatedText("t_back"), [window]() {
        window->Close();
        TestWindow::OpenWindow();
    });
}

void TestWindow::OpenQTHUnitCategoryMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        GetTranslatedText("t_location_choose_vehicles"), "");

    window->AddButton(GetTranslatedText("t_backup_police_cars"), [window]() {
        window->Close();
        TestWindow::OpenQTHUnitList(false);
    });

    window->AddButton(GetTranslatedText("t_backup_air_units"), [window]() {
        window->Close();
        TestWindow::OpenQTHUnitList(true);
    });

    window->AddButton("~y~" + GetTranslatedText("t_back"), [window]() {
        window->Close();
        TestWindow::OpenQTHConfigMenu();
    });
}

void TestWindow::OpenQTHUnitList(bool aerial)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText(aerial ? "t_backup_air_units" : "t_backup_police_cars"), "");

    auto& units = aerial ? PoliceVehicles::helicopters : PoliceVehicles::vehicles;
    for (auto& unit : units)
    {
        PoliceVehicleData unitCopy = unit;
        auto opt = window->AddOptions(unit.name);
        opt->AddOption(0, GetTranslatedText("t_off"));
        opt->AddOption(1, GetTranslatedText("t_on"));
        opt->SetOptionIndex(BackupUnits::IsQTHPriorityUnit(unitCopy) ? 1 : 0);
        opt->onValueChange->Add([opt, unitCopy]() {
            BackupUnits::SetQTHPriorityUnit(unitCopy, opt->GetCurrentOptionValue() == 1);
        });
    }

    window->AddButton("~y~" + GetTranslatedText("t_back"), [window]() {
        window->Close();
        TestWindow::OpenQTHUnitCategoryMenu();
    });
}

void TestWindow::OpenAuxFunctionsMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_auxiliary_functions"), "");

    {
        auto opt = window->AddOptions(GetTranslatedText("t_tip_police_car_chases"));
        opt->AddOption(0, "Off");
        opt->AddOption(1, "On");
        opt->SetOptionIndex(AUX_CHASE_JOIN != 0 ? 1 : 0);
        opt->onValueChange->Add([opt]() {
            AUX_CHASE_JOIN = opt->GetCurrentOptionValue() != 0 ? 1 : 0;
            modData->SaveSettings();
        });
    }

    window->AddButton(GetTranslatedText("t_back"), [window]() {
        window->Close();
        TestWindow::OpenWindow();
    });
}

void TestWindow::OpenWidgetsMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, GetTranslatedText("t_widgets"), "");

    window->AddButton(GetTranslatedText("t_duty_start_move_vest"), [window]() {
        window->Close();
        DutyStart::OpenVestConfigMenu();
    });

    {
        window->AddButton(GetTranslatedText("t_widget_pullover"), [window]() {
            window->Close();
            TestWindow::OpenWidgetConfigMenu(0);
        });
    }
    {
        window->AddButton(GetTranslatedText("t_widget_radio"), [window]() {
            window->Close();
            TestWindow::OpenWidgetConfigMenu(1);
        });
    }
    {
        window->AddButton(GetTranslatedText("t_widget_extraf1"), [window]() {
            window->Close();
            ExtraFunc1System::OpenConfigMenu();
        });

        {
            window->AddButton(GetTranslatedText("t_partners"), [window]() {
                window->Close();
                PartnersWidgetSystem::OpenConfigMenu();
            });
        }
    }
    {
        window->AddButton(GetTranslatedText("t_widget_lights"), [window]() {
            window->Close();
            LightsLockDoorSystem::OpenLightsMenu();
        });
    }
    {
        window->AddButton(GetTranslatedText("t_widget_lockdoor"), [window]() {
            window->Close();
            LightsLockDoorSystem::OpenLockDoorMenu();
        });
    }
    {
        window->AddButton(GetTranslatedText("t_widget_motor"), [window]() {
            window->Close();
            MotorSystem::OpenMenu();
        });
    }
    {
        window->AddButton(GetTranslatedText("t_widget_panel_bg"), [window]() {
            window->Close();
            PanelBackgroundSystem::OpenConfigMenu();
        });
    }
    {
        window->AddButton(GetTranslatedText("t_widget_group_move"), [window]() {
            window->Close();
            TestWindow::OpenGroupMoveSelectMenu();
        });
    }
{
        window->AddButton(GetTranslatedText("t_seatbelt_title"), [window]() {
            window->Close();
            SeatbeltSystem::OpenSeatbeltMenu();
        });
    }
    {
        window->AddButton("~y~" + GetTranslatedText("close"), [window]() {
            window->Close();
            TestWindow::OpenWindow();
        });
    }
}

// which: 0 = mao, 1 = radio
void TestWindow::OpenWidgetConfigMenu(int which)
{
    if (modData) modData->LoadSettings();

    const char* titleKey = (which == 0) ? "t_widget_pullover" : "t_widget_radio";
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, GetTranslatedText(titleKey), "");

    auto stepApply = [](int* value, int* last) {
        int step = WIDGET_MENU_STEP;
        if (step != 1 && step != 5 && step != 10 && step != 20 && step != 50) step = 1;
        int cur = *value;
        if (cur == *last + 1) *value = *last + step;
        else if (cur == *last - 1) *value = *last - step;
        *last = *value;
    };

    static int x, y, sz, lx, ly, lsz;
    if (which == 0)
    {
        x = (int)WIDGET_PULLOVER_X; y = (int)WIDGET_PULLOVER_Y; sz = (int)WIDGET_PULLOVER_SIZE;
    }
    else
    {
        x = (int)WIDGET_RADIO_X; y = (int)WIDGET_RADIO_Y; sz = (int)WIDGET_RADIO_SIZE;
    }
    lx = x; ly = y; lsz = sz;

    auto ix = window->AddIntOptions("X", &x, -2000, 4000, 1);
    ix->onValueChange->Add([stepApply, which]() {
        stepApply(&x, &lx);
        if (which == 0) WIDGET_PULLOVER_X = (float)x;
        else WIDGET_RADIO_X = (float)x;
        PoliceMod::RecreateWidgets();
    });
    auto iy = window->AddIntOptions("Y", &y, -2000, 4000, 1);
    iy->onValueChange->Add([stepApply, which]() {
        stepApply(&y, &ly);
        if (which == 0) WIDGET_PULLOVER_Y = (float)y;
        else WIDGET_RADIO_Y = (float)y;
        PoliceMod::RecreateWidgets();
    });
    auto isz = window->AddIntOptions(GetTranslatedText("t_seatbelt_widget_size"), &sz, 40, 400, 1);
    isz->onValueChange->Add([stepApply, which]() {
        stepApply(&sz, &lsz);
        if (sz < 40) sz = 40;
        if (sz > 400) sz = 400;
        if (which == 0) WIDGET_PULLOVER_SIZE = (float)sz;
        else WIDGET_RADIO_SIZE = (float)sz;
        PoliceMod::RecreateWidgets();
    });

    {
        static int stepIdx = 0;
        int vals[5] = {1, 5, 10, 20, 50};
        stepIdx = 0;
        for (int i = 0; i < 5; i++) if (vals[i] == WIDGET_MENU_STEP) stepIdx = i;
        auto opt = window->AddOptions(GetTranslatedText("t_seatbelt_step"));
        opt->AddOption(0, "1");
        opt->AddOption(1, "5");
        opt->AddOption(2, "10");
        opt->AddOption(3, "20");
        opt->AddOption(4, "50");
        opt->SetOptionIndex(stepIdx);
        opt->onValueChange->Add([opt]() {
            int v = opt->GetCurrentOptionValue();
            int vals2[5] = {1, 5, 10, 20, 50};
            if (v >= 0 && v < 5) WIDGET_MENU_STEP = vals2[v];
        });
    }

    {
        window->AddButton("~y~" + GetTranslatedText("close"), [window]() {
            if (modData) modData->SaveSettings();
            PoliceMod::RecreateWidgets();
            window->Close();
            TestWindow::OpenWidgetsMenu();
        });
    }
}

void TestWindow::TestEquip()
{
    g_onService = true;

    SET_MAX_WANTED_LEVEL_TO(0);
    SET_PLAYER_WANTED_LEVEL(0, 0);
    
    int playerActor = GET_PLAYER_ACTOR(0);
    
    if(!PedHasWeaponId(playerActor, 10))
    {
        GIVE_ACTOR_WEAPON(playerActor, 10, 1);
    }
    
    ModelLoader::AddModelToLoad(356);
    ModelLoader::AddModelToLoad(346);
    ModelLoader::AddModelToLoad(280);
    ModelLoader::LoadAll([playerActor]() {
        GIVE_ACTOR_WEAPON(playerActor, 31, 800);
        GIVE_ACTOR_WEAPON(playerActor, 22, 200);
        CHANGE_PLAYER_MODEL_TO(0, 280);
    });

    BottomMessage::SetMessage(GetTranslatedText("t_mod_started"), 3000);

    if(g_enableDeepLog)
    {
        BottomMessage::SetMessage(GetTranslatedText("t_mod_started_deep_log_enabled"), 3000);
    }
}
void TestWindow::OpenGroupMoveSelectMenu()
{
    static bool selLights = true, selLock = true, selMotor = true, selSeat = true, selBg = true;
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        GetTranslatedText("t_widget_group_move"), "");

    auto addToggle = [window](const char* key, bool* flag) {
        auto opt = window->AddOptions(GetTranslatedText(key));
        opt->AddOption(0, GetTranslatedText("t_off"));
        opt->AddOption(1, GetTranslatedText("t_on"));
        opt->SetOptionIndex(*flag ? 1 : 0);
        opt->onValueChange->Add([opt, flag]() { *flag = opt->GetCurrentOptionValue() == 1; });
    };
    addToggle("t_widget_lights", &selLights);
    addToggle("t_widget_lockdoor", &selLock);
    addToggle("t_widget_motor", &selMotor);
    addToggle("t_seatbelt_title", &selSeat);
    addToggle("t_widget_panel_bg", &selBg);

    window->AddButton(GetTranslatedText("t_widget_group_move_go"), [window]() {
        window->Close();
        TestWindow::OpenGroupMoveEditMenu(selLights, selLock, selMotor, selSeat, selBg);
    });
    window->AddButton("~y~" + GetTranslatedText("t_back"), [window]() { window->Close(); TestWindow::OpenWidgetsMenu(); });
}

void TestWindow::OpenGroupMoveEditMenu(bool lights, bool lock, bool motor, bool seat, bool bg)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        GetTranslatedText("t_widget_group_move"), "");

    // baselines
    static float baseLX=0, baseLY=0, baseKX=0, baseKY=0, baseMX=0, baseMY=0, baseSX=0, baseSY=0, baseBX=0, baseBY=0;
    static float baseLSz=150, baseKSz=150, baseMSz=150, baseSSz=150, baseBSz=200;
    if (lights) LightsLockDoorSystem::GroupGetLightsPos(baseLX, baseLY);
    if (lock) LightsLockDoorSystem::GroupGetLockPos(baseKX, baseKY);
    if (motor) MotorSystem::GroupGetPos(baseMX, baseMY);
    if (seat) SeatbeltSystem::GroupGetPos(baseSX, baseSY);
    if (bg) PanelBackgroundSystem::GroupGetPos(baseBX, baseBY);

    static int ox=0, oy=0, osz=0;
    static int lox=0, loy=0, losz=0;
    ox=0; oy=0; osz=0; lox=0; loy=0; losz=0;

    auto apply = [lights, lock, motor, seat, bg]() {
        if (lights) {
            LightsLockDoorSystem::GroupSetLightsPos(baseLX + (float)ox, baseLY + (float)oy);
            if (osz != 0) LightsLockDoorSystem::GroupSetLightsSize(baseLSz + (float)osz);
        }
        if (lock) {
            LightsLockDoorSystem::GroupSetLockPos(baseKX + (float)ox, baseKY + (float)oy);
            if (osz != 0) LightsLockDoorSystem::GroupSetLockSize(baseKSz + (float)osz);
        }
        if (motor) {
            MotorSystem::GroupSetPos(baseMX + (float)ox, baseMY + (float)oy);
            if (osz != 0) MotorSystem::GroupSetSize(baseMSz + (float)osz);
        }
        if (seat) {
            SeatbeltSystem::GroupSetPos(baseSX + (float)ox, baseSY + (float)oy);
            if (osz != 0) SeatbeltSystem::GroupSetSize(baseSSz + (float)osz);
        }
        if (bg) {
            PanelBackgroundSystem::GroupSetPos(baseBX + (float)ox, baseBY + (float)oy);
            if (osz != 0) PanelBackgroundSystem::GroupSetSize(baseBSz + (float)osz);
        }
    };

    auto ix = window->AddIntOptions(GetTranslatedText("t_vehicle_widgets_widget_x"), &ox, -2000, 4000, 1);
    ix->onValueChange->Add([apply]() { WidgetUIGlobals::StepApply(&ox, &lox); apply(); });
    auto iy = window->AddIntOptions(GetTranslatedText("t_vehicle_widgets_widget_y"), &oy, -2000, 4000, 1);
    iy->onValueChange->Add([apply]() { WidgetUIGlobals::StepApply(&oy, &loy); apply(); });
    auto isz = window->AddIntOptions(GetTranslatedText("t_seatbelt_widget_size"), &osz, -300, 300, 1);
    isz->onValueChange->Add([apply]() { WidgetUIGlobals::StepApply(&osz, &losz); apply(); });

    static int stepIdx = 0;
    int vals[6] = {1,5,10,20,50,100};
    stepIdx = 0;
    for (int i=0;i<6;i++) if (vals[i]==WidgetUIGlobals::menuStep) stepIdx=i;
    auto step = window->AddOptions(GetTranslatedText("t_vehicle_widgets_step"));
    step->AddOption(0, "1"); step->AddOption(1, "5"); step->AddOption(2, "10");
    step->AddOption(3, "20"); step->AddOption(4, "50"); step->AddOption(5, "100");
    step->SetOptionIndex(stepIdx);
    step->onValueChange->Add([step](){
        int vals2[6]={1,5,10,20,50,100};
        int v=step->GetCurrentOptionValue();
        if (v>=0&&v<6) WidgetUIGlobals::menuStep=vals2[v];
    });

    window->AddButton("~y~" + GetTranslatedText("t_back"), [window]() { window->Close(); TestWindow::OpenGroupMoveSelectMenu(); });
}


// ---------------------------------------------------------------------------------------------------------------
// Posicao de reanimar (X/Y em cm, relativo ao corpo). Vale para o jogador (resgate) e NPC SAMU/ambulancia.
// Enquanto o menu esta aberto, mostra um preview: paciente inconsciente ~2 m a frente e um medico reanimando na posicao
// escolhida (atualiza na hora). Ao fechar, salva e remove os dois. Todas as chamadas conferem se o ped ainda existe.
// ---------------------------------------------------------------------------------------------------------------
static int s_prevPatient = -1;
static int s_prevMedic = -1;
static bool s_prevActive = false;     // preview ligado (menu aberto)
static bool s_prevSpawning = false;   // modelos carregando
static int s_prevGen = 0;             // invalida loops antigos

static bool PrevAlive(int ref)
{
    return ref > 0 && ACTOR_DEFINED(ref) && !ACTOR_DEAD(ref);
}

static void PrevPlaceMedic()
{
    if (!PrevAlive(s_prevPatient) || !PrevAlive(s_prevMedic)) return;
    CVector pp = GetPedPositionWithOffset(s_prevPatient, CVector(0, 0, 0));
    CVector mp = GetPedPositionWithOffset(s_prevPatient, ReanimateOffset());
    SET_CHAR_COORDINATES(s_prevMedic, mp.x, mp.y, mp.z);
    // olha para o paciente (heading do GTA SA: atan2(-dx, dy) em graus)
    float dx = pp.x - mp.x, dy = pp.y - mp.y;
    if (dx * dx + dy * dy > 0.0004f)
        SET_CHAR_HEADING(s_prevMedic, atan2f(-dx, dy) * 57.29578f);
}

// Mantem as animacoes vivas: paciente caido (so a animacao, nunca levanta) e medico em RCP (reinicia quando termina)
static void PrevKeepAnims()
{
    if (PrevAlive(s_prevPatient) && !ACTOR_PERFORMING_ANIMATION(s_prevPatient, "crckdeth2"))
    {
        if (HAS_ANIMATION_LOADED("CRACK"))
            PERFORM_ANIMATION_AS_ACTOR(s_prevPatient, "crckdeth2", "CRACK", 10.0f, 0, 0, 0, 1, -1);
        else
            LOAD_ANIMATION("CRACK");
    }
    if (PrevAlive(s_prevMedic) && !ACTOR_PERFORMING_ANIMATION(s_prevMedic, "CPR"))
    {
        if (HAS_ANIMATION_LOADED("MEDIC"))
            PERFORM_ANIMATION_AS_ACTOR(s_prevMedic, "CPR", "MEDIC", 4.0f, 0, 0, 0, 0, -1); // terminou -> comeca de novo
        else
            LOAD_ANIMATION("MEDIC");
    }
}

static void PrevLoop(int gen)
{
    if (!s_prevActive || gen != s_prevGen) return;
    // sumiu / longe demais (morreu, teleportou): encerra por seguranca
    if (s_prevPatient > 0 && !ACTOR_DEFINED(s_prevPatient)) { s_prevPatient = -1; }
    if (s_prevMedic > 0 && !ACTOR_DEFINED(s_prevMedic)) { s_prevMedic = -1; }
    PrevPlaceMedic();   // garante a posicao mesmo se o jogo mexeu no medico
    PrevKeepAnims();
    WAIT(500, [gen]() { PrevLoop(gen); });
}

void TestWindow::CleanupReanimatePreview()
{
    s_prevActive = false;
    s_prevGen++;
    s_prevSpawning = false;
    if (s_prevMedic > 0 && ACTOR_DEFINED(s_prevMedic)) QueueDestroyPed(s_prevMedic);
    if (s_prevPatient > 0 && ACTOR_DEFINED(s_prevPatient)) QueueDestroyPed(s_prevPatient);
    s_prevMedic = -1;
    s_prevPatient = -1;
}

static void PrevSpawn()
{
    if (s_prevActive || s_prevSpawning) return;
    int pa = GET_PLAYER_ACTOR(0);
    if (pa <= 0 || !ACTOR_DEFINED(pa) || IS_CHAR_IN_ANY_CAR(pa)) return;

    s_prevSpawning = true;
    const int gen = ++s_prevGen;
    ModelLoader::AddModelToLoad(80);
    ModelLoader::AddModelToLoad(274, true);
    ModelLoader::LoadAll([gen]() {
        // menu fechado enquanto carregava: nao cria nada
        if (!s_prevSpawning || gen != s_prevGen) return;
        s_prevSpawning = false;
        int pl = GET_PLAYER_ACTOR(0);
        if (pl <= 0 || !ACTOR_DEFINED(pl)) return;

        LOAD_ANIMATION("MEDIC");
        LOAD_ANIMATION("CRACK");

        CVector pos = GetPedPositionWithOffset(pl, CVector(0, 2.0f, 0)); // ~2 m a frente
        int patient = CREATE_ACTOR_PEDTYPE(PedType::CivMale, 80, pos.x, pos.y, pos.z);
        if (patient <= 0 || !ACTOR_DEFINED(patient)) return;
        int medic = CREATE_ACTOR_PEDTYPE(PedType::Special, 274, pos.x, pos.y, pos.z);
        if (medic <= 0 || !ACTOR_DEFINED(medic))
        {
            QueueDestroyPed(patient);
            return;
        }
        s_prevPatient = patient;
        s_prevMedic = medic;
        s_prevActive = true;

        SET_ACTOR_HEALTH(patient, 1000);
        SET_ACTOR_HEALTH(medic, 1000);
        CLEAR_ACTOR_TASK(patient);
        CLEAR_ACTOR_TASK(medic);
        SET_CHAR_HEADING(patient, GET_CHAR_HEADING(pl) + 180.0f); // de frente para o jogador
        PrevPlaceMedic();
        PrevKeepAnims();
        WAIT(500, [gen]() { PrevLoop(gen); });
    });
}

void TestWindow::OpenReanimatePosMenu()
{
    if (modData) modData->LoadSettings();
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        GetTranslatedText("t_reanimate_position"), "");

    CleanupReanimatePreview(); // nunca deixa preview velho
    PrevSpawn();

    static int lastX = 0, lastY = 0;
    lastX = REANIMATE_POS_X_CM; lastY = REANIMATE_POS_Y_CM;

    auto stepFix = [](int* v, int* last) {
        if (*v == *last + 1) *v = *last + 5;
        else if (*v == *last - 1) *v = *last - 5;
        if (*v > 500) *v = 500;
        if (*v < -500) *v = -500;
        *last = *v;
    };

    auto ix = window->AddIntOptions("X", &REANIMATE_POS_X_CM, -500, 500, 5);
    ix->onValueChange->Add([stepFix]() { stepFix(&REANIMATE_POS_X_CM, &lastX); PrevPlaceMedic(); });
    auto iy = window->AddIntOptions("Y", &REANIMATE_POS_Y_CM, -500, 500, 5);
    iy->onValueChange->Add([stepFix]() { stepFix(&REANIMATE_POS_Y_CM, &lastY); PrevPlaceMedic(); });

    window->AddButton("~y~" + GetTranslatedText("close"), [window]() {
        if (modData) modData->SaveSettings(); // salva e aplica no geral
        TestWindow::CleanupReanimatePreview(); // some com paciente e medico
        window->Close();
        TestWindow::OpenWindow();
    });
}


// ---------------------------------------------------------------------
// Definir delegacia (gera/atualiza data/police_stations/police_station_N.ini sozinho)
// ---------------------------------------------------------------------

void TestWindow::OpenDelegaciaListMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        GetTranslatedText("t_set_police_station"), "");

    // Sempre "Delegacia nova" primeiro
    {
        window->AddButton(GetTranslatedText("t_police_station_new"), [window]() {
            window->Close();
            auto base = PoliceBases::GetOrCreatePending();
            TestWindow::OpenDelegaciaEditMenu(base);
        });
    }

    // Escolher a delegacia mais proxima (raio de 100 m, usando o blip como referencia)
    {
        window->AddButton(GetTranslatedText("t_police_station_nearest"), [window]() {
            auto base = PoliceBases::FindNearest(GetPlayerPosition(), 100.0f);
            if (!base)
            {
                BottomMessage::SetMessage(GetTranslatedText("t_police_station_none_nearby"), 2500);
                return;
            }
            window->Close();
            TestWindow::OpenDelegaciaEditMenu(base);
        });
    }

    // Opcoes do circulo vermelho (valem para TODAS as delegacias)
    AddCircleOptions(window, &POLICE_CIRCLE_SCALE, &POLICE_HIDE_CIRCLE, []() {});

    // Delegacias que ja existem: mostram o nome que esta no .ini
    for (int i = 0; i < PoliceBases::GetCount(); i++)
    {
        auto base = PoliceBases::GetByIndex(i);
        if (!base || !base->saved) continue;
        window->AddButton(base->displayName, [window, base]() {
            window->Close();
            TestWindow::OpenDelegaciaEditMenu(base);
        });
    }

    window->AddButton("~y~" + GetTranslatedText("t_back"), [window]() {
        window->Close();
        TestWindow::OpenWindow();
    });
}

void TestWindow::OpenDelegaciaEditMenu(PoliceBase* base)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        base->saved ? base->displayName : GetTranslatedText("t_police_station_new"), "");

    window->AddButton(GetTranslatedText("t_police_station_blip_btn"), [window, base]() {
        window->Close();
        TestWindow::OpenDelegaciaPosMenu(base, 0);
    });

    window->AddButton(GetTranslatedText("t_police_station_partner_btn"), [window, base]() {
        window->Close();
        TestWindow::OpenDelegaciaPosMenu(base, 2);
    });

    window->AddButton(GetTranslatedText("t_police_station_prisoner_btn"), [window, base]() {
        window->Close();
        TestWindow::OpenDelegaciaPosMenu(base, 1);
    });

    window->AddButton(GetTranslatedText("t_icon_btn"), [window, base]() {
        window->Close();
        TestWindow::OpenDelegaciaIconMenu(base);
    });

    window->AddButton(GetTranslatedText("t_police_station_delete"), [window, base]() {
        window->Close();
        TestWindow::OpenDelegaciaDeleteMenu(base);
    });

    window->AddButton("~y~" + GetTranslatedText("t_back"), [window, base]() {
        PoliceBases::SaveBase(base);
        window->Close();
        TestWindow::OpenDelegaciaListMenu();
    });
}

void TestWindow::OpenDelegaciaDeleteMenu(PoliceBase* base)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        GetTranslatedText("t_police_station_confirm") + " " + (base->saved ? base->displayName : GetTranslatedText("t_police_station_new")), "");

    window->AddButton(GetTranslatedText("t_police_station_yes"), [window, base]() {
        window->Close();
        PoliceBases::DeleteBase(base);
        BottomMessage::SetMessage(GetTranslatedText("t_police_station_deleted"), 2000);
        TestWindow::OpenDelegaciaListMenu();
    });

    window->AddButton(GetTranslatedText("t_police_station_no"), [window, base]() {
        window->Close();
        TestWindow::OpenDelegaciaEditMenu(base);
    });
}

// ---------------------------------------------------------------------
// Editores genericos (delegacia, hospital e posto)
// ---------------------------------------------------------------------

// Editor X/Y/Z + "posicao do jogador" + "limpar". Salva na hora (apply).
static void OpenPositionEditor(const std::string& title, CVector* pos, std::function<void()> apply, std::function<void()> onBack)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, title, "");

    // valores mostrados (metros inteiros); o movimento soma a diferenca na posicao real
    static int vx, vy, vz, lx, ly, lz;
    vx = lx = (int)(pos->x + (pos->x >= 0 ? 0.5f : -0.5f));
    vy = ly = (int)(pos->y + (pos->y >= 0 ? 0.5f : -0.5f));
    vz = lz = (int)(pos->z + (pos->z >= 0 ? 0.5f : -0.5f));

    auto ix = window->AddIntOptions("X", &vx, -6000, 6000, 1);
    ix->onValueChange->Add([pos, apply]() { pos->x += (float)(vx - lx); lx = vx; apply(); });

    auto iy = window->AddIntOptions("Y", &vy, -6000, 6000, 1);
    iy->onValueChange->Add([pos, apply]() { pos->y += (float)(vy - ly); ly = vy; apply(); });

    auto iz = window->AddIntOptions("Z", &vz, -100, 2000, 1);
    iz->onValueChange->Add([pos, apply]() { pos->z += (float)(vz - lz); lz = vz; apply(); });

    window->AddButton(GetTranslatedText("t_police_station_pos_player"), [pos, apply]() {
        *pos = GetPlayerPosition();
        vx = lx = (int)(pos->x + (pos->x >= 0 ? 0.5f : -0.5f));
        vy = ly = (int)(pos->y + (pos->y >= 0 ? 0.5f : -0.5f));
        vz = lz = (int)(pos->z + (pos->z >= 0 ? 0.5f : -0.5f));
        apply();
        BottomMessage::SetMessage(GetTranslatedText("t_police_station_pos_set"), 1500);
    });

    window->AddButton(GetTranslatedText("t_police_station_clear"), [pos, apply]() {
        *pos = CVector(0, 0, 0);
        vx = lx = 0; vy = ly = 0; vz = lz = 0;
        apply();
        BottomMessage::SetMessage(GetTranslatedText("t_police_station_pos_cleared"), 1500);
    });

    window->AddButton("~y~" + GetTranslatedText("t_back"), [window, apply, onBack]() {
        apply();
        window->Close();
        onBack();
    });
}

// Escolhe o icone entre os .png de assets/map. current vazio = padrao.
static void OpenIconPickerMenu(const std::string& title, const std::string& current,
                               std::function<void(const std::string&)> onPick, std::function<void()> onBack)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, title, "");

    window->AddButton((current.empty() ? "~g~" : "") + GetTranslatedText("t_icon_default"), [window, onPick, onBack]() {
        window->Close();
        onPick("");
        BottomMessage::SetMessage(GetTranslatedText("t_icon_set"), 1500);
        onBack();
    });

    auto icons = MapIcons::List();
    if (icons.empty())
    {
        window->AddButton(GetTranslatedText("t_icon_none"), []() {});
    }
    for (auto& name : icons)
    {
        window->AddButton((name == current ? "~g~" : "") + name, [window, name, onPick, onBack]() {
            window->Close();
            onPick(name);
            BottomMessage::SetMessage(GetTranslatedText("t_icon_set"), 1500);
            onBack();
        });
    }

    window->AddButton("~y~" + GetTranslatedText("t_back"), [window, onBack]() {
        window->Close();
        onBack();
    });
}

// Tamanho (%) e "sumir com marcador vermelho" (vale para todos do tipo)
template <class W>
static void AddCircleOptions(W* window, int* scaleVar, int* hideVar, std::function<void()> onChange)
{
    auto size = window->AddIntOptions(GetTranslatedText("t_circle_size"), scaleVar, 10, 100, 5);
    size->onValueChange->Add([scaleVar, onChange]() {
        if (*scaleVar < 10) *scaleVar = 10;
        if (*scaleVar > 100) *scaleVar = 100;
        modData->SaveSettings();
        onChange();
    });

    auto hide = window->AddOptions(GetTranslatedText("t_hide_marker"));
    hide->AddOption(0, "Off");
    hide->AddOption(1, "On");
    hide->SetOptionIndex(*hideVar != 0 ? 1 : 0);
    hide->onValueChange->Add([hide, hideVar, onChange]() {
        *hideVar = hide->GetCurrentOptionValue() != 0 ? 1 : 0;
        modData->SaveSettings();
        onChange();
    });
}

// which: 0 = blip da delegacia, 1 = entregar preso, 2 = pegar parceiro
void TestWindow::OpenDelegaciaPosMenu(PoliceBase* base, int which)
{
    std::string titles[] = { GetTranslatedText("t_police_station_blip_title"), GetTranslatedText("t_police_station_prisoner_title"), GetTranslatedText("t_police_station_partner_title") };

    CVector* pos = (which == 0) ? &base->basePosition
                 : (which == 1) ? &base->leaveCriminalPosition
                                : &base->getPartnerPosition;

    OpenPositionEditor(
        (base->saved ? base->displayName : GetTranslatedText("t_police_station_new")) + " - " + titles[which],
        pos,
        [base]() {
            PoliceBases::ApplyPositions(base);
            PoliceBases::SaveBase(base); // salva na hora
        },
        [base]() { TestWindow::OpenDelegaciaEditMenu(base); });
}

void TestWindow::OpenDelegaciaIconMenu(PoliceBase* base)
{
    OpenIconPickerMenu(
        GetTranslatedText("t_icon_title"), base->iconFile,
        [base](const std::string& name) {
            base->iconFile = name;
            PoliceBases::SaveBase(base);
        },
        [base]() { TestWindow::OpenDelegaciaEditMenu(base); });
}

// ---------------------------------------------------------------------
// Definir hospital / Definir posto de gasolina (mesmo molde da delegacia)
// ---------------------------------------------------------------------

struct PlaceTexts
{
    std::string listTitle, newBtn, nearestBtn, noneNearMsg;
    std::string blipBtn, blipTitle, actionBtn, actionTitle;
    std::string newName, deleteTitle, deletedMsg;
};

struct HospitalOps
{
    using T = HospitalBase;
    static int Count() { return Hospital::GetCount(); }
    static T* Get(int i) { return Hospital::GetByIndex(i); }
    static T* CreatePending() { return Hospital::GetOrCreatePending(); }
    static T* Nearest(CVector p) { return Hospital::FindNearest(p, 100.0f); }
    static void Delete(T* b) { Hospital::DeleteBase(b); }
    static void Save(T* b) { Hospital::SaveBase(b); }
    static void Apply(T* b) { Hospital::ApplyPositions(b); }
    static CVector* ActionPos(T* b) { return &b->leavePatientPosition; }
    static bool IsSaved(T* b) { return b->saved; }
    static int* Scale() { return &HOSPITAL_CIRCLE_SCALE; }
    static int* Hide() { return &HOSPITAL_HIDE_CIRCLE; }
    static void CircleChanged() {} // o hospital sincroniza o circulo a cada frame
    static PlaceTexts Texts()
    {
        PlaceTexts t;
        t.listTitle = GetTranslatedText("t_set_hospital");
        t.newBtn = GetTranslatedText("t_hospital_new");
        t.nearestBtn = GetTranslatedText("t_hospital_nearest");
        t.noneNearMsg = GetTranslatedText("t_hospital_none_nearby");
        t.blipBtn = GetTranslatedText("t_hospital_blip_btn");
        t.blipTitle = GetTranslatedText("t_hospital_blip_title");
        t.actionBtn = GetTranslatedText("t_hospital_victim_btn");
        t.actionTitle = GetTranslatedText("t_hospital_victim_title");
        t.newName = GetTranslatedText("t_hospital_new");
        t.deleteTitle = GetTranslatedText("t_hospital_confirm");
        t.deletedMsg = GetTranslatedText("t_hospital_deleted");
        return t;
    }
};

struct GasOps
{
    using T = GasStation;
    static int Count() { return GasolineSystem::GetStationCount(); }
    static T* Get(int i) { return GasolineSystem::GetStationByIndex(i); }
    static T* CreatePending() { return GasolineSystem::GetOrCreatePendingStation(); }
    static T* Nearest(CVector p) { return GasolineSystem::FindNearestStation(p, 100.0f); }
    static void Delete(T* b) { GasolineSystem::DeleteStation(b); }
    static void Save(T* b) { GasolineSystem::SaveStation(b); }
    static void Apply(T* b) { GasolineSystem::ApplyStationPositions(b); }
    static CVector* ActionPos(T* b) { return &b->refuelPos[0]; }
    static bool IsSaved(T* b) { return b->saved; }
    static int* Scale() { return &GAS_CIRCLE_SCALE; }
    static int* Hide() { return &GAS_HIDE_CIRCLE; }
    static void CircleChanged() { GasolineSystem::ApplyCircleSettings(); }
    static PlaceTexts Texts()
    {
        PlaceTexts t;
        t.listTitle = GetTranslatedText("t_set_gas_station");
        t.newBtn = GetTranslatedText("t_gas_station_new");
        t.nearestBtn = GetTranslatedText("t_gas_station_nearest");
        t.noneNearMsg = GetTranslatedText("t_gas_station_none_nearby");
        t.blipBtn = GetTranslatedText("t_gas_station_blip_btn");
        t.blipTitle = GetTranslatedText("t_gas_station_blip_title");
        t.actionBtn = GetTranslatedText("t_gas_station_refuel_btn");
        t.actionTitle = GetTranslatedText("t_gas_station_refuel_title");
        t.newName = GetTranslatedText("t_gas_station_new");
        t.deleteTitle = GetTranslatedText("t_gas_station_confirm");
        t.deletedMsg = GetTranslatedText("t_gas_station_deleted");
        return t;
    }
};

template <class Ops> static void OpenPlaceListMenu();
template <class Ops> static void OpenPlaceEditMenu(typename Ops::T* b);
template <class Ops> static void OpenPlaceDeleteMenu(typename Ops::T* b);
template <class Ops> static void OpenPlacePosMenu(typename Ops::T* b, bool blip);
template <class Ops> static void OpenPlaceIconMenu(typename Ops::T* b);
static void OpenGasPointsMenu(GasStation* st);

template <class Ops>
static std::string PlaceName(typename Ops::T* b)
{
    return Ops::IsSaved(b) ? b->displayName : Ops::Texts().newName;
}

template <class Ops>
static void OpenPlaceListMenu()
{
    auto t = Ops::Texts();
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, t.listTitle, "");

    {
        window->AddButton(t.newBtn, [window]() {
            window->Close();
            OpenPlaceEditMenu<Ops>(Ops::CreatePending());
        });
    }

    // O mais proximo (raio de 100 m, usando o blip como referencia)
    {
        window->AddButton(t.nearestBtn, [window]() {
            auto b = Ops::Nearest(GetPlayerPosition());
            if (!b)
            {
                BottomMessage::SetMessage(Ops::Texts().noneNearMsg, 2500);
                return;
            }
            window->Close();
            OpenPlaceEditMenu<Ops>(b);
        });
    }

    // Tamanho do circulo + sumir com marcador vermelho (valem para todos)
    AddCircleOptions(window, Ops::Scale(), Ops::Hide(), []() { Ops::CircleChanged(); });

    for (int i = 0; i < Ops::Count(); i++)
    {
        auto b = Ops::Get(i);
        if (!b || !Ops::IsSaved(b)) continue;
        window->AddButton(b->displayName, [window, b]() {
            window->Close();
            OpenPlaceEditMenu<Ops>(b);
        });
    }

    window->AddButton("~y~" + GetTranslatedText("t_back"), [window]() {
        window->Close();
        TestWindow::OpenWindow();
    });
}

template <class Ops>
static void OpenPlaceEditMenu(typename Ops::T* b)
{
    auto t = Ops::Texts();
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, PlaceName<Ops>(b), "");

    window->AddButton(t.blipBtn, [window, b]() {
        window->Close();
        OpenPlacePosMenu<Ops>(b, true);
    });

    window->AddButton(t.actionBtn, [window, b]() {
        window->Close();
        if constexpr (std::is_same_v<Ops, GasOps>)
            OpenGasPointsMenu(b); // posto: varios pontos de abastecimento
        else
            OpenPlacePosMenu<Ops>(b, false);
    });

    window->AddButton(GetTranslatedText("t_icon_btn"), [window, b]() {
        window->Close();
        OpenPlaceIconMenu<Ops>(b);
    });

    window->AddButton(GetTranslatedText("t_police_station_delete"), [window, b]() {
        window->Close();
        OpenPlaceDeleteMenu<Ops>(b);
    });

    window->AddButton("~y~" + GetTranslatedText("t_back"), [window, b]() {
        Ops::Save(b);
        window->Close();
        OpenPlaceListMenu<Ops>();
    });
}

template <class Ops>
static void OpenPlaceDeleteMenu(typename Ops::T* b)
{
    auto t = Ops::Texts();
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        t.deleteTitle + " " + PlaceName<Ops>(b), "");

    window->AddButton(GetTranslatedText("t_police_station_yes"), [window, b]() {
        window->Close();
        Ops::Delete(b);
        BottomMessage::SetMessage(Ops::Texts().deletedMsg, 2000);
        OpenPlaceListMenu<Ops>();
    });

    window->AddButton(GetTranslatedText("t_police_station_no"), [window, b]() {
        window->Close();
        OpenPlaceEditMenu<Ops>(b);
    });
}

template <class Ops>
static void OpenPlacePosMenu(typename Ops::T* b, bool blip)
{
    auto t = Ops::Texts();
    CVector* pos = blip ? &b->basePosition : Ops::ActionPos(b);

    OpenPositionEditor(
        PlaceName<Ops>(b) + " - " + (blip ? t.blipTitle : t.actionTitle),
        pos,
        [b]() {
            Ops::Apply(b);
            Ops::Save(b); // salva na hora
        },
        [b]() { OpenPlaceEditMenu<Ops>(b); });
}

template <class Ops>
static void OpenPlaceIconMenu(typename Ops::T* b)
{
    OpenIconPickerMenu(
        GetTranslatedText("t_icon_title"), b->iconFile,
        [b](const std::string& name) {
            b->iconFile = name;
            Ops::Save(b);
        },
        [b]() { OpenPlaceEditMenu<Ops>(b); });
}

// Posto de gasolina > Abastecer: "Definir novo ponto" cria um ponto NOVO na posicao do jogador
// (sem apagar os anteriores) e lista os pontos existentes. Limite: GasStation::MAX_REFUEL_POINTS.
static void OpenGasPointsMenu(GasStation* st)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        PlaceName<GasOps>(st) + " - " + GetTranslatedText("t_gas_station_refuel_title"), "");

    auto isZero = [](const CVector& v) { return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f; };

    window->AddButton(GetTranslatedText("t_gas_point_new"), [window, st, isZero]() {
        int slot = -1;
        for (int i = 0; i < GasStation::MAX_REFUEL_POINTS && slot < 0; ++i)
            if (isZero(st->refuelPos[i])) slot = i;
        if (slot < 0)
        {
            BottomMessage::SetMessage(GetTranslatedText("t_gas_point_limit"), 2500);
            return;
        }
        st->refuelPos[slot] = GetPlayerPosition();
        GasolineSystem::ApplyStationPositions(st);
        GasolineSystem::SaveStation(st); // salva na hora
        BottomMessage::SetMessage(GetTranslatedText("t_gas_point_set") + " " + std::to_string(slot + 1), 2000);
        window->Close();
        OpenGasPointsMenu(st); // reabre a lista ja com o ponto novo
    });

    for (int i = 0; i < GasStation::MAX_REFUEL_POINTS; ++i)
    {
        if (isZero(st->refuelPos[i])) continue;
        const std::string label = GetTranslatedText("t_gas_point") + " " + std::to_string(i + 1);
        window->AddButton(label, [window, st, i, label]() {
            window->Close();
            OpenPositionEditor(
                PlaceName<GasOps>(st) + " - " + label,
                &st->refuelPos[i],
                [st]() {
                    GasolineSystem::ApplyStationPositions(st);
                    GasolineSystem::SaveStation(st); // salva na hora (Limpar remove o ponto)
                },
                [st]() { OpenGasPointsMenu(st); });
        });
    }

    window->AddButton("~y~" + GetTranslatedText("t_back"), [window, st]() {
        GasolineSystem::SaveStation(st);
        window->Close();
        OpenPlaceEditMenu<GasOps>(st);
    });
}

void TestWindow::OpenHospitalListMenu() { OpenPlaceListMenu<HospitalOps>(); }
void TestWindow::OpenGasStationListMenu() { OpenPlaceListMenu<GasOps>(); }
