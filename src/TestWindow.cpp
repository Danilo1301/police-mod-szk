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
#include "MapIcons.h"
#include <functional>

// definido mais abaixo (editores genericos)
template <class W>
static void AddCircleOptions(W* window, int* scaleVar, int* hideVar, std::function<void()> onChange);

void TestWindow::OpenWindow()
{
    static int calloutIndex = 0;
    TestWindow::CleanupReanimatePreview();
    // Garante que o menu mostra o que esta salvo no ini
    modData->LoadSettings();

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, GetTranslatedText("t_police_mod_tests"));

    {
        auto button = window->AddButton(GetTranslatedText("t_equip"));
        button->onClick->Add([window]() {
            window->Close();

            g_onService = true;
            TestEquip();
        });
    }

    // Computador de bordo: so o botao do menu proprio (X/Y/tamanho ficam la dentro)
    {
        auto boardBtn = window->AddButton(GetTranslatedText("t_board_computer") + " (+)");
        boardBtn->onClick->Add([window]() {
            window->Close();
            BoardComputer::OpenMenu();
        });
    }

    // Servico: sessao apenas (nao salva)
    {
        static int serviceInt = 0;
        serviceInt = g_onService ? 1 : 0;
        auto item = window->AddIntRange(GetTranslatedText("t_duty_off_on"), &serviceInt, 0, 1);
        item->addBy = 1;
        item->onOptionChange->Add([]() {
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
        auto item = window->AddIntRange(GetTranslatedText("t_style"), &CALLOUT_UI_STYLE, 0, 2);
        item->addBy = 1;
        item->onOptionChange->Add([]() {
            if (CALLOUT_UI_STYLE < 0) CALLOUT_UI_STYLE = 0;
            if (CALLOUT_UI_STYLE > 2) CALLOUT_UI_STYLE = 2;
            modData->SaveSettings();
            const std::string names[] = { GetTranslatedText("t_default"), GetTranslatedText("t_style_new_callout"), GetTranslatedText("t_style_both") };
            BottomMessage::SetMessage(std::string(GetTranslatedText("t_style_label")) + names[CALLOUT_UI_STYLE], 2000);
        });
    }

    // Estilo consulta (revista/RG/CNH/veiculo/bafometro)
    {
        auto item = window->AddIntRange(GetTranslatedText("t_query_style"), &FRISK_UI_STYLE, 0, 2);
        item->addBy = 1;
        item->onOptionChange->Add([]() {
            if (FRISK_UI_STYLE < 0) FRISK_UI_STYLE = 0;
            if (FRISK_UI_STYLE > 2) FRISK_UI_STYLE = 2;
            modData->SaveSettings();
            const std::string names[] = { GetTranslatedText("t_style_default_menu"), GetTranslatedText("t_style_new_panel"), GetTranslatedText("t_style_both") };
            BottomMessage::SetMessage(std::string(GetTranslatedText("t_query_label")) + names[FRISK_UI_STYLE], 2000);
        });
    }

    // Max de pop-ups simultaneos (1..5)
    {
        auto item = window->AddIntRange("Max pop-ups", &FRISK_UI_MAX_POPUPS, 1, 5);
        item->addBy = 1;
        item->onOptionChange->Add([]() {
            if (FRISK_UI_MAX_POPUPS < 1) FRISK_UI_MAX_POPUPS = 1;
            if (FRISK_UI_MAX_POPUPS > 5) FRISK_UI_MAX_POPUPS = 5;
            modData->SaveSettings();
            BottomMessage::SetMessage(GetTranslatedText("t_max_popups") + std::to_string(FRISK_UI_MAX_POPUPS), 2000);
        });
    }

    // Espaco entre pop-ups (0..50)
    {
        auto item = window->AddIntRange(GetTranslatedText("t_popup_spacing_option"), &FRISK_UI_POPUP_GAP, 0, 50);
        item->addBy = 1;
        item->onOptionChange->Add([]() {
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
        auto item = window->AddIntRange(GetTranslatedText("t_popup_time_seconds"), &popupDurationSec, 3, 60);
        item->addBy = 1;
        item->onOptionChange->Add([]() {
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
        auto item = window->AddIntRange(GetTranslatedText("t_notice_time_seconds"), &durationSec, 3, 60);
        item->addBy = 1;
        item->onOptionChange->Add([]() {
            CALLOUT_UI_DURATION_MS = durationSec * 1000;
            modData->SaveSettings();
            BottomMessage::SetMessage(GetTranslatedText("t_notice_time") + std::to_string(durationSec) + "s", 2000);
        });
    }

    // Pos X — MenuSZK IntRange ignora addBy (sempre +1), forca passo 10 no callback
    {
        static int lastPosX = 0;
        lastPosX = CALLOUT_UI_POS_X;
        auto item = window->AddIntRange(GetTranslatedText("t_callout_pos_x"), &CALLOUT_UI_POS_X, -50000, 50000);
        item->addBy = 10;
        item->onOptionChange->Add([]() {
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
        auto item = window->AddIntRange(GetTranslatedText("t_callout_pos_z"), &CALLOUT_UI_POS_Y, -50000, 50000);
        item->addBy = 10;
        item->onOptionChange->Add([]() {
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
        auto item = window->AddIntRange(GetTranslatedText("t_callout_size"), &CALLOUT_UI_SIZE, 0, 100);
        item->addBy = 5;
        item->onOptionChange->Add([]() {
            modData->SaveSettings();
            DispatchPanel::ApplyLayout();
        });
    }

    // Animacao: 0=Off 1=Cima 2=Baixo 3=Esq 4=Dir 5=Fade
    {
        auto item = window->AddIntRange(GetTranslatedText("t_animation"), &CALLOUT_UI_ANIM, 0, 5);
        item->addBy = 1;
        item->onOptionChange->Add([]() {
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
        auto item = window->AddIntRange(GetTranslatedText("t_animation_time_ms"), &CALLOUT_UI_ANIM_MS, 100, 1500);
        item->addBy = 50;
        item->onOptionChange->Add([]() {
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
        auto item = window->AddIntRange(GetTranslatedText("t_badge_code"), &CALLOUT_UI_BADGE_CODE, 0, CALLOUT_UI_BADGE_CODE_COUNT - 1);
        item->addBy = 1;
        item->onOptionChange->Add([]() {
            if (CALLOUT_UI_BADGE_CODE < 0) CALLOUT_UI_BADGE_CODE = 0;
            if (CALLOUT_UI_BADGE_CODE >= CALLOUT_UI_BADGE_CODE_COUNT) CALLOUT_UI_BADGE_CODE = CALLOUT_UI_BADGE_CODE_COUNT - 1;
            modData->SaveSettings();
            DispatchPanel::ApplyLayout();
            BottomMessage::SetMessage(std::string(GetTranslatedText("t_badge_label")) + GetCalloutBadgeText(), 2000);
        });
    }

    {
        auto item = window->AddIntRange(GetTranslatedText("t_callout_id_label"), &calloutIndex, 0, CalloutRegistry::m_callouts.size() - 1);
        item->addBy = 1;
    }

    {
        auto button = window->AddButton(GetTranslatedText("callout_spawn"));
        button->onClick->Add([window]() {
            window->Close();

            auto callouts = CalloutRegistry::m_callouts;
            auto ptr = callouts[calloutIndex];;

            Callouts::BroadcastCallout(ptr);
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_freeze_criminals"));
        button->onClick->Add([window]() {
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
        auto button = window->AddButton(GetTranslatedText("t_spawn_dangerous_ped"));
        button->onClick->Add([window]() {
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
        auto button = window->AddButton(GetTranslatedText("t_accept_callout"));
        button->onClick->Add([window]() {
            window->Close();
            
            Callouts::AcceptCallout();
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_partner"));
        button->onClick->Add([window]() {
            window->Close();
            
            Partners::CreateSpawnPartnerMenu();
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_create_chase_car"));
        button->onClick->Add([window]() {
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
        auto button = window->AddButton(GetTranslatedText("t_gas"));
        button->onClick->Add([window]() {
            window->Close();
            GasolineSystem::OpenTestMenu();
        });

        button = window->AddButton(GetTranslatedText("t_credits"));
        button->onClick->Add([window]() {
            window->Close();
            GasolineSystem::OpenCreditosMenu();
        });

        button = window->AddButton(GetTranslatedText("t_refuel"));
        button->onClick->Add([window]() {
            window->Close();
            FuelAttendant::OpenFuelTestMenu();   // V233: submenu (abastecer + configurar NPC abastecer)
        });
    }

    {
    }

    // Distancia da viatura de conduzir: Padrao (nao altera nada) / 3 / 5 / 7 / 10 metros do individuo
    {
        auto opt = window->AddOptions(GetTranslatedText("t_transport_car_distance"));
        opt->AddOption(GetTranslatedText("t_default"), 0);
        opt->AddOption("3 m", 3);
        opt->AddOption("5 m", 5);
        opt->AddOption("7 m", 7);
        opt->AddOption("10 m", 10);
        int idx = 0;
        if (TRANSPORT_STOP_DISTANCE == 3) idx = 1;
        else if (TRANSPORT_STOP_DISTANCE == 5) idx = 2;
        else if (TRANSPORT_STOP_DISTANCE == 7) idx = 3;
        else if (TRANSPORT_STOP_DISTANCE == 10) idx = 4;
        opt->SetOptionIndex(idx);
        opt->onOptionChange->Add([opt]() {
            TRANSPORT_STOP_DISTANCE = opt->GetCurrentOptionValue();
            modData->SaveSettings();
        });
    }

    {
        static int autoBackup = 1;
        autoBackup = AUTO_BACKUP_ENABLED;
        auto opt = window->AddOptions(GetTranslatedText("t_auto_backup"));
        opt->AddOption("Off", 0);
        opt->AddOption("On", 1);
        opt->SetOptionIndex(AUTO_BACKUP_ENABLED != 0 ? 1 : 0);
        opt->onOptionChange->Add([opt]() {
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
        opt->AddOption("Off", 0);
        opt->AddOption("On", 1);
        opt->SetOptionIndex(SILENCE_VEHICLE_CHECK_VOICE != 0 ? 1 : 0);
        opt->onOptionChange->Add([opt]() {
            SILENCE_VEHICLE_CHECK_VOICE = opt->GetCurrentOptionValue();
            if (SILENCE_VEHICLE_CHECK_VOICE != 0) SILENCE_VEHICLE_CHECK_VOICE = 1;
            modData->SaveSettings();
        });
    }


        {
            auto opt = window->AddOptions(GetTranslatedText("t_gps_auto_callout"));
            opt->AddOption("Off", 0);
            opt->AddOption("On", 1);
            opt->AddOption("On 2", 2);
            opt->SetOptionIndex(GPS_AUTO_ROUTE_ENABLED == 2 ? 2 : (GPS_AUTO_ROUTE_ENABLED != 0 ? 1 : 0));
            opt->onOptionChange->Add([opt]() {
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
            opt->AddOption("Off", 0);
            opt->AddOption("On", 1);
            opt->SetOptionIndex(SHOW_RUN_STOP_MESSAGES != 0 ? 1 : 0);
            opt->onOptionChange->Add([opt]() {
                SHOW_RUN_STOP_MESSAGES = opt->GetCurrentOptionValue() != 0 ? 1 : 0;
                modData->SaveSettings();
            });
        }

        {
            // V98: liga/desliga TODAS as mensagens na tela (padrao On = mostrando)
            auto opt = window->AddOptions(GetTranslatedText("t_screen_messages"));
            opt->AddOption("Off", 0);
            opt->AddOption("On", 1);
            opt->SetOptionIndex(SHOW_SCREEN_MESSAGES != 0 ? 1 : 0);
            opt->onOptionChange->Add([opt]() {
                SHOW_SCREEN_MESSAGES = opt->GetCurrentOptionValue() != 0 ? 1 : 0;
                if (!SHOW_SCREEN_MESSAGES) { BottomMessage::ClearMessages(); TopMessage::ClearMessage(); }
                modData->SaveSettings();
            });
        }

        auto reanBtn = window->AddButton(GetTranslatedText("t_reanimate_position"));
        reanBtn->onClick->Add([window]() {
            window->Close();
            TestWindow::OpenReanimatePosMenu();
        });

        auto delegBtn = window->AddButton(GetTranslatedText("t_set_police_station"));
        delegBtn->onClick->Add([window]() {
            window->Close();
            TestWindow::OpenDelegaciaListMenu();
        });

        auto hospBtn = window->AddButton(GetTranslatedText("t_set_hospital"));
        hospBtn->onClick->Add([window]() {
            window->Close();
            TestWindow::OpenHospitalListMenu();
        });

        auto gasBtn = window->AddButton(GetTranslatedText("t_set_gas_station"));
        gasBtn->onClick->Add([window]() {
            window->Close();
            TestWindow::OpenGasStationListMenu();
        });

        {
            static int stationBlip3d = 1;
            stationBlip3d = SHOW_BLIP_3D_STATION != 0 ? 1 : 0;
            auto item = window->AddIntRange(GetTranslatedText("t_show_police_station_3d_blip"), &stationBlip3d, 0, 1);
            item->addBy = 1;
            item->onOptionChange->Add([]() {
                SHOW_BLIP_3D_STATION = (stationBlip3d == 1) ? 1 : 0;
                modData->SaveSettings();
            });
        }

        auto auxBtn = window->AddButton(GetTranslatedText("t_auxiliary_functions"));
        auxBtn->onClick->Add([window]() {
            window->Close();
            TestWindow::OpenAuxFunctionsMenu();
        });

        auto qthCfgBtn = window->AddButton(GetTranslatedText("t_location_settings") + " (+)");
        qthCfgBtn->onClick->Add([window]() {
            window->Close();
            TestWindow::OpenQTHConfigMenu();
        });

        {
            auto heliMsg = window->AddOptions(GetTranslatedText("t_heli_messages"));
            heliMsg->AddOption(GetTranslatedText("t_off"), 0);
            heliMsg->AddOption(GetTranslatedText("t_on"), 1);
            heliMsg->SetOptionIndex(HELI_MESSAGES_ENABLED != 0 ? 1 : 0);
            heliMsg->onOptionChange->Add([heliMsg]() {
                HELI_MESSAGES_ENABLED = heliMsg->GetCurrentOptionValue() == 1 ? 1 : 0;
                modData->SaveSettings();
            });
        }

        auto widgetsBtn = window->AddButton(GetTranslatedText("t_widgets"));
        widgetsBtn->onClick->Add([window]() {
            window->Close();
            TestWindow::OpenWidgetsMenu();
        });


    // Guincho: sirene ligada (padrao) ou so luz/giroflex
    {
        static int towSirenInt = 1;
        towSirenInt = TOW_TRUCK_SIREN ? 1 : 0;
        auto item = window->AddIntRange(GetTranslatedText("t_tow_siren_option"), &towSirenInt, 0, 1);
        item->addBy = 1;
        item->onOptionChange->Add([]() {
            TOW_TRUCK_SIREN = (towSirenInt == 1);
            modData->SaveSettings();
            BottomMessage::SetMessage(TOW_TRUCK_SIREN
                ? "~w~Guincho: ~g~sirene + giroflex"
                : "~w~Guincho: ~y~so luz (sirene mutada)", 2500);
        });
    }

        // Teste: Parceiros (widget + extras "parceiro sair da viatura")
        auto partnersTestBtn = window->AddButton(GetTranslatedText("t_test_partners"));
        partnersTestBtn->onClick->Add([window]() {
            window->Close();
            PartnersWidgetSystem::OpenTestPartnersMenu();
        });
    }
{
        auto button = window->AddButton("~r~" + GetTranslatedText("close"));
        button->onClick->Add([window]() {
            modData->SaveSettings();
            window->Close();
        });
    }

    {
        auto btnPos = window->AddButton(GetTranslatedText("t_window_start_position"));
        btnPos->onClick->Add([window]()
        {
            static int posX = 480;
            static int posY = 680;
            posX = (int)g_defaultMenuPosition.x;
            posY = (int)g_defaultMenuPosition.y;
            auto w = menuSZK->CreateWindow((float)posX, (float)posY, 700, GetTranslatedText("t_windows_position"));
            if (!w) return;
            auto info1 = w->AddText(GetTranslatedText("t_windows_position_help"));
            (void)info1;
            auto rx = w->AddIntRange(GetTranslatedText("t_position_x"), &posX, 0, 1200);
            if (rx) {
                rx->addBy = 10;
                rx->onOptionChange->Add([]() {
                    g_defaultMenuPosition.x = (float)posX;
                });
            }
            auto ry = w->AddIntRange(GetTranslatedText("t_position_y"), &posY, 0, 1200);
            if (ry) {
                ry->addBy = 10;
                ry->onOptionChange->Add([]() {
                    g_defaultMenuPosition.y = (float)posY;
                });
            }
            static int posScale = 100;
            posScale = (int)g_defaultMenuScale;
            auto rw = w->AddIntRange(GetTranslatedText("t_window_size_percent"), &posScale, 50, 150);
            if (rw) {
                rw->addBy = 10;
                rw->onOptionChange->Add([]() {
                    g_defaultMenuScale = (float)posScale;
                    ApplyDefaultMenuScale();
                });
            }
            auto save = w->AddButton(GetTranslatedText("t_save_to_settings"));
            if (save) save->onClick->Add([w]() {
                g_defaultMenuPosition.x = (float)posX;
                g_defaultMenuPosition.y = (float)posY;
                g_defaultMenuScale = (float)posScale;
                ApplyDefaultMenuScale();
                if (modData) modData->SaveSettings();
                if (w) w->Close();
            });
            auto close = w->AddButton(GetTranslatedText("t_close_red"));
            if (close) close->onClick->Add([w]() { if (w) w->Close(); });
        });
    }

}


// ----------------------------------------------------------------------
// V223: Configurar "mandar QTH" — unidades escolhidas saem primeiro no reforco
// ----------------------------------------------------------------------
void TestWindow::OpenQTHConfigMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        GetTranslatedText("t_location_settings"));

    auto opt = window->AddOptions(GetTranslatedText("t_location_priority"));
    opt->AddOption(GetTranslatedText("t_off"), 0);
    opt->AddOption(GetTranslatedText("t_on"), 1);
    opt->SetOptionIndex(QTH_PRIORITY_ENABLED != 0 ? 1 : 0);
    opt->onOptionChange->Add([opt]() {
        QTH_PRIORITY_ENABLED = opt->GetCurrentOptionValue() == 1 ? 1 : 0;
        modData->SaveSettings();
        BottomMessage::SetMessage(GetTranslatedText(QTH_PRIORITY_ENABLED ? "t_location_priority_on" : "t_location_priority_off"), 2000);
    });

    auto choose = window->AddButton(GetTranslatedText("t_location_choose_vehicles") + " (+)");
    choose->onClick->Add([window]() {
        window->Close();
        TestWindow::OpenQTHUnitCategoryMenu();
    });

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        window->Close();
        TestWindow::OpenWindow();
    });
}

void TestWindow::OpenQTHUnitCategoryMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        GetTranslatedText("t_location_choose_vehicles"));

    auto ground = window->AddButton(GetTranslatedText("t_backup_police_cars"));
    ground->onClick->Add([window]() {
        window->Close();
        TestWindow::OpenQTHUnitList(false);
    });

    auto aerial = window->AddButton(GetTranslatedText("t_backup_air_units"));
    aerial->onClick->Add([window]() {
        window->Close();
        TestWindow::OpenQTHUnitList(true);
    });

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        window->Close();
        TestWindow::OpenQTHConfigMenu();
    });
}

void TestWindow::OpenQTHUnitList(bool aerial)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText(aerial ? "t_backup_air_units" : "t_backup_police_cars"));

    auto& units = aerial ? PoliceVehicles::helicopters : PoliceVehicles::vehicles;
    for (auto& unit : units)
    {
        PoliceVehicleData unitCopy = unit;
        auto opt = window->AddOptions(unit.name);
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(BackupUnits::IsQTHPriorityUnit(unitCopy) ? 1 : 0);
        opt->onOptionChange->Add([opt, unitCopy]() {
            BackupUnits::SetQTHPriorityUnit(unitCopy, opt->GetCurrentOptionValue() == 1);
        });
    }

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        window->Close();
        TestWindow::OpenQTHUnitCategoryMenu();
    });
}

void TestWindow::OpenAuxFunctionsMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_auxiliary_functions"));

    {
        auto opt = window->AddOptions(GetTranslatedText("t_tip_police_car_chases"));
        opt->AddOption("Off", 0);
        opt->AddOption("On", 1);
        opt->SetOptionIndex(AUX_CHASE_JOIN != 0 ? 1 : 0);
        opt->onOptionChange->Add([opt]() {
            AUX_CHASE_JOIN = opt->GetCurrentOptionValue() != 0 ? 1 : 0;
            modData->SaveSettings();
        });
    }

    auto back = window->AddButton(GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        window->Close();
        TestWindow::OpenWindow();
    });
}

void TestWindow::OpenWidgetsMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, GetTranslatedText("t_widgets"));

    {
        auto b = window->AddButton(GetTranslatedText("t_widget_pullover"));
        b->onClick->Add([window]() {
            window->Close();
            TestWindow::OpenWidgetConfigMenu(0);
        });
    }
    {
        auto b = window->AddButton(GetTranslatedText("t_widget_radio"));
        b->onClick->Add([window]() {
            window->Close();
            TestWindow::OpenWidgetConfigMenu(1);
        });
    }
    {
        auto b = window->AddButton(GetTranslatedText("t_widget_extraf1"));
        b->onClick->Add([window]() {
            window->Close();
            ExtraFunc1System::OpenConfigMenu();
        });

        {
            auto bp = window->AddButton(GetTranslatedText("t_partners"));
            bp->onClick->Add([window]() {
                window->Close();
                PartnersWidgetSystem::OpenConfigMenu();
            });
        }
    }
    {
        auto b = window->AddButton(GetTranslatedText("t_widget_lights"));
        b->onClick->Add([window]() {
            window->Close();
            LightsLockDoorSystem::OpenLightsMenu();
        });
    }
    {
        auto b = window->AddButton(GetTranslatedText("t_widget_lockdoor"));
        b->onClick->Add([window]() {
            window->Close();
            LightsLockDoorSystem::OpenLockDoorMenu();
        });
    }
    {
        auto b = window->AddButton(GetTranslatedText("t_widget_motor"));
        b->onClick->Add([window]() {
            window->Close();
            MotorSystem::OpenMenu();
        });
    }
    {
        auto b = window->AddButton(GetTranslatedText("t_widget_panel_bg"));
        b->onClick->Add([window]() {
            window->Close();
            PanelBackgroundSystem::OpenConfigMenu();
        });
    }
    {
        auto b = window->AddButton(GetTranslatedText("t_widget_group_move"));
        b->onClick->Add([window]() {
            window->Close();
            TestWindow::OpenGroupMoveSelectMenu();
        });
    }
{
        auto b = window->AddButton(GetTranslatedText("t_seatbelt_title"));
        b->onClick->Add([window]() {
            window->Close();
            SeatbeltSystem::OpenSeatbeltMenu();
        });
    }
    {
        auto back = window->AddButton("~y~" + GetTranslatedText("close"));
        back->onClick->Add([window]() {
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
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, GetTranslatedText(titleKey));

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

    auto ix = window->AddIntRange("X", &x, -2000, 4000);
    ix->addBy = 1;
    ix->onOptionChange->Add([stepApply, which]() {
        stepApply(&x, &lx);
        if (which == 0) WIDGET_PULLOVER_X = (float)x;
        else WIDGET_RADIO_X = (float)x;
        PoliceMod::RecreateWidgets();
    });
    auto iy = window->AddIntRange("Y", &y, -2000, 4000);
    iy->addBy = 1;
    iy->onOptionChange->Add([stepApply, which]() {
        stepApply(&y, &ly);
        if (which == 0) WIDGET_PULLOVER_Y = (float)y;
        else WIDGET_RADIO_Y = (float)y;
        PoliceMod::RecreateWidgets();
    });
    auto isz = window->AddIntRange(GetTranslatedText("t_seatbelt_widget_size"), &sz, 40, 400);
    isz->addBy = 1;
    isz->onOptionChange->Add([stepApply, which]() {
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
        opt->AddOption("1", 0);
        opt->AddOption("5", 1);
        opt->AddOption("10", 2);
        opt->AddOption("20", 3);
        opt->AddOption("50", 4);
        opt->SetOptionIndex(stepIdx);
        opt->onOptionChange->Add([opt]() {
            int v = opt->GetCurrentOptionValue();
            int vals2[5] = {1, 5, 10, 20, 50};
            if (v >= 0 && v < 5) WIDGET_MENU_STEP = vals2[v];
        });
    }

    {
        auto back = window->AddButton("~y~" + GetTranslatedText("close"));
        back->onClick->Add([window]() {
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
        GetTranslatedText("t_widget_group_move"));

    auto addToggle = [window](const char* key, bool* flag) {
        auto opt = window->AddOptions(GetTranslatedText(key));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(*flag ? 1 : 0);
        opt->onOptionChange->Add([opt, flag]() { *flag = opt->GetCurrentOptionValue() == 1; });
    };
    addToggle("t_widget_lights", &selLights);
    addToggle("t_widget_lockdoor", &selLock);
    addToggle("t_widget_motor", &selMotor);
    addToggle("t_seatbelt_title", &selSeat);
    addToggle("t_widget_panel_bg", &selBg);

    auto go = window->AddButton(GetTranslatedText("t_widget_group_move_go"));
    go->onClick->Add([window]() {
        window->Close();
        TestWindow::OpenGroupMoveEditMenu(selLights, selLock, selMotor, selSeat, selBg);
    });
    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() { window->Close(); TestWindow::OpenWidgetsMenu(); });
}

void TestWindow::OpenGroupMoveEditMenu(bool lights, bool lock, bool motor, bool seat, bool bg)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        GetTranslatedText("t_widget_group_move"));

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

    auto ix = window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_x"), &ox, -2000, 4000);
    ix->addBy = 1;
    ix->onOptionChange->Add([apply]() { WidgetUIGlobals::StepApply(&ox, &lox); apply(); });
    auto iy = window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_y"), &oy, -2000, 4000);
    iy->addBy = 1;
    iy->onOptionChange->Add([apply]() { WidgetUIGlobals::StepApply(&oy, &loy); apply(); });
    auto isz = window->AddIntRange(GetTranslatedText("t_seatbelt_widget_size"), &osz, -300, 300);
    isz->addBy = 1;
    isz->onOptionChange->Add([apply]() { WidgetUIGlobals::StepApply(&osz, &losz); apply(); });

    static int stepIdx = 0;
    int vals[6] = {1,5,10,20,50,100};
    stepIdx = 0;
    for (int i=0;i<6;i++) if (vals[i]==WidgetUIGlobals::menuStep) stepIdx=i;
    auto step = window->AddOptions(GetTranslatedText("t_vehicle_widgets_step"));
    step->AddOption("1",0); step->AddOption("5",1); step->AddOption("10",2);
    step->AddOption("20",3); step->AddOption("50",4); step->AddOption("100",5);
    step->SetOptionIndex(stepIdx);
    step->onOptionChange->Add([step](){
        int vals2[6]={1,5,10,20,50,100};
        int v=step->GetCurrentOptionValue();
        if (v>=0&&v<6) WidgetUIGlobals::menuStep=vals2[v];
    });

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() { window->Close(); TestWindow::OpenGroupMoveSelectMenu(); });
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
        GetTranslatedText("t_reanimate_position"));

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

    auto ix = window->AddIntRange("X", &REANIMATE_POS_X_CM, -500, 500);
    ix->addBy = 5;
    ix->onOptionChange->Add([stepFix]() { stepFix(&REANIMATE_POS_X_CM, &lastX); PrevPlaceMedic(); });
    auto iy = window->AddIntRange("Y", &REANIMATE_POS_Y_CM, -500, 500);
    iy->addBy = 5;
    iy->onOptionChange->Add([stepFix]() { stepFix(&REANIMATE_POS_Y_CM, &lastY); PrevPlaceMedic(); });

    auto back = window->AddButton("~y~" + GetTranslatedText("close"));
    back->onClick->Add([window]() {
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
        GetTranslatedText("t_set_police_station"));

    // Sempre "Delegacia nova" primeiro
    {
        auto btn = window->AddButton(GetTranslatedText("t_police_station_new"));
        btn->onClick->Add([window]() {
            window->Close();
            auto base = PoliceBases::GetOrCreatePending();
            TestWindow::OpenDelegaciaEditMenu(base);
        });
    }

    // Escolher a delegacia mais proxima (raio de 100 m, usando o blip como referencia)
    {
        auto btn = window->AddButton(GetTranslatedText("t_police_station_nearest"));
        btn->onClick->Add([window]() {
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
        auto btn = window->AddButton(base->displayName);
        btn->onClick->Add([window, base]() {
            window->Close();
            TestWindow::OpenDelegaciaEditMenu(base);
        });
    }

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        window->Close();
        TestWindow::OpenWindow();
    });
}

void TestWindow::OpenDelegaciaEditMenu(PoliceBase* base)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        base->saved ? base->displayName : GetTranslatedText("t_police_station_new"));

    auto b1 = window->AddButton(GetTranslatedText("t_police_station_blip_btn"));
    b1->onClick->Add([window, base]() {
        window->Close();
        TestWindow::OpenDelegaciaPosMenu(base, 0);
    });

    auto b2 = window->AddButton(GetTranslatedText("t_police_station_partner_btn"));
    b2->onClick->Add([window, base]() {
        window->Close();
        TestWindow::OpenDelegaciaPosMenu(base, 2);
    });

    auto b3 = window->AddButton(GetTranslatedText("t_police_station_prisoner_btn"));
    b3->onClick->Add([window, base]() {
        window->Close();
        TestWindow::OpenDelegaciaPosMenu(base, 1);
    });

    auto iconBtn = window->AddButton(GetTranslatedText("t_icon_btn"));
    iconBtn->onClick->Add([window, base]() {
        window->Close();
        TestWindow::OpenDelegaciaIconMenu(base);
    });

    auto del = window->AddButton(GetTranslatedText("t_police_station_delete"));
    del->onClick->Add([window, base]() {
        window->Close();
        TestWindow::OpenDelegaciaDeleteMenu(base);
    });

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window, base]() {
        PoliceBases::SaveBase(base);
        window->Close();
        TestWindow::OpenDelegaciaListMenu();
    });
}

void TestWindow::OpenDelegaciaDeleteMenu(PoliceBase* base)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth,
        GetTranslatedText("t_police_station_confirm") + " " + (base->saved ? base->displayName : GetTranslatedText("t_police_station_new")));

    auto yes = window->AddButton(GetTranslatedText("t_police_station_yes"));
    yes->onClick->Add([window, base]() {
        window->Close();
        PoliceBases::DeleteBase(base);
        BottomMessage::SetMessage(GetTranslatedText("t_police_station_deleted"), 2000);
        TestWindow::OpenDelegaciaListMenu();
    });

    auto no = window->AddButton(GetTranslatedText("t_police_station_no"));
    no->onClick->Add([window, base]() {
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
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, title);

    // valores mostrados (metros inteiros); o movimento soma a diferenca na posicao real
    static int vx, vy, vz, lx, ly, lz;
    vx = lx = (int)(pos->x + (pos->x >= 0 ? 0.5f : -0.5f));
    vy = ly = (int)(pos->y + (pos->y >= 0 ? 0.5f : -0.5f));
    vz = lz = (int)(pos->z + (pos->z >= 0 ? 0.5f : -0.5f));

    auto ix = window->AddIntRange("X", &vx, -6000, 6000);
    ix->addBy = 1;
    ix->onOptionChange->Add([pos, apply]() { pos->x += (float)(vx - lx); lx = vx; apply(); });

    auto iy = window->AddIntRange("Y", &vy, -6000, 6000);
    iy->addBy = 1;
    iy->onOptionChange->Add([pos, apply]() { pos->y += (float)(vy - ly); ly = vy; apply(); });

    auto iz = window->AddIntRange("Z", &vz, -100, 2000);
    iz->addBy = 1;
    iz->onOptionChange->Add([pos, apply]() { pos->z += (float)(vz - lz); lz = vz; apply(); });

    auto here = window->AddButton(GetTranslatedText("t_police_station_pos_player"));
    here->onClick->Add([pos, apply]() {
        *pos = GetPlayerPosition();
        vx = lx = (int)(pos->x + (pos->x >= 0 ? 0.5f : -0.5f));
        vy = ly = (int)(pos->y + (pos->y >= 0 ? 0.5f : -0.5f));
        vz = lz = (int)(pos->z + (pos->z >= 0 ? 0.5f : -0.5f));
        apply();
        BottomMessage::SetMessage(GetTranslatedText("t_police_station_pos_set"), 1500);
    });

    auto clear = window->AddButton(GetTranslatedText("t_police_station_clear"));
    clear->onClick->Add([pos, apply]() {
        *pos = CVector(0, 0, 0);
        vx = lx = 0; vy = ly = 0; vz = lz = 0;
        apply();
        BottomMessage::SetMessage(GetTranslatedText("t_police_station_pos_cleared"), 1500);
    });

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window, apply, onBack]() {
        apply();
        window->Close();
        onBack();
    });
}

// Escolhe o icone entre os .png de assets/map. current vazio = padrao.
static void OpenIconPickerMenu(const std::string& title, const std::string& current,
                               std::function<void(const std::string&)> onPick, std::function<void()> onBack)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, title);

    auto def = window->AddButton((current.empty() ? "~g~" : "") + GetTranslatedText("t_icon_default"));
    def->onClick->Add([window, onPick, onBack]() {
        window->Close();
        onPick("");
        BottomMessage::SetMessage(GetTranslatedText("t_icon_set"), 1500);
        onBack();
    });

    auto icons = MapIcons::List();
    if (icons.empty())
    {
        auto none = window->AddButton(GetTranslatedText("t_icon_none"));
        none->onClick->Add([]() {});
    }
    for (auto& name : icons)
    {
        auto btn = window->AddButton((name == current ? "~g~" : "") + name);
        btn->onClick->Add([window, name, onPick, onBack]() {
            window->Close();
            onPick(name);
            BottomMessage::SetMessage(GetTranslatedText("t_icon_set"), 1500);
            onBack();
        });
    }

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window, onBack]() {
        window->Close();
        onBack();
    });
}

// Tamanho (%) e "sumir com marcador vermelho" (vale para todos do tipo)
template <class W>
static void AddCircleOptions(W* window, int* scaleVar, int* hideVar, std::function<void()> onChange)
{
    auto size = window->AddIntRange(GetTranslatedText("t_circle_size"), scaleVar, 10, 100);
    size->addBy = 5;
    size->onOptionChange->Add([scaleVar, onChange]() {
        if (*scaleVar < 10) *scaleVar = 10;
        if (*scaleVar > 100) *scaleVar = 100;
        modData->SaveSettings();
        onChange();
    });

    auto hide = window->AddOptions(GetTranslatedText("t_hide_marker"));
    hide->AddOption("Off", 0);
    hide->AddOption("On", 1);
    hide->SetOptionIndex(*hideVar != 0 ? 1 : 0);
    hide->onOptionChange->Add([hide, hideVar, onChange]() {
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

template <class Ops>
static std::string PlaceName(typename Ops::T* b)
{
    return Ops::IsSaved(b) ? b->displayName : Ops::Texts().newName;
}

template <class Ops>
static void OpenPlaceListMenu()
{
    auto t = Ops::Texts();
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, t.listTitle);

    {
        auto btn = window->AddButton(t.newBtn);
        btn->onClick->Add([window]() {
            window->Close();
            OpenPlaceEditMenu<Ops>(Ops::CreatePending());
        });
    }

    // O mais proximo (raio de 100 m, usando o blip como referencia)
    {
        auto btn = window->AddButton(t.nearestBtn);
        btn->onClick->Add([window]() {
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
        auto btn = window->AddButton(b->displayName);
        btn->onClick->Add([window, b]() {
            window->Close();
            OpenPlaceEditMenu<Ops>(b);
        });
    }

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        window->Close();
        TestWindow::OpenWindow();
    });
}

template <class Ops>
static void OpenPlaceEditMenu(typename Ops::T* b)
{
    auto t = Ops::Texts();
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, g_defaultMenuWidth, PlaceName<Ops>(b));

    auto b1 = window->AddButton(t.blipBtn);
    b1->onClick->Add([window, b]() {
        window->Close();
        OpenPlacePosMenu<Ops>(b, true);
    });

    auto b2 = window->AddButton(t.actionBtn);
    b2->onClick->Add([window, b]() {
        window->Close();
        OpenPlacePosMenu<Ops>(b, false);
    });

    auto iconBtn = window->AddButton(GetTranslatedText("t_icon_btn"));
    iconBtn->onClick->Add([window, b]() {
        window->Close();
        OpenPlaceIconMenu<Ops>(b);
    });

    auto del = window->AddButton(GetTranslatedText("t_police_station_delete"));
    del->onClick->Add([window, b]() {
        window->Close();
        OpenPlaceDeleteMenu<Ops>(b);
    });

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window, b]() {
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
        t.deleteTitle + " " + PlaceName<Ops>(b));

    auto yes = window->AddButton(GetTranslatedText("t_police_station_yes"));
    yes->onClick->Add([window, b]() {
        window->Close();
        Ops::Delete(b);
        BottomMessage::SetMessage(Ops::Texts().deletedMsg, 2000);
        OpenPlaceListMenu<Ops>();
    });

    auto no = window->AddButton(GetTranslatedText("t_police_station_no"));
    no->onClick->Add([window, b]() {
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

void TestWindow::OpenHospitalListMenu() { OpenPlaceListMenu<HospitalOps>(); }
void TestWindow::OpenGasStationListMenu() { OpenPlaceListMenu<GasOps>(); }
