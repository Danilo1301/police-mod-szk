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
    { auto g = CreateGroup("arm_p1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/arm_p1.wav")); }
    { auto g = CreateGroup("arm_p2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/arm_p2.wav")); }
    { auto g = CreateGroup("arm_p3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/arm_p3.wav")); }
    { auto g = CreateGroup("arm_p4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/arm_p4.wav")); }
    { auto g = CreateGroup("arm_r1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/arm_r1.wav")); }
    { auto g = CreateGroup("arm_r2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/arm_r2.wav")); }
    { auto g = CreateGroup("arm_r3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/arm_r3.wav")); }
    { auto g = CreateGroup("arm_r4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/arm_r4.wav")); }
    { auto g = CreateGroup("arm_r5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/arm_r5.wav")); }

    // 2. CALMA
    { auto g = CreateGroup("cal_p1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/cal_p1.wav")); }
    { auto g = CreateGroup("cal_p2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/cal_p2.wav")); }
    { auto g = CreateGroup("cal_p3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/cal_p3.wav")); }
    { auto g = CreateGroup("cal_p4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/cal_p4.wav")); }
    { auto g = CreateGroup("cal_r1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/cal_r1.wav")); }
    { auto g = CreateGroup("cal_r2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/cal_r2.wav")); }
    { auto g = CreateGroup("cal_r3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/cal_r3.wav")); }
    { auto g = CreateGroup("cal_r4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/cal_r4.wav")); }
    { auto g = CreateGroup("cal_r5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/cal_r5.wav")); }

    // 3. DOCUMENTOS
    { auto g = CreateGroup("doc_p1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/doc_p1.wav")); }
    { auto g = CreateGroup("doc_p2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/doc_p2.wav")); }
    { auto g = CreateGroup("doc_p3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/doc_p3.wav")); }
    { auto g = CreateGroup("doc_p4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/doc_p4.wav")); }
    { auto g = CreateGroup("doc_r1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/doc_r1.wav")); }
    { auto g = CreateGroup("doc_r2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/doc_r2.wav")); }
    { auto g = CreateGroup("doc_r3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/doc_r3.wav")); }
    { auto g = CreateGroup("doc_r4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/doc_r4.wav")); }
    { auto g = CreateGroup("doc_r5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/doc_r5.wav")); }

    // 4. DROGAS
    { auto g = CreateGroup("drg_p1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drg_p1.wav")); }
    { auto g = CreateGroup("drg_p2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drg_p2.wav")); }
    { auto g = CreateGroup("drg_p3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drg_p3.wav")); }
    { auto g = CreateGroup("drg_p4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drg_p4.wav")); }
    { auto g = CreateGroup("drg_r1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drg_r1.wav")); }
    { auto g = CreateGroup("drg_r2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drg_r2.wav")); }
    { auto g = CreateGroup("drg_r3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drg_r3.wav")); }
    { auto g = CreateGroup("drg_r4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drg_r4.wav")); }
    { auto g = CreateGroup("drg_r5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/drg_r5.wav")); }

    // 5. ESTAVA INDO ONDE
    { auto g = CreateGroup("eio_p1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/eio_p1.wav")); }
    { auto g = CreateGroup("eio_p2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/eio_p2.wav")); }
    { auto g = CreateGroup("eio_p3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/eio_p3.wav")); }
    { auto g = CreateGroup("eio_r1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/eio_r1.wav")); }
    { auto g = CreateGroup("eio_r2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/eio_r2.wav")); }
    { auto g = CreateGroup("eio_r3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/eio_r3.wav")); }
    
    // 6. MORADIA
    { auto g = CreateGroup("mor_p1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mor_p1.wav")); }
    { auto g = CreateGroup("mor_p2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mor_p2.wav")); }
    { auto g = CreateGroup("mor_p3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mor_p3.wav")); }
    { auto g = CreateGroup("mor_p4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mor_p4.wav")); }
    { auto g = CreateGroup("mor_r1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mor_r1.wav")); }
    { auto g = CreateGroup("mor_r2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mor_r2.wav")); }
    { auto g = CreateGroup("mor_r3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mor_r3.wav")); }
    { auto g = CreateGroup("mor_r4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mor_r4.wav")); }
    { auto g = CreateGroup("mor_r5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mor_r5.wav")); }

    // 7. MOTIVO ABORDAGEM
    { auto g = CreateGroup("mt_p1");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mt_p1.wav")); }
    { auto g = CreateGroup("mt_p2");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mt_p2.wav")); }
    { auto g = CreateGroup("mt_p3");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mt_p3.wav")); }
    { auto g = CreateGroup("mt_p4");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mt_p4.wav")); }
    { auto g = CreateGroup("mt_r1");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mt_r1.wav")); }
    { auto g = CreateGroup("mt_r2");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mt_r2.wav")); }
    { auto g = CreateGroup("mt_r3");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mt_r3.wav")); }
    { auto g = CreateGroup("mt_r4");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/mt_r4.wav")); }

    // 8. O QUE ESTÁ FAZENDO
    { auto g = CreateGroup("oq_p1");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/oq_p1.wav")); }
    { auto g = CreateGroup("oq_p2");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/oq_p2.wav")); }
    { auto g = CreateGroup("oq_p3");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/oq_p3.wav")); }
    { auto g = CreateGroup("oq_p4");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/oq_p4.wav")); }
    { auto g = CreateGroup("oq_r1");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/oq_r1.wav")); }
    { auto g = CreateGroup("oq_r2");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/oq_r2.wav")); }
    { auto g = CreateGroup("oq_r3");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/oq_r3.wav")); }
    { auto g = CreateGroup("oq_r4");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/oq_r4.wav")); }
    { auto g = CreateGroup("oq_r5");  g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/oq_r5.wav")); }

    // 9. PASSAGEM
    { auto g = CreateGroup("pas_p1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/pas_p1.wav")); }
    { auto g = CreateGroup("pas_p2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/pas_p2.wav")); }
    { auto g = CreateGroup("pas_p3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/pas_p3.wav")); }
    { auto g = CreateGroup("pas_p4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/pas_p4.wav")); }
    { auto g = CreateGroup("pas_r1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/pas_r1.wav")); }
    { auto g = CreateGroup("pas_r2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/pas_r2.wav")); }
    { auto g = CreateGroup("pas_r3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/pas_r3.wav")); }
    { auto g = CreateGroup("pas_r4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/pas_r4.wav")); }
    { auto g = CreateGroup("pas_r5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/pas_r5.wav")); }

    // 10. TRABALHO
    { auto g = CreateGroup("trab_p1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/trab_p1.wav")); }
    { auto g = CreateGroup("trab_p2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/trab_p2.wav")); }
    { auto g = CreateGroup("trab_p3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/trab_p3.wav")); }
    { auto g = CreateGroup("trab_p4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/trab_p4.wav")); }
    { auto g = CreateGroup("trab_r1"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/trab_r1.wav")); }
    { auto g = CreateGroup("trab_r2"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/trab_r2.wav")); }
    { auto g = CreateGroup("trab_r3"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/trab_r3.wav")); }
    { auto g = CreateGroup("trab_r4"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/trab_r4.wav")); }
    { auto g = CreateGroup("trab_r5"); g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/officer/trab_r5.wav")); }
   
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
    // Nomes N00..N101 SEMPRE (nao depende de GetNameAudioCount — log: Group not find N87)
    {
        for (int i = 0; i <= 101; ++i)
        {
            char buf[16];
            snprintf(buf, sizeof(buf), "N%02d", i);
            auto g = CreateGroup(std::string(buf));
            if (g)
                g->FindAndLoadAudioVariants(modData->GetFileFromAssets(std::string("audios/nomes/") + buf + ".wav"));
        }
        { auto g = CreateGroup("mandado_sim"); if (g) g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/nomes/mandado_sim.wav")); }
        { auto g = CreateGroup("mandado_nao"); if (g) g->FindAndLoadAudioVariants(modData->GetFileFromAssets("audios/nomes/mandado_nao.wav")); }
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
