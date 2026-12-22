#include "VoiceSettings.h"
#include "Names.h"
#include "AudioCollection.h"

#include "CleoFunctions.h"

std::map<std::string, AudioVariationGroup*> g_audioGroups;

IAudio* g_currentVoiceAudio = nullptr;

void AudioCollection::Initialize()
{
    const bool IN_3D = true;

    {
        auto group = audioPulloverCar = CreateGroup("pull_over_vehicle");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/pull_over_vehicle.wav"));
    }

    {
        auto group = audioPulloverPed = CreateGroup("pull_over_ped");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/pull_over_ped.wav"));
    }

    {
        auto group = audioAcceptCallout = CreateGroup("accept_callout");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/accept_callout.wav"));
    }


    {
        auto group = audioFreePed = CreateGroup("free_ped");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/all_clear.wav"));
    }

    {
        auto group = audioAskRG = CreateGroup("ask_rg");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/ask_rg.wav"));
    }
    
    {
        auto group = audioAskCNH = CreateGroup("ask_cnh");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/ask_cnh.wav"));
    }

    {
        auto group = audioAskCRLV = CreateGroup("ask_crlv");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/ask_crlv.wav"));
    }

    {
        auto group = audioExitVehicleHandsUp = CreateGroup("exit_vehicle_hands_up");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/exit_vehicle_hands_up.wav"));
    }
        // --- GRUPOS DE ÁUDIO DO DIÁLOGO (PARTE 1) ---

    // 1. ARMA
    { auto g = CreateGroup("weapon_q1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/weapon_q1.wav")); }
    { auto g = CreateGroup("weapon_q2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/weapon_q2.wav")); }
    { auto g = CreateGroup("weapon_q3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/weapon_q3.wav")); }
    { auto g = CreateGroup("weapon_q4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/weapon_q4.wav")); }
    { auto g = CreateGroup("weapon_a1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/weapon_a1.wav")); }
    { auto g = CreateGroup("weapon_a2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/weapon_a2.wav")); }
    { auto g = CreateGroup("weapon_a3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/weapon_a3.wav")); }
    { auto g = CreateGroup("weapon_a4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/weapon_a4.wav")); }
    { auto g = CreateGroup("weapon_a5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/weapon_a5.wav")); }

    // 2. CALMA
    { auto g = CreateGroup("calm_down_q1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/calm_down_q1.wav")); }
    { auto g = CreateGroup("calm_down_q2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/calm_down_q2.wav")); }
    { auto g = CreateGroup("calm_down_q3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/calm_down_q3.wav")); }
    { auto g = CreateGroup("calm_down_q4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/calm_down_q4.wav")); }
    { auto g = CreateGroup("calm_down_a1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/calm_down_a1.wav")); }
    { auto g = CreateGroup("calm_down_a2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/calm_down_a2.wav")); }
    { auto g = CreateGroup("calm_down_a3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/calm_down_a3.wav")); }
    { auto g = CreateGroup("calm_down_a4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/calm_down_a4.wav")); }
    { auto g = CreateGroup("calm_down_a5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/calm_down_a5.wav")); }

    // 3. DOCUMENTOS
    { auto g = CreateGroup("documents_q1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/documents_q1.wav")); }
    { auto g = CreateGroup("documents_q2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/documents_q2.wav")); }
    { auto g = CreateGroup("documents_q3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/documents_q3.wav")); }
    { auto g = CreateGroup("documents_q4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/documents_q4.wav")); }
    { auto g = CreateGroup("documents_a1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/documents_a1.wav")); }
    { auto g = CreateGroup("documents_a2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/documents_a2.wav")); }
    { auto g = CreateGroup("documents_a3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/documents_a3.wav")); }
    { auto g = CreateGroup("documents_a4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/documents_a4.wav")); }
    { auto g = CreateGroup("documents_a5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/documents_a5.wav")); }

    // 4. DROGAS
    { auto g = CreateGroup("drugs_q1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drugs_q1.wav")); }
    { auto g = CreateGroup("drugs_q2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drugs_q2.wav")); }
    { auto g = CreateGroup("drugs_q3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drugs_q3.wav")); }
    { auto g = CreateGroup("drugs_q4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drugs_q4.wav")); }
    { auto g = CreateGroup("drugs_a1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drugs_a1.wav")); }
    { auto g = CreateGroup("drugs_a2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drugs_a2.wav")); }
    { auto g = CreateGroup("drugs_a3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drugs_a3.wav")); }
    { auto g = CreateGroup("drugs_a4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drugs_a4.wav")); }
    { auto g = CreateGroup("drugs_a5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drugs_a5.wav")); }

    // 5. ESTAVA INDO ONDE
    { auto g = CreateGroup("where_going_q1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/where_going_q1.wav")); }
    { auto g = CreateGroup("where_going_q2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/where_going_q2.wav")); }
    { auto g = CreateGroup("where_going_q3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/where_going_q3.wav")); }
    { auto g = CreateGroup("where_going_a1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/where_going_a1.wav")); }
    { auto g = CreateGroup("where_going_a2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/where_going_a2.wav")); }
    { auto g = CreateGroup("where_going_a3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/where_going_a3.wav")); }
    
    // 6. MORADIA
    { auto g = CreateGroup("residence_q1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/residence_q1.wav")); }
    { auto g = CreateGroup("residence_q2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/residence_q2.wav")); }
    { auto g = CreateGroup("residence_q3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/residence_q3.wav")); }
    { auto g = CreateGroup("residence_q4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/residence_q4.wav")); }
    { auto g = CreateGroup("residence_a1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/residence_a1.wav")); }
    { auto g = CreateGroup("residence_a2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/residence_a2.wav")); }
    { auto g = CreateGroup("residence_a3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/residence_a3.wav")); }
    { auto g = CreateGroup("residence_a4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/residence_a4.wav")); }
    { auto g = CreateGroup("residence_a5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/residence_a5.wav")); }

    // 7. MOTIVO ABORDAGEM
    { auto g = CreateGroup("stop_reason_q1");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/stop_reason_q1.wav")); }
    { auto g = CreateGroup("stop_reason_q2");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/stop_reason_q2.wav")); }
    { auto g = CreateGroup("stop_reason_q3");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/stop_reason_q3.wav")); }
    { auto g = CreateGroup("stop_reason_q4");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/stop_reason_q4.wav")); }
    { auto g = CreateGroup("stop_reason_a1");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/stop_reason_a1.wav")); }
    { auto g = CreateGroup("stop_reason_a2");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/stop_reason_a2.wav")); }
    { auto g = CreateGroup("stop_reason_a3");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/stop_reason_a3.wav")); }
    { auto g = CreateGroup("stop_reason_a4");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/stop_reason_a4.wav")); }

    // 8. O QUE ESTÁ FAZENDO
    { auto g = CreateGroup("what_doing_q1");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/what_doing_q1.wav")); }
    { auto g = CreateGroup("what_doing_q2");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/what_doing_q2.wav")); }
    { auto g = CreateGroup("what_doing_q3");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/what_doing_q3.wav")); }
    { auto g = CreateGroup("what_doing_q4");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/what_doing_q4.wav")); }
    { auto g = CreateGroup("what_doing_a1");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/what_doing_a1.wav")); }
    { auto g = CreateGroup("what_doing_a2");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/what_doing_a2.wav")); }
    { auto g = CreateGroup("what_doing_a3");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/what_doing_a3.wav")); }
    { auto g = CreateGroup("what_doing_a4");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/what_doing_a4.wav")); }
    { auto g = CreateGroup("what_doing_a5");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/what_doing_a5.wav")); }

    // 9. PASSAGEM
    { auto g = CreateGroup("record_q1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/record_q1.wav")); }
    { auto g = CreateGroup("record_q2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/record_q2.wav")); }
    { auto g = CreateGroup("record_q3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/record_q3.wav")); }
    { auto g = CreateGroup("record_q4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/record_q4.wav")); }
    { auto g = CreateGroup("record_a1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/record_a1.wav")); }
    { auto g = CreateGroup("record_a2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/record_a2.wav")); }
    { auto g = CreateGroup("record_a3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/record_a3.wav")); }
    { auto g = CreateGroup("record_a4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/record_a4.wav")); }
    { auto g = CreateGroup("record_a5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/record_a5.wav")); }

    // 10. TRABALHO
    { auto g = CreateGroup("work_q1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/work_q1.wav")); }
    { auto g = CreateGroup("work_q2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/work_q2.wav")); }
    { auto g = CreateGroup("work_q3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/work_q3.wav")); }
    { auto g = CreateGroup("work_q4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/work_q4.wav")); }
    { auto g = CreateGroup("work_a1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/work_a1.wav")); }
    { auto g = CreateGroup("work_a2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/work_a2.wav")); }
    { auto g = CreateGroup("work_a3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/work_a3.wav")); }
    { auto g = CreateGroup("work_a4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/work_a4.wav")); }
    { auto g = CreateGroup("work_a5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/work_a5.wav")); }
   
    {
        auto group = audioPlateCheck = CreateGroup("plate_check");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/license_plate_check.wav"));
    }
    {
        audioPlateStolen = CreateGroup("plate_stolen");
        audioPlateStolen->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/plate_stolen.wav"));
    }
    {
        audioPlateClear = CreateGroup("plate_clear");
        audioPlateClear->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/plate_clear.wav"));
    }
    {
        audioRGWanted = CreateGroup("rg_wanted");
        audioRGWanted->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/audioRGWanted.wav"));
    }
    {
        audioRGClear = CreateGroup("rg_clear");
        audioRGClear->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/audioRGClear.wav"));
    }
    
    for (char c = 'a'; c <= 'z'; ++c)
    {
        std::string charStr(1, c);
        std::string upperStr(1, std::toupper(c));
        auto group = CreateGroup("char_" + charStr);
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/letters/STP_" + upperStr + ".wav"));
    }
    for (int i = 0; i <= 9; ++i)
    {
        std::string numStr = std::to_string(i);
        auto group = CreateGroup("num_" + numStr);
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/numbers/STP_" + numStr + ".wav"));
    }
    // Audio do nome: assets/audios/names/<nome como esta no male.txt/female.txt>.wav
    {
        for (const std::string& name : Names::GetAllNames())
        {
            auto g = CreateGroup("name_" + name);
            if (g)
                g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/names/" + name + ".wav"));
        }
        { auto g = CreateGroup("warrant_yes"); if (g) g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/names/warrant_yes.wav")); }
        { auto g = CreateGroup("warrant_no"); if (g) g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/names/warrant_no.wav")); }
        for (int i = 1; i <= 5; ++i) {
            auto g = CreateGroup("ped_stop_" + std::to_string(i));
            if (g) g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/ped/ped_stop_" + std::to_string(i) + ".wav"));
        }
        for (int i = 1; i <= 3; ++i) {
            auto g = CreateGroup("ped_flee_" + std::to_string(i));
            if (g) g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/ped/ped_flee_" + std::to_string(i) + ".wav"));
        }
        for (int i = 1; i <= 5; ++i) {
            auto g = CreateGroup("ped_surrender_" + std::to_string(i));
            if (g) g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/ped/ped_surrender_" + std::to_string(i) + ".wav"));
        }
    }


    {
        auto group = audioRequestBackup = CreateGroup("request_backup");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/request_backup.wav"));
    }

    {
        auto group = audioRequestAmbulance = CreateGroup("request_ambulance");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/request_ambulance.wav"));

        group = audioRequestIML = CreateGroup("request_iml");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/request_iml.wav"));

        group = audioHandcuff = CreateGroup("handcuff");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/handcuff.wav"));
    }

    {
        auto group = audioCalloutATM = CreateGroup("callout_atm");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/atm.wav"), IN_3D);
    }

    {
        auto group = audioCalloutStolenCar = CreateGroup("callout_stolen_car");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/stolen_car.wav"), IN_3D);
    }

    {
        // Pursuit in progress — opcional: assets/audios/callouts/pursuit.wav (+ variantes)
        // Se nao existir, grupo vazio — sem crash (GetRandomAudio retorna nullptr)
        auto group = audioCalloutPursuit = CreateGroup("callout_pursuit");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/pursuit.wav"), IN_3D);
    }

    {
        // NOVO: so para "veiculo roubado na regiao" (NearbyStolenSystem)
        // Arquivo: assets/audios/callouts/stolen_car_nearby.wav (+ variantes 2,3...)
        // Se nao existir, grupo vazio — sem crash
        auto group = audioCalloutStolenNearby = CreateGroup("callout_stolen_car_nearby");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/stolen_car_nearby.wav"), IN_3D);
    }

    {
        auto group = audioCalloutDrugDealer = CreateGroup("drug_dealer");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/drug_dealer.wav"), IN_3D);
    }

    {
        // Base: kidnapping_report.wav  |  variantes: kidnapping_report2.wav, kidnapping_report3.wav...
        auto group = audioCalloutKidnap = CreateGroup("kidnapping_report");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/kidnapping_report.wav"), IN_3D);
    }

    {
        // Base: home_invasion.wav  |  variantes: home_invasion2.wav, home_invasion3.wav...
        auto group = audioCalloutHomeInvasion = CreateGroup("home_invasion");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/home_invasion.wav"), IN_3D);
    }

    {
        // Base: bank_robbery.wav  |  variantes: bank_robbery2.wav...
        auto group = audioCalloutBankRobbery = CreateGroup("bank_robbery");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/bank_robbery.wav"), IN_3D);
    }

    {
        // Base: armored_car_robbery.wav | variantes armored_car_robbery2.wav...
        auto group = audioCalloutArmoredCar = CreateGroup("armored_car_robbery");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/armored_car_robbery.wav"), IN_3D);
    }

    {
        // Base: wanted_search.wav | variantes wanted_search2.wav...
        auto group = audioCalloutWantedSearch = CreateGroup("wanted_search");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/wanted_search.wav"), IN_3D);
    }

    {
        auto group = audioCalloutShootout = CreateGroup("shootout");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/shootout.wav"), IN_3D);
    }

    {
        auto group = audioCalloutFavelaShootout = CreateGroup("favela_shootout");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/favela_shootout.wav"), IN_3D);
    }

    {
        // Ocorrencia resgate / vitima ferida — opcional (sem arquivos = silencio)
        auto group = audioCalloutInjuredVictim = CreateGroup("callout_injured_victim");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/injured_victim.wav"), IN_3D);
    }
    

    {
        // Ocorrencia veiculo abandonado — opcional (sem arquivo = silencio, sem crash)
        auto group = audioCalloutAbandonedCar = CreateGroup("callout_abandoned_car");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/abandoned_car.wav"), IN_3D);
    }

    {
        // Ocorrencia individuo agredindo pessoas — opcional (sem arquivo = silencio, sem crash)
        auto group = audioCalloutDispute = CreateGroup("callout_dispute");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/dispute.wav"), IN_3D);
        {
            auto group = audioCalloutTransferCustody = CreateGroup("callout_transfer_custody");
            group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/callout_transfer_custody.wav"));
        }
    }

    {
        // Ocorrencia emboscada a viatura — opcional (sem arquivo = silencio, sem crash)
        auto group = audioCalloutAmbushPoliceCar = CreateGroup("callout_ambush_police_car");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/ambush_police_car.wav"), IN_3D);
    }

    {
        // Arquivo para a ocorrencia da Policia Cientifica: assets/audios/callouts/police_scientific.wav
        auto group = audioCalloutScientificPolice = CreateGroup("police_scientific");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/police_scientific.wav"), IN_3D);

        // Arquivo para a ocorrencia de Bombeiros: assets/audios/callouts/car_fire.wav
        group = audioCalloutCarFire = CreateGroup("car_fire");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/callouts/car_fire.wav"), IN_3D);
    }
    

    {
        auto group = audioRequestTowTruck = CreateGroup("request_tow_truck");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/request_tow_truck.wav"));
    }

    // Opcionais — se o wav nao existir, grupo fica vazio e nao crasha
    {
        auto group = audioRequestFirefighters = CreateGroup("request_firefighters");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/request_firefighters.wav"));
    }
    {
        auto group = audioRequestTransport = CreateGroup("request_transport");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/request_transport.wav"));
    }
    {
        auto group = audioTransportTakeSuspect = CreateGroup("transport_take_suspect");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/transport_take_suspect.wav"));
    }

    {
        auto group = audioMoveVehicleToRight = CreateGroup("ask_to_move_vehicle_to_his_right");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/ask_to_move_vehicle_to_his_right.wav"));
    }

    {
        auto group = audioPutHandsBehind = CreateGroup("put_hands_behind");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/put_hands_behind.wav"));
    }

    {
        auto group = audioPutHandsHead = CreateGroup("put_hands_on_head");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/put_hands_on_head.wav"));
    }

    {
        // Opcional — se nao tiver o wav, nao crasha
        auto group = audioLieDown = CreateGroup("lie_down");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/lie_down.wav"));
    }
    // Gasoline — mesmo som para abastecimento de veículos e aeronaves.
    // Opcional: se o WAV não existir, o grupo fica vazio e não causa crash.
    {
        auto group = audioGasolineRefueling = CreateGroup("gasoline_refueling");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/gasoline/refueling.wav"));
    }

    // Gasoline Heli — aviso de combustível na reserva.
    // Opcional: se o WAV não existir, o grupo fica vazio e não causa crash.
    {
        auto group = audioGasolineHeliReserve = CreateGroup("gasoline_heli_reserve");
        group->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/gasoline/heli_reserve.wav"));
    }
}

AudioVariationGroup* AudioCollection::CreateGroup(std::string key)
{
    auto group = new AudioVariationGroup();

    g_audioGroups[key] = group;

    return group;
}

AudioVariationGroup* AudioCollection::GetGroup(std::string key)
{
    auto it = g_audioGroups.find(key);
    if (it != g_audioGroups.end())
        return it->second;

    fileLog->Error("[AudioCollection] Group not find: " + key);
    return nullptr;
}

void AudioCollection::PlayAsVoice(AudioVariationGroup* group)
{
    if (!group)
        return;
    if (!VoiceSettings::Request())
        return;
    auto audio = group->PlayRandom();
    g_currentVoiceAudio = audio;
}

void AudioCollection::PlayAsVoice(AudioVariationGroup* group, std::function<void()> callback)
{
    PlayAsVoice(group);
    if (!g_currentVoiceAudio)
    {
        if (callback) callback();
        return;
    }
    WaitForAudioFinish(g_currentVoiceAudio, [callback]() {
        if (callback) callback();
    });
}

void WaitForAudioFinish(IAudio* audio, std::function<void()> callback)
{
    // Sem audio: nao crasha; segue o callback (evita SIGSEGV em verificar veiculo)
    if (!audio)
    {
        if (callback) callback();
        return;
    }

    // So considera terminado DEPOIS de ter visto tocando (Finished() true cedo cortava o audio)
    auto seenPlaying = std::make_shared<bool>(false);
    auto ticks = std::make_shared<int>(0);

    CleoFunctions::AddWaitForFunction("wait_audio", [audio, seenPlaying, ticks]() {
        (*ticks)++;
        try {
            if (!audio->Finished())
            {
                *seenPlaying = true;
                return false;
            }
        } catch (...) {
            return true;
        }
        if (*seenPlaying)
            return true;
        if (*ticks > 180)
            return true;
        return false;
    }, [callback]() {
        if (callback) callback();
    });
}
