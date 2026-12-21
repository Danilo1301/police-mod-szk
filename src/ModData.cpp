#include "FuelAttendant.h"
#include "Partners.h"
#include "ModData.h"
#include "callouts/FarCalloutPoint.h"
#include "VoiceSettings.h"

#include "pch.h"

#include <mod/amlmod.h>
#include <sys/stat.h>
#include "IniReaderWriter.hpp"
#include <fstream>

#include "Callouts.h"

ModData::ModData(std::string folderName)
{
    std::string dataRootPath = aml->GetAndroidDataRootPath();
    this->modFolderName = folderName;

    // Pasta do mod em mods/data (nova)
    CreateFolder(dataRootPath + "/mods/data/" + folderName + "/");
    CreateFolder(dataRootPath + "/mods/data/logs/");

    this->modFolderPath = dataRootPath + "/mods/data/" + folderName + "/";
}

std::string ModData::GetFileFromAssets(const std::string& localPath)
{
    return GetFile(std::string("assets/") + localPath);
}

std::string ModData::GetFile(const std::string& localPath)
{
    // Prefer mods/data; se arquivo nao existir, tenta mods_data (instalacao antiga)
    std::string dataRootPath = aml->GetAndroidDataRootPath();
    std::string p1 = modFolderPath + "/" + localPath;
    if (file_exists(p1)) return p1;
    std::string p2 = dataRootPath + "/mods/mods_data/" + modFolderName + "/" + localPath;
    if (file_exists(p2)) return p2;
    return p1;
}

std::string ModData::GetFileFromMenuSZK(const std::string& localPath)
{
    // CRITICO para widgets: widget_background1.png fica no menuSZK.
    // Preferir mods_data (onde o menu costuma estar e onde o 64v2 funciona).
    // Depois mods/data se o menu novo estiver la.
    std::string dataRootPath = aml->GetAndroidDataRootPath();
    std::string pOld = dataRootPath + "/mods/mods_data/menuSZK/" + localPath;
    std::string pNew = dataRootPath + "/mods/data/menuSZK/" + localPath;
    if (file_exists(pOld)) return pOld;
    if (file_exists(pNew)) return pNew;
    // Default: caminho antigo (mesmo do 64v2) — evita fundo preto se file_exists falhar
    return pOld;
}

void ModData::LoadSettings()
{
    auto pathSettings = GetFile("settings.ini");

    // Se nao existe, cria com defaults
    if(!file_exists(pathSettings))
    {
        SaveSettings();
        return;
    }

    IniReaderWriter ini;
    ini.LoadFromFile(pathSettings);

    // Garante que novas opcoes de [resgate] aparecam automaticamente no settings.ini existente.
    {
        std::ifstream in(pathSettings);
        std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const std::string key = "chance_of_reanimate_success";
        if (content.find(key) == std::string::npos)
        {
            std::vector<std::string> lines;
            std::istringstream iss(content);
            std::string line;
            bool inResgate = false, inserted = false, foundResgate = false;
            while (std::getline(iss, line))
            {
                if (!line.empty() && line.front() == '[' && line.back() == ']')
                {
                    if (inResgate && !inserted)
                    {
                        lines.push_back("chance_of_reanimate_success = 1.000");
                        inserted = true;
                    }
                    inResgate = (line == "[resgate]");
                    if (inResgate) foundResgate = true;
                }
                lines.push_back(line);
            }
            if (inResgate && !inserted)
            {
                lines.push_back("chance_of_reanimate_success = 1.000");
                inserted = true;
            }
            if (!foundResgate)
            {
                if (!lines.empty() && !lines.back().empty()) lines.push_back("");
                lines.push_back("[resgate]");
                lines.push_back("chance_of_reanimate_success = 1.000");
            }
            std::ofstream out(pathSettings, std::ios::trunc);
            for (size_t i = 0; i < lines.size(); ++i)
                out << lines[i] << "\n";
        }
    }

    CHASE_VEHICLE_MAX_SPEED = ini.GetInt("settings", "chase_vehicle_max_speed", CHASE_VEHICLE_MAX_SPEED);
    CHASE_POLICE_MAX_SPEED = ini.GetInt("settings", "chase_police_max_speed", CHASE_POLICE_MAX_SPEED);
    CHASE_MIN_TIME_TO_SURRENDER = ini.GetInt("settings", "chase_minimum_time_to_surrender", CHASE_MIN_TIME_TO_SURRENDER);
    AUTO_BACKUP_ENABLED = ini.GetInt("settings", "auto_backup_enabled", AUTO_BACKUP_ENABLED);
    HELI_MESSAGES_ENABLED = ini.GetInt("settings", "heli_messages", HELI_MESSAGES_ENABLED);
    if (HELI_MESSAGES_ENABLED != 0) HELI_MESSAGES_ENABLED = 1;
    QTH_PRIORITY_ENABLED = ini.GetInt("settings", "qth_priority_enabled", QTH_PRIORITY_ENABLED);
    if (QTH_PRIORITY_ENABLED != 0) QTH_PRIORITY_ENABLED = 1;
    {
        QTH_PRIORITY_UNITS.clear();
        std::string list = ini.Get("settings", "qth_priority_units", "");
        size_t startPos = 0;
        while (startPos <= list.size())
        {
            size_t sep = list.find('|', startPos);
            std::string item = list.substr(startPos, sep == std::string::npos ? std::string::npos : sep - startPos);
            if (!item.empty()) QTH_PRIORITY_UNITS.push_back(item);
            if (sep == std::string::npos) break;
            startPos = sep + 1;
        }
    }
    TRANSPORT_STOP_DISTANCE = ini.GetInt("settings", "transport_stop_distance", TRANSPORT_STOP_DISTANCE);
    if (TRANSPORT_STOP_DISTANCE != 3 && TRANSPORT_STOP_DISTANCE != 5 && TRANSPORT_STOP_DISTANCE != 7 && TRANSPORT_STOP_DISTANCE != 10)
        TRANSPORT_STOP_DISTANCE = 0; // qualquer outro valor = Padrao
    SILENCE_VEHICLE_CHECK_VOICE = ini.GetInt("settings", "silence_vehicle_check_voice", SILENCE_VEHICLE_CHECK_VOICE);
    VoiceSettings::Load(ini);
    REANIMATE_POS_X_CM = ini.GetInt("settings", "reanimate_pos_x_cm", REANIMATE_POS_X_CM);
    REANIMATE_POS_Y_CM = ini.GetInt("settings", "reanimate_pos_y_cm", REANIMATE_POS_Y_CM);
    if (REANIMATE_POS_X_CM < -500 || REANIMATE_POS_X_CM > 500) REANIMATE_POS_X_CM = 0;
    if (REANIMATE_POS_Y_CM < -500 || REANIMATE_POS_Y_CM > 500) REANIMATE_POS_Y_CM = -100;
    SHOW_RUN_STOP_MESSAGES = ini.GetInt("settings", "show_run_stop_messages", SHOW_RUN_STOP_MESSAGES);
    if (SHOW_RUN_STOP_MESSAGES != 0) SHOW_RUN_STOP_MESSAGES = 1;
    SHOW_SCREEN_MESSAGES = ini.GetInt("settings", "show_screen_messages", SHOW_SCREEN_MESSAGES);
    if (SHOW_SCREEN_MESSAGES != 0) SHOW_SCREEN_MESSAGES = 1;
    GPS_AUTO_ROUTE_ENABLED = ini.GetInt("settings", "gps_auto_ocorrencia", GPS_AUTO_ROUTE_ENABLED);
    if (GPS_AUTO_ROUTE_ENABLED < 0 || GPS_AUTO_ROUTE_ENABLED > 2) GPS_AUTO_ROUTE_ENABLED = 0;
    GPS_MISSION_R = ini.GetInt("settings", "gps_missao_r", GPS_MISSION_R);
    GPS_MISSION_G = ini.GetInt("settings", "gps_missao_g", GPS_MISSION_G);
    GPS_MISSION_B = ini.GetInt("settings", "gps_missao_b", GPS_MISSION_B);
    GPS_MISSION_A = ini.GetInt("settings", "gps_missao_a", GPS_MISSION_A);
    auto clamp255 = [](int& v) { if (v < 0) v = 0; if (v > 255) v = 255; };
    clamp255(GPS_MISSION_R); clamp255(GPS_MISSION_G); clamp255(GPS_MISSION_B); clamp255(GPS_MISSION_A);
    if (SILENCE_VEHICLE_CHECK_VOICE != 0) SILENCE_VEHICLE_CHECK_VOICE = 1;
    if (AUTO_BACKUP_ENABLED != 0) AUTO_BACKUP_ENABLED = 1;
    g_secondsBetweenCallouts = ini.GetInt("settings", "seconds_between_callouts", g_secondsBetweenCallouts);
    CREATE_INJURED_PED = ini.GetBool("settings", "create_injured_ped", CREATE_INJURED_PED);
    g_partnerAutoAimEnabled = ini.GetBool("partners", "auto_mira", g_partnerAutoAimEnabled);
    g_partnerIdleArmedEnabled = ini.GetBool("partners", "idle_armado", g_partnerIdleArmedEnabled);
    g_partnerAutoApproachEnabled = ini.GetBool("partners", "auto_abordagem", g_partnerAutoApproachEnabled);
    {
        static const char* aaNames[AA_COUNT] = { "revista", "rg", "cnh", "conversa" };
        for (int i = 0; i < AA_COUNT; i++)
        {
            g_autoApproachOrder[i] = ini.GetInt("auto_abordagem", std::string(aaNames[i]) + "_ordem", g_autoApproachOrder[i]);
            g_autoApproachDelaySec[i] = ini.GetInt("auto_abordagem", std::string(aaNames[i]) + "_tempo", g_autoApproachDelaySec[i]);
            if (g_autoApproachOrder[i] < 0) g_autoApproachOrder[i] = 0;
            if (g_autoApproachOrder[i] > 5) g_autoApproachOrder[i] = 5;
            if (g_autoApproachDelaySec[i] < 0) g_autoApproachDelaySec[i] = 0;
            if (g_autoApproachDelaySec[i] > 60) g_autoApproachDelaySec[i] = 60;
        }
    }
    g_partnerSavedSkinId = ini.GetInt("partners", "skin_ped_id", g_partnerSavedSkinId);
    g_partnerSavedSkinIndex = ini.GetInt("partners", "skin_index", g_partnerSavedSkinIndex);
    g_partnerAssignRolesEnabled = ini.GetBool("partners", "atribuir_funcao", g_partnerAssignRolesEnabled);
    {
        // V162: motorista_funcao = 0 (desligado) ou 2/3/4; motorista_selecao = qual parceiro dirige (P2/P3/P4)
        const int savedRole = ini.GetInt("partners", "motorista_funcao", g_partnerDriverRole);
        const bool drvOn = savedRole >= 2 && savedRole <= 4;
        g_partnerDriverPick = ini.GetInt("partners", "motorista_selecao", drvOn ? savedRole : 2);
        if (g_partnerDriverPick < 2 || g_partnerDriverPick > 4) g_partnerDriverPick = 2;
        g_partnerDriverRole = drvOn ? g_partnerDriverPick : 0;
    }
    g_partnerDriverMode = ini.GetInt("partners", "motorista_modo", g_partnerDriverMode);
    if (g_partnerDriverMode < 0 || g_partnerDriverMode > 2) g_partnerDriverMode = 0;     // V139: 0 = IA, 1 = jogador, 2 = ambos
    g_partnerManualMethod = ini.GetInt("partners", "manual_metodo", 1);                  // V176: 0 parado, 1 padrao, 2 IA guiada, 3 dois motoristas
    if (g_partnerManualMethod < 0 || g_partnerManualMethod > 3) g_partnerManualMethod = 1;
    g_partnerNoAutoEnter = ini.GetBool("partners", "desativar_entrada_auto", false);   // V138
    {
        // V230: parceiro_agressivo_modo: 0 = Off, 1 = On, 2 = On task (se nao existir, vale o antigo parceiro_agressivo)
        const bool oldOn = ini.GetBool("partners", "parceiro_agressivo", false);   // V220: padrao OFF
        int aggrMode = ini.GetInt("partners", "parceiro_agressivo_modo", oldOn ? 1 : 0);
        if (aggrMode < 0 || aggrMode > 2) aggrMode = 0;
        g_partnerAggressive = (aggrMode == 1);
        g_partnerAggressiveTask = (aggrMode == 2);
    }
    FuelAttendant::LoadSettings(ini);   // V233: [settings_extras]
    g_partnerSavedWeaponId = ini.GetInt("partners", "arma_parceiro_id", 22);       // V230: ultima arma escolhida (22 = 9mm)
    g_partnerEnterBtnDrives = ini.GetBool("partners", "entrar_btn_dirige", false);      // V139
    g_partnerDoubleClickDriverEnter = ini.GetBool("partners", "duplo_clique_motorista_entra", false);   // V159
    g_partnerWheelWidgetEnabled = ini.GetBool("partners", "widget_volante_ativo", true);              // V161
    g_partnerDoubleClickMs = ini.GetInt("partners", "duplo_clique_ms", 500);                          // V213
    if (g_partnerDoubleClickMs != 250 && g_partnerDoubleClickMs != 500 && g_partnerDoubleClickMs != 750 && g_partnerDoubleClickMs != 1000 &&
        g_partnerDoubleClickMs != 1200 && g_partnerDoubleClickMs != 1500 && g_partnerDoubleClickMs != 2000) g_partnerDoubleClickMs = 500;
    g_partnerDriverNoEngine = ini.GetBool("partners", "motorista_nao_mexer_motor", false);   // V163
    g_partnerPlayerSeat = ini.GetInt("partners", "banco_jogador", 0);                         // V164: 0 = Off, 2/3/4 = P2/P3/P4
    if (g_partnerPlayerSeat < 2 || g_partnerPlayerSeat > 4) g_partnerPlayerSeat = 0;
    g_partnerStayInCar = ini.GetBool("partners", "motorista_fica_viatura_v165", true);   // V165: padrao ON: eu saio, o motorista fica na viatura ate eu mandar
    g_partnerRemapPedApi = ini.GetBool("partners", "remap_ped_api", true);
    TOW_TRUCK_SIREN = ini.GetBool("settings", "tow_truck_siren", TOW_TRUCK_SIREN); // default ON
    DISABLE_CALLOUTS_RADIO_SOUND = ini.GetBool("settings", "disable_callouts_radio_sound", DISABLE_CALLOUTS_RADIO_SOUND);

    // Logs (0 = desativado, melhora FPS quando ambos em 0)
    g_enableLog = ini.GetBool("settings", "enable_log", g_enableLog);
    // DeepLog (8 linhas por frame, ~17 MB em 8 min) nao e mais ligado pelo ini: so pelo Menu de testes, em runtime
    g_enableDeepLog = false;

    // Posicao padrao das janelas (Menu de testes / todas)
    // Antigo 64v2: 400, 320 | Atual: 480, 680
    g_defaultMenuPosition.x = (float)ini.GetInt("menu", "window_x", (int)g_defaultMenuPosition.x);
    g_defaultMenuPosition.y = (float)ini.GetInt("menu", "window_y", (int)g_defaultMenuPosition.y);
    g_defaultMenuScale = (float)ini.GetInt("menu", "window_scale", (int)g_defaultMenuScale);
    ApplyDefaultMenuScale();

    RADIO_PLAY_ACCEPT_CALLOUT_SOUND = ini.GetBool("radio", "play_accept_callout_sound", RADIO_PLAY_ACCEPT_CALLOUT_SOUND);
    RADIO_CALLOUT_VOLUME = ini.GetInt("radio", "callout_volume", RADIO_CALLOUT_VOLUME);
    RADIO_CALLOUT_DISTANCE = ini.GetInt("radio", "callout_distance", RADIO_CALLOUT_DISTANCE);
    RADIO_VEHICLE_RADIO_ENABLED = ini.GetBool("radio", "vehicle_radio_enabled", RADIO_VEHICLE_RADIO_ENABLED);
    RADIO_SOUND_INDEX = ini.GetInt("radio", "sound_index", RADIO_SOUND_INDEX);
    RADIO_SOUND_VOLUME = ini.GetInt("radio", "sound_volume", RADIO_SOUND_VOLUME);
    RADIO_SOUND_DISTANCE = ini.GetInt("radio", "sound_distance", RADIO_SOUND_DISTANCE);
    RADIO_FP_REDUCE_ENABLED = ini.GetBool("radio", "fp_reduce_enabled", RADIO_FP_REDUCE_ENABLED);
    RADIO_FP_REDUCE_OUTSIDE = ini.GetBool("radio", "fp_reduce_outside", RADIO_FP_REDUCE_OUTSIDE);
    RADIO_FP_VOLUME_RADIO = ini.GetInt("radio", "fp_volume_radio", RADIO_FP_VOLUME_RADIO);
    RADIO_FP_VOLUME_CALLOUT = ini.GetInt("radio", "fp_volume_callout", RADIO_FP_VOLUME_CALLOUT);
    if (RADIO_FP_VOLUME_RADIO < 10) RADIO_FP_VOLUME_RADIO = 10;
    if (RADIO_FP_VOLUME_RADIO > 200) RADIO_FP_VOLUME_RADIO = 200;
    if (RADIO_FP_VOLUME_CALLOUT < 10) RADIO_FP_VOLUME_CALLOUT = 10;
    if (RADIO_FP_VOLUME_CALLOUT > 200) RADIO_FP_VOLUME_CALLOUT = 200;
    if (RADIO_CALLOUT_VOLUME < 10) RADIO_CALLOUT_VOLUME = 10;
    if (RADIO_CALLOUT_VOLUME > 1000) RADIO_CALLOUT_VOLUME = 1000;
    if (RADIO_CALLOUT_DISTANCE < 1) RADIO_CALLOUT_DISTANCE = 1;
    if (RADIO_CALLOUT_DISTANCE > 100) RADIO_CALLOUT_DISTANCE = 100;
    if (RADIO_SOUND_VOLUME < 10) RADIO_SOUND_VOLUME = 10;
    if (RADIO_SOUND_VOLUME > 1000) RADIO_SOUND_VOLUME = 1000;
    if (RADIO_SOUND_DISTANCE < 1) RADIO_SOUND_DISTANCE = 1;
    if (RADIO_SOUND_DISTANCE > 100) RADIO_SOUND_DISTANCE = 100;


    CALLOUT_UI_STYLE = ini.GetInt("callouts", "ui_style", CALLOUT_UI_STYLE);
    CALLOUT_UI_DURATION_MS = ini.GetInt("callouts", "ui_duration_ms", CALLOUT_UI_DURATION_MS);
    CALLOUT_UI_POS_X = ini.GetInt("callouts", "ui_pos_x", CALLOUT_UI_POS_X);
    CALLOUT_UI_POS_Y = ini.GetInt("callouts", "ui_pos_y", CALLOUT_UI_POS_Y);
    CALLOUT_UI_SIZE = ini.GetInt("callouts", "ui_size", CALLOUT_UI_SIZE);
    CALLOUT_UI_ANIM = ini.GetInt("callouts", "ui_anim", CALLOUT_UI_ANIM);
    CALLOUT_UI_ANIM_MS = ini.GetInt("callouts", "ui_anim_ms", CALLOUT_UI_ANIM_MS);
    FRISK_UI_STYLE = ini.GetInt("callouts", "frisk_ui_style", FRISK_UI_STYLE);
    FRISK_UI_MAX_POPUPS = ini.GetInt("callouts", "frisk_ui_max_popups", FRISK_UI_MAX_POPUPS);
    FRISK_UI_POPUP_GAP = ini.GetInt("callouts", "frisk_ui_popup_gap", FRISK_UI_POPUP_GAP);
    FRISK_UI_DURATION_MS = ini.GetInt("callouts", "frisk_ui_duration_ms", FRISK_UI_DURATION_MS);
    CALLOUT_UI_BADGE_CODE = ini.GetInt("callouts", "ui_badge_code", CALLOUT_UI_BADGE_CODE);

    // clamp
    if (RADIO_CALLOUT_VOLUME < 30) RADIO_CALLOUT_VOLUME = 30;
    if (RADIO_CALLOUT_VOLUME > 500) RADIO_CALLOUT_VOLUME = 500;
    if (RADIO_CALLOUT_DISTANCE < 30) RADIO_CALLOUT_DISTANCE = 30;
    if (RADIO_CALLOUT_DISTANCE > 500) RADIO_CALLOUT_DISTANCE = 500;
    if (RADIO_SOUND_VOLUME < 30) RADIO_SOUND_VOLUME = 30;
    if (RADIO_SOUND_VOLUME > 500) RADIO_SOUND_VOLUME = 500;
    if (RADIO_SOUND_DISTANCE < 30) RADIO_SOUND_DISTANCE = 30;
    if (RADIO_SOUND_DISTANCE > 500) RADIO_SOUND_DISTANCE = 500;
    if (RADIO_SOUND_INDEX < 0) RADIO_SOUND_INDEX = 0;
    if (CALLOUT_UI_STYLE < 0) CALLOUT_UI_STYLE = 0;
    if (CALLOUT_UI_STYLE > 2) CALLOUT_UI_STYLE = 2;
    if (CALLOUT_UI_DURATION_MS < 3000) CALLOUT_UI_DURATION_MS = 3000;
    if (CALLOUT_UI_DURATION_MS > 60000) CALLOUT_UI_DURATION_MS = 60000;
    if (CALLOUT_UI_POS_X < -50000) CALLOUT_UI_POS_X = -50000;
    if (CALLOUT_UI_POS_X > 50000) CALLOUT_UI_POS_X = 50000;
    if (CALLOUT_UI_POS_Y < -50000) CALLOUT_UI_POS_Y = -50000;
    if (CALLOUT_UI_POS_Y > 50000) CALLOUT_UI_POS_Y = 50000;
    if (CALLOUT_UI_SIZE < 0) CALLOUT_UI_SIZE = 0;
    if (CALLOUT_UI_SIZE > 100) CALLOUT_UI_SIZE = 100;
    if (CALLOUT_UI_ANIM < 0) CALLOUT_UI_ANIM = 0;
    if (CALLOUT_UI_ANIM > 5) CALLOUT_UI_ANIM = 5;
    if (FRISK_UI_STYLE < 0) FRISK_UI_STYLE = 0;
    if (FRISK_UI_STYLE > 2) FRISK_UI_STYLE = 2;
    if (FRISK_UI_MAX_POPUPS < 1) FRISK_UI_MAX_POPUPS = 1;
    if (FRISK_UI_MAX_POPUPS > 5) FRISK_UI_MAX_POPUPS = 5;
    if (FRISK_UI_POPUP_GAP < 0) FRISK_UI_POPUP_GAP = 0;
    if (FRISK_UI_POPUP_GAP > 50) FRISK_UI_POPUP_GAP = 50;
    if (FRISK_UI_DURATION_MS < 3000) FRISK_UI_DURATION_MS = 3000;
    if (FRISK_UI_DURATION_MS > 60000) FRISK_UI_DURATION_MS = 60000;
    if (CALLOUT_UI_ANIM_MS < 100) CALLOUT_UI_ANIM_MS = 100;
    if (CALLOUT_UI_ANIM_MS > 3000) CALLOUT_UI_ANIM_MS = 3000;
    if (CALLOUT_UI_BADGE_CODE < 0) CALLOUT_UI_BADGE_CODE = 0;
    if (CALLOUT_UI_BADGE_CODE >= CALLOUT_UI_BADGE_CODE_COUNT) CALLOUT_UI_BADGE_CODE = 0;
    FLEE_DURING_APPROACH_MIN_SECONDS = ini.GetInt("settings", "flee_during_approach_min_seconds", FLEE_DURING_APPROACH_MIN_SECONDS);
    FLEE_DURING_APPROACH_MAX_SECONDS = ini.GetInt("settings", "flee_during_approach_max_seconds", FLEE_DURING_APPROACH_MAX_SECONDS);

    CHANCE_BEEING_WANTED_BY_JUSTICE = ini.GetDouble("chances", "chance_of_beeing_wanted_by_justice", CHANCE_BEEING_WANTED_BY_JUSTICE);
    // Nova: fuga NA HORA se irregular (padrao 0.5). 1.0 = sempre na ordem de parar.
    CHANCE_FLEE_WHEN_IRREGULAR = (float)ini.GetDouble("chances", "chance_of_fleeing_when_irregular", CHANCE_FLEE_WHEN_IRREGULAR);
    // Compat chave antiga
    CHANCE_RUNNING_AWAY_WHEN_VEHICLE_IRREGULAR = (float)ini.GetDouble("chances", "chance_of_suspect_running_away_when_vehicle_is_irregular", CHANCE_FLEE_WHEN_IRREGULAR);
    // Preferir a nova se o usuario setou (re-le com default da antiga ja aplicada)
    {
        float neu = (float)ini.GetDouble("chances", "chance_of_fleeing_when_irregular", -1.0);
        if (neu >= 0.0f)
            CHANCE_FLEE_WHEN_IRREGULAR = neu;
        else
            CHANCE_FLEE_WHEN_IRREGULAR = CHANCE_RUNNING_AWAY_WHEN_VEHICLE_IRREGULAR;
    }
    CHANCE_RUNNING_AWAY_WHEN_VEHICLE_IRREGULAR = CHANCE_FLEE_WHEN_IRREGULAR;
    CHANCE_VEHICLE_STOLEN = (float)ini.GetDouble("chances", "chance_of_vehicle_stolen", CHANCE_VEHICLE_STOLEN);
    CHANCE_VEHICLE_DOCUMENT_EXPIRED = (float)ini.GetDouble("chances", "chance_of_vehicle_document_expired", CHANCE_VEHICLE_DOCUMENT_EXPIRED);
    CHANCE_FLEE_ON_FOOT_AFTER_CRASH = (float)ini.GetDouble("chances", "chance_of_fleeing_on_foot_after_crash", CHANCE_FLEE_ON_FOOT_AFTER_CRASH);
    CHANCE_EXIT_VEHICLE_WHEN_SHOT = (float)ini.GetDouble("chances", "chance_of_exiting_vehicle_when_shot", CHANCE_EXIT_VEHICLE_WHEN_SHOT);
    if (CHANCE_EXIT_VEHICLE_WHEN_SHOT < 0.f) CHANCE_EXIT_VEHICLE_WHEN_SHOT = 0.f;
    if (CHANCE_EXIT_VEHICLE_WHEN_SHOT > 1.f) CHANCE_EXIT_VEHICLE_WHEN_SHOT = 1.f;
    AUX_CHASE_JOIN = ini.GetInt("aux_functions", "chase_join_by_passing_patrol", AUX_CHASE_JOIN);
    if (AUX_CHASE_JOIN != 0) AUX_CHASE_JOIN = 1;
    AUX_CHASE_JOIN_CHANCE = (float)ini.GetDouble("aux_functions", "chase_join_chance", AUX_CHASE_JOIN_CHANCE);
    if (AUX_CHASE_JOIN_CHANCE < 0.f) AUX_CHASE_JOIN_CHANCE = 0.f;
    if (AUX_CHASE_JOIN_CHANCE > 1.f) AUX_CHASE_JOIN_CHANCE = 1.f;
    CHANCE_CRIMINAL_KILL_COPS = ini.GetDouble("chances", "chance_of_criminal_try_to_kill_cops_when_pulled_over", CHANCE_CRIMINAL_KILL_COPS);
    CHANCE_PEDESTRIAN_RUNNING_AWAY_WHEN_APPROACHED = ini.GetDouble("chances", "chance_of_pedestrian_running_away_when_approached", CHANCE_PEDESTRIAN_RUNNING_AWAY_WHEN_APPROACHED);
    CHANCE_FLEE_DURING_APPROACH = ini.GetDouble("chances", "chance_of_fleeing_during_approach", CHANCE_FLEE_DURING_APPROACH);
    CHANCE_FLEE_DRIVING_DURING_APPROACH = ini.GetDouble("chances", "chance_of_fleeing_driving_during_approach", CHANCE_FLEE_DRIVING_DURING_APPROACH);
    // Clamp 0..1 (evita ini quebrado)
    auto clamp01 = [](float& v) { if (v < 0.f) v = 0.f; if (v > 1.f) v = 1.f; };
    clamp01(CHANCE_BEEING_WANTED_BY_JUSTICE);
    clamp01(CHANCE_FLEE_WHEN_IRREGULAR);
    clamp01(CHANCE_VEHICLE_STOLEN);
    clamp01(CHANCE_VEHICLE_DOCUMENT_EXPIRED);
    clamp01(CHANCE_FLEE_ON_FOOT_AFTER_CRASH);
    CHANCE_RUNNING_AWAY_WHEN_VEHICLE_IRREGULAR = CHANCE_FLEE_WHEN_IRREGULAR;
    clamp01(CHANCE_RUNNING_AWAY_WHEN_VEHICLE_IRREGULAR);
    clamp01(CHANCE_CRIMINAL_KILL_COPS);
    clamp01(CHANCE_PEDESTRIAN_RUNNING_AWAY_WHEN_APPROACHED);
    clamp01(CHANCE_FLEE_DURING_APPROACH);
    clamp01(CHANCE_FLEE_DRIVING_DURING_APPROACH);
    clamp01(CHANCE_KIDNAP_DRIVE_OFF);
    clamp01(CHANCE_KIDNAP_FLEE_ON_PULLOVER);

    CHANCE_KIDNAP_DRIVE_OFF = ini.GetDouble("chances", "chance_of_kidnap_drive_off", CHANCE_KIDNAP_DRIVE_OFF);
    CHANCE_KIDNAP_FLEE_ON_PULLOVER = ini.GetDouble("chances", "chance_of_kidnap_flee_on_pullover", CHANCE_KIDNAP_FLEE_ON_PULLOVER);
    CHANCE_MEDIC_REANIMATE_SUCCESS = (float)ini.GetDouble("chances", "chance_of_medic_reanimate_success", CHANCE_MEDIC_REANIMATE_SUCCESS);
    if (CHANCE_MEDIC_REANIMATE_SUCCESS < 0.0f) CHANCE_MEDIC_REANIMATE_SUCCESS = 0.0f;
    if (CHANCE_MEDIC_REANIMATE_SUCCESS > 1.0f) CHANCE_MEDIC_REANIMATE_SUCCESS = 1.0f;
    KIDNAP_WAIT_MIN_SECONDS = ini.GetInt("settings", "kidnap_wait_min_seconds", KIDNAP_WAIT_MIN_SECONDS);
    KIDNAP_WAIT_MAX_SECONDS = ini.GetInt("settings", "kidnap_wait_max_seconds", KIDNAP_WAIT_MAX_SECONDS);
    KIDNAP_SHOW_VEHICLE_BLIP = ini.GetInt("settings", "kidnap_show_vehicle_blip", KIDNAP_SHOW_VEHICLE_BLIP);
    if (KIDNAP_SHOW_VEHICLE_BLIP != 0) KIDNAP_SHOW_VEHICLE_BLIP = 1;
    FLEE_DRIVING_DURING_APPROACH_MIN_SECONDS = ini.GetInt("settings", "flee_driving_during_approach_min_seconds", FLEE_DRIVING_DURING_APPROACH_MIN_SECONDS);
    FLEE_DRIVING_DURING_APPROACH_MAX_SECONDS = ini.GetInt("settings", "flee_driving_during_approach_max_seconds", FLEE_DRIVING_DURING_APPROACH_MAX_SECONDS);
    FLEE_TASK_MIN_SECONDS = ini.GetInt("settings", "flee_task_min_seconds", FLEE_TASK_MIN_SECONDS);
    FLEE_TASK_MAX_SECONDS = ini.GetInt("settings", "flee_task_max_seconds", FLEE_TASK_MAX_SECONDS);
    if (FLEE_TASK_MIN_SECONDS < 5) FLEE_TASK_MIN_SECONDS = 5;
    if (FLEE_TASK_MAX_SECONDS < FLEE_TASK_MIN_SECONDS) FLEE_TASK_MAX_SECONDS = FLEE_TASK_MIN_SECONDS;
    VEHICLE_STOPPED_EXIT_SECONDS = ini.GetInt("settings", "vehicle_stopped_exit_seconds", VEHICLE_STOPPED_EXIT_SECONDS);
    if (VEHICLE_STOPPED_EXIT_SECONDS < 3) VEHICLE_STOPPED_EXIT_SECONDS = 3;
    if (VEHICLE_STOPPED_EXIT_SECONDS > 120) VEHICLE_STOPPED_EXIT_SECONDS = 120;
    // V96: fuga de carro (antes essas chaves nao eram lidas do ini)
    CHASE_MIN_FLEE_DISTANCE = (float)ini.GetDouble("settings", "chase_min_flee_distance", CHASE_MIN_FLEE_DISTANCE);
    CHASE_MAX_FLEE_DISTANCE = (float)ini.GetDouble("settings", "chase_max_flee_distance", CHASE_MAX_FLEE_DISTANCE);
    FLEE_STOPPED_SURRENDER_SECONDS = (float)ini.GetDouble("settings", "flee_stopped_surrender_seconds", FLEE_STOPPED_SURRENDER_SECONDS);
    CHASE_STOPPED_EXIT_CHANCE_STEP = (float)ini.GetDouble("settings", "chase_stopped_exit_chance_step", CHASE_STOPPED_EXIT_CHANCE_STEP);
    if (CHASE_MIN_FLEE_DISTANCE < 0.f) CHASE_MIN_FLEE_DISTANCE = 0.f;
    if (CHASE_MAX_FLEE_DISTANCE < 100.f) CHASE_MAX_FLEE_DISTANCE = 100.f;
    if (FLEE_STOPPED_SURRENDER_SECONDS < 3.f) FLEE_STOPPED_SURRENDER_SECONDS = 3.f;
    if (CHASE_STOPPED_EXIT_CHANCE_STEP < 0.01f) CHASE_STOPPED_EXIT_CHANCE_STEP = 0.01f;
    if (CHASE_STOPPED_EXIT_CHANCE_STEP > 1.f) CHASE_STOPPED_EXIT_CHANCE_STEP = 1.f;

    WIDGET_PULLOVER_X = (float)ini.GetDouble("widgets", "pullover_x", WIDGET_PULLOVER_X);
    WIDGET_PULLOVER_Y = (float)ini.GetDouble("widgets", "pullover_y", WIDGET_PULLOVER_Y);
    WIDGET_PULLOVER_SIZE = (float)ini.GetDouble("widgets", "pullover_size", WIDGET_PULLOVER_SIZE);
    WIDGET_RADIO_X = (float)ini.GetDouble("widgets", "radio_x", WIDGET_RADIO_X);
    WIDGET_RADIO_Y = (float)ini.GetDouble("widgets", "radio_y", WIDGET_RADIO_Y);
    WIDGET_RADIO_SIZE = (float)ini.GetDouble("widgets", "radio_size", WIDGET_RADIO_SIZE);
    WIDGET_MENU_STEP = ini.GetInt("widgets", "menu_step", WIDGET_MENU_STEP);
    if (WIDGET_MENU_STEP != 1 && WIDGET_MENU_STEP != 5 && WIDGET_MENU_STEP != 10 && WIDGET_MENU_STEP != 20 && WIDGET_MENU_STEP != 50)
        WIDGET_MENU_STEP = 1;


    CALLOUT_WEIGHT_ATM = ini.GetInt("callouts", "weight_atm", CALLOUT_WEIGHT_ATM);
    CALLOUT_WEIGHT_STOLEN_CAR = ini.GetInt("callouts", "weight_stolen_car", CALLOUT_WEIGHT_STOLEN_CAR);
    CALLOUT_WEIGHT_ABANDONED_CAR = ini.GetInt("callouts", "weight_abandoned_car", CALLOUT_WEIGHT_ABANDONED_CAR);
    CALLOUT_WEIGHT_DRUG_DEALER = ini.GetInt("callouts", "weight_drug_dealer", CALLOUT_WEIGHT_DRUG_DEALER);
    CALLOUT_WEIGHT_HOME_INVASION = ini.GetInt("callouts", "weight_home_invasion", CALLOUT_WEIGHT_HOME_INVASION);
    CALLOUT_WEIGHT_KIDNAP = ini.GetInt("callouts", "weight_kidnap", CALLOUT_WEIGHT_KIDNAP);
    CALLOUT_WEIGHT_BANK_ROBBERY = ini.GetInt("callouts", "weight_bank_robbery", CALLOUT_WEIGHT_BANK_ROBBERY);
    CALLOUT_WEIGHT_ARMORED_CAR = ini.GetInt("callouts", "weight_armored_car", CALLOUT_WEIGHT_ARMORED_CAR);
    CALLOUT_WEIGHT_WANTED_SEARCH = ini.GetInt("callouts", "weight_wanted_search", CALLOUT_WEIGHT_WANTED_SEARCH);
    CALLOUT_WEIGHT_SHOOTOUT = ini.GetInt("callouts", "weight_shootout", CALLOUT_WEIGHT_SHOOTOUT);
    CALLOUT_WEIGHT_FAVELA_SHOOTOUT = ini.GetInt("callouts", "weight_favela_shootout", CALLOUT_WEIGHT_FAVELA_SHOOTOUT);
    CALLOUT_WEIGHT_AMBUSH_POLICE_CAR = ini.GetInt("callouts", "weight_ambush_police_car", CALLOUT_WEIGHT_AMBUSH_POLICE_CAR);

    // Nivel de cada ocorrencia (1..5) — default 1
    auto clampLvl = [](int v) {
        if (v < 1) return 1;
        if (v > 5) return 5;
        return v;
    };
    CALLOUT_LEVEL_ATM = clampLvl(ini.GetInt("callouts", "level_atm", CALLOUT_LEVEL_ATM));
    CALLOUT_LEVEL_STOLEN_CAR = clampLvl(ini.GetInt("callouts", "level_stolen_car", CALLOUT_LEVEL_STOLEN_CAR));
    CALLOUT_LEVEL_ABANDONED_CAR = clampLvl(ini.GetInt("callouts", "level_abandoned_car", CALLOUT_LEVEL_ABANDONED_CAR));
    CALLOUT_LEVEL_DRUG_DEALER = clampLvl(ini.GetInt("callouts", "level_drug_dealer", CALLOUT_LEVEL_DRUG_DEALER));
    CALLOUT_LEVEL_HOME_INVASION = clampLvl(ini.GetInt("callouts", "level_home_invasion", CALLOUT_LEVEL_HOME_INVASION));
    CALLOUT_LEVEL_KIDNAP = clampLvl(ini.GetInt("callouts", "level_kidnap", CALLOUT_LEVEL_KIDNAP));
    CALLOUT_LEVEL_BANK_ROBBERY = clampLvl(ini.GetInt("callouts", "level_bank_robbery", CALLOUT_LEVEL_BANK_ROBBERY));
    CALLOUT_LEVEL_ARMORED_CAR = clampLvl(ini.GetInt("callouts", "level_armored_car", CALLOUT_LEVEL_ARMORED_CAR));
    CALLOUT_LEVEL_WANTED_SEARCH = clampLvl(ini.GetInt("callouts", "level_wanted_search", CALLOUT_LEVEL_WANTED_SEARCH));
    CALLOUT_LEVEL_SHOOTOUT = clampLvl(ini.GetInt("callouts", "level_shootout", CALLOUT_LEVEL_SHOOTOUT));
    CALLOUT_LEVEL_FAVELA_SHOOTOUT = clampLvl(ini.GetInt("callouts", "level_favela_shootout", CALLOUT_LEVEL_FAVELA_SHOOTOUT));
    CALLOUT_LEVEL_AMBUSH_POLICE_CAR = clampLvl(ini.GetInt("callouts", "level_ambush_police_car", CALLOUT_LEVEL_AMBUSH_POLICE_CAR));

    // 0 = Todas | 1..5 = filtro de nivel
    CALLOUT_LEVEL_FILTER = ini.GetInt("callouts", "selected_callout_level", CALLOUT_LEVEL_FILTER);
    if (CALLOUT_LEVEL_FILTER < 0) CALLOUT_LEVEL_FILTER = 0;
    if (CALLOUT_LEVEL_FILTER > 5) CALLOUT_LEVEL_FILTER = 5;

    g_acceptCalloutsOtherCities = ini.GetInt("callouts", "accept_callouts_other_cities", g_acceptCalloutsOtherCities);
    if (g_acceptCalloutsOtherCities != 0) g_acceptCalloutsOtherCities = 1;

    // --- [resgate] ---
    RESCUE_SECONDS_BETWEEN_CALLOUTS = ini.GetInt("resgate", "seconds_between_callouts", RESCUE_SECONDS_BETWEEN_CALLOUTS);
    if (RESCUE_SECONDS_BETWEEN_CALLOUTS < 10) RESCUE_SECONDS_BETWEEN_CALLOUTS = 10;
    if (RESCUE_SECONDS_BETWEEN_CALLOUTS > 600) RESCUE_SECONDS_BETWEEN_CALLOUTS = 600;
    RESCUE_HOSPITAL_HOLD_MS = ini.GetInt("resgate", "hospital_hold_ms", RESCUE_HOSPITAL_HOLD_MS);
    if (RESCUE_HOSPITAL_HOLD_MS < 500) RESCUE_HOSPITAL_HOLD_MS = 500;
    if (RESCUE_HOSPITAL_HOLD_MS > 15000) RESCUE_HOSPITAL_HOLD_MS = 15000;
    RESCUE_FAR_CALLOUTS = ini.GetInt("resgate", "far_callouts", RESCUE_FAR_CALLOUTS);
    if (RESCUE_FAR_CALLOUTS != 0) RESCUE_FAR_CALLOUTS = 1;
    RESCUE_FAR_MIN_METERS = ini.GetInt("resgate", "far_min_meters", RESCUE_FAR_MIN_METERS);
    RESCUE_FAR_MAX_METERS = ini.GetInt("resgate", "far_max_meters", RESCUE_FAR_MAX_METERS);
    NormalizeFarRange(RESCUE_FAR_MIN_METERS, RESCUE_FAR_MAX_METERS);
    RESCUE_SPAWN_EMERGENCY_NEAR_VICTIM = ini.GetInt("resgate", "spawn_emergency_near_victim", RESCUE_SPAWN_EMERGENCY_NEAR_VICTIM);
    RESCUE_SPAWN_AMBULANCE = ini.GetInt("resgate", "veiculo_de_ambulancia", RESCUE_SPAWN_AMBULANCE);
    if (RESCUE_SPAWN_AMBULANCE != 0) RESCUE_SPAWN_AMBULANCE = 1;

    SCIENCE_SECONDS_BETWEEN_CALLOUTS = ini.GetInt("policia_cientifica", "seconds_between_callouts", SCIENCE_SECONDS_BETWEEN_CALLOUTS);
    SCIENCE_FAR_CALLOUTS = ini.GetInt("policia_cientifica", "far_callouts", SCIENCE_FAR_CALLOUTS);
    SCIENCE_FAR_MIN_METERS = ini.GetInt("policia_cientifica", "far_min_meters", SCIENCE_FAR_MIN_METERS);
    SCIENCE_FAR_MAX_METERS = ini.GetInt("policia_cientifica", "far_max_meters", SCIENCE_FAR_MAX_METERS);
    if (SCIENCE_FAR_CALLOUTS != 0) SCIENCE_FAR_CALLOUTS = 1;
    NormalizeFarRange(SCIENCE_FAR_MIN_METERS, SCIENCE_FAR_MAX_METERS);
    SCIENCE_VEHICLE_MODEL_ID = ini.GetInt("policia_cientifica", "vehicle_model_id", SCIENCE_VEHICLE_MODEL_ID);
    SCIENCE_PED_MODEL_ID = ini.GetInt("policia_cientifica", "ped_model_id", SCIENCE_PED_MODEL_ID);
    SCIENCE_VEHICLE_OCCUPANTS = ini.GetInt("policia_cientifica", "vehicle_occupants", SCIENCE_VEHICLE_OCCUPANTS);

    FIRE_SECONDS_BETWEEN_CALLOUTS = ini.GetInt("bombeiros", "seconds_between_callouts", FIRE_SECONDS_BETWEEN_CALLOUTS);
    if (FIRE_SECONDS_BETWEEN_CALLOUTS < 10) FIRE_SECONDS_BETWEEN_CALLOUTS = 10;
    if (FIRE_SECONDS_BETWEEN_CALLOUTS > 600) FIRE_SECONDS_BETWEEN_CALLOUTS = 600;
    FIRE_FAR_CALLOUTS = ini.GetInt("bombeiros", "far_callouts", FIRE_FAR_CALLOUTS);
    FIRE_FAR_MIN_METERS = ini.GetInt("bombeiros", "far_min_meters", FIRE_FAR_MIN_METERS);
    FIRE_FAR_MAX_METERS = ini.GetInt("bombeiros", "far_max_meters", FIRE_FAR_MAX_METERS);
    if (FIRE_FAR_CALLOUTS != 0) FIRE_FAR_CALLOUTS = 1;
    NormalizeFarRange(FIRE_FAR_MIN_METERS, FIRE_FAR_MAX_METERS);
    if (SCIENCE_VEHICLE_OCCUPANTS < 1) SCIENCE_VEHICLE_OCCUPANTS = 1;
    if (SCIENCE_VEHICLE_OCCUPANTS > 4) SCIENCE_VEHICLE_OCCUPANTS = 4;
    if (RESCUE_SPAWN_EMERGENCY_NEAR_VICTIM != 0) RESCUE_SPAWN_EMERGENCY_NEAR_VICTIM = 1;
    RESCUE_REANIMATE_SUCCESS = (float)ini.GetDouble("resgate", "chance_of_reanimate_success", RESCUE_REANIMATE_SUCCESS);
    if (RESCUE_REANIMATE_SUCCESS < 0.0f) RESCUE_REANIMATE_SUCCESS = 0.0f;
    if (RESCUE_REANIMATE_SUCCESS > 1.0f) RESCUE_REANIMATE_SUCCESS = 1.0f;
    CHANCE_WANTED_SEARCH_USE_HOUSE = (float)ini.GetDouble("chances", "chance_of_wanted_search_use_house_location", CHANCE_WANTED_SEARCH_USE_HOUSE);
    if (CHANCE_WANTED_SEARCH_USE_HOUSE < 0.0f) CHANCE_WANTED_SEARCH_USE_HOUSE = 0.0f;
    if (CHANCE_WANTED_SEARCH_USE_HOUSE > 1.0f) CHANCE_WANTED_SEARCH_USE_HOUSE = 1.0f;
    CHANCE_WANTED_SEARCH_ARMED = (float)ini.GetDouble("chances", "chance_wanted_search_armed", CHANCE_WANTED_SEARCH_ARMED);
    if (CHANCE_WANTED_SEARCH_ARMED < 0.0f) CHANCE_WANTED_SEARCH_ARMED = 0.0f;
    if (CHANCE_WANTED_SEARCH_ARMED > 1.0f) CHANCE_WANTED_SEARCH_ARMED = 1.0f;
    CHANCE_ARMED_SURRENDER = (float)ini.GetDouble("chances", "chance_of_armed_surrender", CHANCE_ARMED_SURRENDER);
    if (CHANCE_ARMED_SURRENDER < 0.0f) CHANCE_ARMED_SURRENDER = 0.0f;
    if (CHANCE_ARMED_SURRENDER > 1.0f) CHANCE_ARMED_SURRENDER = 1.0f;
    g_aguiaNoBanco = ini.GetInt("callouts", "aguia_no_banco", g_aguiaNoBanco);
    if (g_aguiaNoBanco != 0) g_aguiaNoBanco = 1;

    // Aguia automatico so na favela ([aguia_favela])
    AGUIA_FAVELA_ENABLED = ini.GetInt("aguia_favela", "enabled", AGUIA_FAVELA_ENABLED);
    if (AGUIA_FAVELA_ENABLED != 0) AGUIA_FAVELA_ENABLED = 1;
    AGUIA_FAVELA_MODEL_ID = ini.GetInt("aguia_favela", "model_id", AGUIA_FAVELA_MODEL_ID);
    if (AGUIA_FAVELA_MODEL_ID < 400) AGUIA_FAVELA_MODEL_ID = 497;
    AGUIA_FAVELA_HEIGHT = ini.GetInt("aguia_favela", "height", AGUIA_FAVELA_HEIGHT);
    AGUIA_FAVELA_RADIUS = ini.GetInt("aguia_favela", "radius", AGUIA_FAVELA_RADIUS);
    AGUIA_FAVELA_SPEED = ini.GetInt("aguia_favela", "speed", AGUIA_FAVELA_SPEED);
    AGUIA_FAVELA_ANGLE = ini.GetInt("aguia_favela", "angle", AGUIA_FAVELA_ANGLE);
    AGUIA_FAVELA_DIRECTION = ini.GetInt("aguia_favela", "direction", AGUIA_FAVELA_DIRECTION);
    if (AGUIA_FAVELA_DIRECTION != 0) AGUIA_FAVELA_DIRECTION = 1;
    if (AGUIA_FAVELA_RADIUS < 10) AGUIA_FAVELA_RADIUS = 10;
    if (AGUIA_FAVELA_RADIUS > 200) AGUIA_FAVELA_RADIUS = 200;
    {
        auto isVar = [](int v) { return v == 1001 || v == 1002 || v == 1003 || v == 1004 || v == 999; };
        if (!isVar(AGUIA_FAVELA_HEIGHT)) {
            if (AGUIA_FAVELA_HEIGHT < 10) AGUIA_FAVELA_HEIGHT = 10;
            if (AGUIA_FAVELA_HEIGHT > 200) AGUIA_FAVELA_HEIGHT = 200;
        }
        if (!isVar(AGUIA_FAVELA_SPEED)) {
            if (AGUIA_FAVELA_SPEED < 10) AGUIA_FAVELA_SPEED = 10;
            if (AGUIA_FAVELA_SPEED > 200) AGUIA_FAVELA_SPEED = 200;
        }
    }

    // Destino automatico no mapa (GPS)

    // Veiculo roubado na regiao (pega carro ja existente)
    STOLEN_NEARBY_INTERVAL_SECONDS = ini.GetInt("stolen_nearby", "interval_seconds", STOLEN_NEARBY_INTERVAL_SECONDS);
    STOLEN_NEARBY_CHANCE = ini.GetDouble("stolen_nearby", "chance", STOLEN_NEARBY_CHANCE);
    STOLEN_NEARBY_SHOW_BLIP_3D = ini.GetInt("stolen_nearby", "show_blip_3d", STOLEN_NEARBY_SHOW_BLIP_3D);
    STOLEN_NEARBY_BLIP_3D_SECONDS = ini.GetInt("stolen_nearby", "blip_3d_seconds", STOLEN_NEARBY_BLIP_3D_SECONDS);
    STOLEN_NEARBY_SHOW_BIG_CIRCLE = ini.GetInt("stolen_nearby", "show_big_circle", STOLEN_NEARBY_SHOW_BIG_CIRCLE);
    STOLEN_NEARBY_WEAPON_CHANCE = ini.GetDouble("stolen_nearby", "weapon_chance", STOLEN_NEARBY_WEAPON_CHANCE);

    ROBBERY_NEARBY_ENABLED = ini.GetInt("robbery_nearby", "enabled", ROBBERY_NEARBY_ENABLED);
    ROBBERY_NEARBY_INTERVAL_SECONDS = ini.GetInt("robbery_nearby", "interval_seconds", ROBBERY_NEARBY_INTERVAL_SECONDS);
    ROBBERY_NEARBY_CHANCE = ini.GetDouble("robbery_nearby", "chance", ROBBERY_NEARBY_CHANCE);
    ROBBERY_NEARBY_FLEE_CHANCE = ini.GetDouble("robbery_nearby", "flee_chance", ROBBERY_NEARBY_FLEE_CHANCE);

    // Eventos aleatorios
    RANDOM_EVENTS_ENABLED = ini.GetInt("random_events", "enabled", RANDOM_EVENTS_ENABLED);
    RANDOM_EVENTS_INTERVAL_SECONDS = ini.GetInt("random_events", "interval_seconds", RANDOM_EVENTS_INTERVAL_SECONDS);
    RANDOM_EVENTS_CHANCE = ini.GetDouble("random_events", "chance", RANDOM_EVENTS_CHANCE);
    RANDOM_EVENT_BIKE_ENABLED = ini.GetInt("random_events", "bike_escape", RANDOM_EVENT_BIKE_ENABLED);
    RANDOM_EVENT_RUN_ENABLED = ini.GetInt("random_events", "ped_runs_away", RANDOM_EVENT_RUN_ENABLED);
    RANDOM_EVENT_SHOOT_ENABLED = ini.GetInt("random_events", "ped_shoots", RANDOM_EVENT_SHOOT_ENABLED);
    if (RANDOM_EVENTS_ENABLED != 0) RANDOM_EVENTS_ENABLED = 1;
    if (RANDOM_EVENTS_INTERVAL_SECONDS < 10) RANDOM_EVENTS_INTERVAL_SECONDS = 10;
    if (RANDOM_EVENTS_CHANCE < 0.0) RANDOM_EVENTS_CHANCE = 0.0;
    if (RANDOM_EVENTS_CHANCE > 1.0) RANDOM_EVENTS_CHANCE = 1.0;
    if (RANDOM_EVENT_BIKE_ENABLED != 0) RANDOM_EVENT_BIKE_ENABLED = 1;
    if (RANDOM_EVENT_RUN_ENABLED != 0) RANDOM_EVENT_RUN_ENABLED = 1;
    if (RANDOM_EVENT_SHOOT_ENABLED != 0) RANDOM_EVENT_SHOOT_ENABLED = 1;

    SHOW_BLIP_3D_EMERGENCY = ini.GetInt("blips", "show_blip_3d_emergency", SHOW_BLIP_3D_EMERGENCY);
    SHOW_BLIP_RADAR_EMERGENCY = ini.GetInt("blips", "show_blip_radar_emergency", SHOW_BLIP_RADAR_EMERGENCY);
    SHOW_BLIP_3D_CRIMINAL = ini.GetInt("blips", "show_blip_3d_criminal", SHOW_BLIP_3D_CRIMINAL);
    SHOW_BLIP_RADAR_CRIMINAL = ini.GetInt("blips", "show_blip_radar_criminal", SHOW_BLIP_RADAR_CRIMINAL);
    SHOW_BLIP_3D_STATION = ini.GetInt("blips", "show_blip_3d_station", SHOW_BLIP_3D_STATION) != 0 ? 1 : 0;
    POLICE_CIRCLE_SCALE = ini.GetInt("blips", "police_circle_scale", POLICE_CIRCLE_SCALE);
    POLICE_HIDE_CIRCLE = ini.GetInt("blips", "police_hide_circle", POLICE_HIDE_CIRCLE) != 0 ? 1 : 0;
    HOSPITAL_CIRCLE_SCALE = ini.GetInt("blips", "hospital_circle_scale", HOSPITAL_CIRCLE_SCALE);
    HOSPITAL_HIDE_CIRCLE = ini.GetInt("blips", "hospital_hide_circle", HOSPITAL_HIDE_CIRCLE) != 0 ? 1 : 0;
    GAS_CIRCLE_SCALE = ini.GetInt("blips", "gas_circle_scale", GAS_CIRCLE_SCALE);
    GAS_HIDE_CIRCLE = ini.GetInt("blips", "gas_hide_circle", GAS_HIDE_CIRCLE) != 0 ? 1 : 0;
    if (POLICE_CIRCLE_SCALE < 10) POLICE_CIRCLE_SCALE = 10;
    if (POLICE_CIRCLE_SCALE > 100) POLICE_CIRCLE_SCALE = 100;
    if (HOSPITAL_CIRCLE_SCALE < 10) HOSPITAL_CIRCLE_SCALE = 10;
    if (HOSPITAL_CIRCLE_SCALE > 100) HOSPITAL_CIRCLE_SCALE = 100;
    if (GAS_CIRCLE_SCALE < 10) GAS_CIRCLE_SCALE = 10;
    if (GAS_CIRCLE_SCALE > 100) GAS_CIRCLE_SCALE = 100;
    // 100.0000 = tamanho normal | 50 = metade | 25 = 1/4 (nao zera valores baixos)
    BLIP_SIZE_RADAR = (float)ini.GetDouble("blips", "blip_size_radar", BLIP_SIZE_RADAR);
    BLIP_SIZE_PAUSE = (float)ini.GetDouble("blips", "blip_size_pause", BLIP_SIZE_PAUSE);
    LOCATION_BLIP_MAX_DIST = (float)ini.GetDouble("blips", "location_max_distance", LOCATION_BLIP_MAX_DIST);
    // Migracao: valores antigos 0.0000 (sistema antigo) -> 100 (tamanho normal)
    if (BLIP_SIZE_RADAR <= 0.0001f) BLIP_SIZE_RADAR = 100.0f;
    if (BLIP_SIZE_PAUSE <= 0.0001f) BLIP_SIZE_PAUSE = 100.0f;
    if (BLIP_SIZE_RADAR < 1.0f) BLIP_SIZE_RADAR = 1.0f;
    if (BLIP_SIZE_PAUSE < 1.0f) BLIP_SIZE_PAUSE = 1.0f;
    if (BLIP_SIZE_RADAR > 500.0f) BLIP_SIZE_RADAR = 500.0f;
    if (BLIP_SIZE_PAUSE > 500.0f) BLIP_SIZE_PAUSE = 500.0f;
    if (LOCATION_BLIP_MAX_DIST < 0.0f) LOCATION_BLIP_MAX_DIST = 0.0f;
    CALLOUT_WEIGHT_PURSUIT = ini.GetInt("callouts", "weight_pursuit", CALLOUT_WEIGHT_PURSUIT);
    CALLOUT_LEVEL_PURSUIT = ini.GetInt("callouts", "level_pursuit", CALLOUT_LEVEL_PURSUIT);

    if (STOLEN_NEARBY_INTERVAL_SECONDS < 5) STOLEN_NEARBY_INTERVAL_SECONDS = 5;
    if (STOLEN_NEARBY_CHANCE < 0.0) STOLEN_NEARBY_CHANCE = 0.0;
    if (STOLEN_NEARBY_CHANCE > 1.0) STOLEN_NEARBY_CHANCE = 1.0;
    if (STOLEN_NEARBY_SHOW_BLIP_3D != 0) STOLEN_NEARBY_SHOW_BLIP_3D = 1;
    if (STOLEN_NEARBY_BLIP_3D_SECONDS < 0) STOLEN_NEARBY_BLIP_3D_SECONDS = 0;
    if (STOLEN_NEARBY_SHOW_BIG_CIRCLE != 0) STOLEN_NEARBY_SHOW_BIG_CIRCLE = 1;
    if (STOLEN_NEARBY_WEAPON_CHANCE < 0.0) STOLEN_NEARBY_WEAPON_CHANCE = 0.0;
    if (STOLEN_NEARBY_WEAPON_CHANCE > 1.0) STOLEN_NEARBY_WEAPON_CHANCE = 1.0;
    // chance 0 = sistema desligado na pratica
    STOLEN_NEARBY_ENABLED = (STOLEN_NEARBY_CHANCE > 0.0) ? 1 : 0;

    g_widgetsStartPosition.x = ini.GetDouble("widgets", "position_x", g_widgetsStartPosition.x);
    g_widgetsStartPosition.y = ini.GetDouble("widgets", "position_y", g_widgetsStartPosition.y);

    // ===================== GASOLINE =====================
    GASOLINE_ENABLED = ini.GetBool("gasoline", "enabled", GASOLINE_ENABLED);
    GASOLINE_SHOW_REFUEL_MARKER = ini.GetBool("gasoline", "show_refuel_marker", GASOLINE_SHOW_REFUEL_MARKER);
    GASOLINE_SHOW_BORDER = ini.GetBool("gasoline", "show_border", GASOLINE_SHOW_BORDER);
    GASOLINE_SHOW_ICON = ini.GetBool("gasoline", "show_icon", GASOLINE_SHOW_ICON);
    GASOLINE_SHOW_WORLD_BLIP = ini.GetBool("gasoline", "show_world_blip", GASOLINE_SHOW_WORLD_BLIP);
    GASOLINE_BAR_POS_X = (float)ini.GetDouble("gasoline", "bar_pos_x", GASOLINE_BAR_POS_X);
    GASOLINE_BAR_POS_Y = (float)ini.GetDouble("gasoline", "bar_pos_y", GASOLINE_BAR_POS_Y);
    GASOLINE_BAR_WIDTH = (float)ini.GetDouble("gasoline", "bar_width", GASOLINE_BAR_WIDTH);
    GASOLINE_BAR_HEIGHT = (float)ini.GetDouble("gasoline", "bar_height", GASOLINE_BAR_HEIGHT);
    GASOLINE_FILL_SCALE_X = (float)ini.GetDouble("gasoline", "fill_scale_x", GASOLINE_FILL_SCALE_X);
    GASOLINE_FILL_SCALE_Y = (float)ini.GetDouble("gasoline", "fill_scale_y", GASOLINE_FILL_SCALE_Y);
    GASOLINE_ICON_POS_X = (float)ini.GetDouble("gasoline", "icon_pos_x", GASOLINE_ICON_POS_X);
    GASOLINE_ICON_POS_Y = (float)ini.GetDouble("gasoline", "icon_pos_y", GASOLINE_ICON_POS_Y);
    GASOLINE_ICON_SIZE = (float)ini.GetDouble("gasoline", "icon_size", GASOLINE_ICON_SIZE);
    GASOLINE_ICON_SCALE_X = (float)ini.GetDouble("gasoline", "icon_scale_x", GASOLINE_ICON_SCALE_X);
    GASOLINE_ICON_SCALE_Y = (float)ini.GetDouble("gasoline", "icon_scale_y", GASOLINE_ICON_SCALE_Y);
    GASOLINE_BG_SCALE_X = (float)ini.GetDouble("gasoline", "bg_scale_x", GASOLINE_BG_SCALE_X);
    GASOLINE_BG_SCALE_Y = (float)ini.GetDouble("gasoline", "bg_scale_y", GASOLINE_BG_SCALE_Y);
    GASOLINE_FILL_POS_X = (float)ini.GetDouble("gasoline", "fill_pos_x", GASOLINE_FILL_POS_X);
    GASOLINE_FILL_POS_Y = (float)ini.GetDouble("gasoline", "fill_pos_y", GASOLINE_FILL_POS_Y);
    GASOLINE_USE_CUSTOM_COLOR = ini.GetBool("gasoline", "use_custom_color", GASOLINE_USE_CUSTOM_COLOR);
    GASOLINE_CUSTOM_R = ini.GetInt("gasoline", "custom_r", GASOLINE_CUSTOM_R);
    GASOLINE_CUSTOM_G = ini.GetInt("gasoline", "custom_g", GASOLINE_CUSTOM_G);
    GASOLINE_CUSTOM_B = ini.GetInt("gasoline", "custom_b", GASOLINE_CUSTOM_B);
    GASOLINE_MENU_STEP = ini.GetInt("gasoline", "menu_step", GASOLINE_MENU_STEP);
    // 1000m (novo) com fallback do antigo 100m
    GASOLINE_LITERS_PER_1000M = (float)ini.GetDouble("gasoline", "litros_por_1000m",
        ini.GetDouble("gasoline", "litros_por_100m", GASOLINE_LITERS_PER_1000M));
    GASOLINE_TANK_CAPACITY = (float)ini.GetDouble("gasoline", "capacidade_tanque", GASOLINE_TANK_CAPACITY);
    GASOLINE_SECONDS_PER_10_LITERS = (float)ini.GetDouble("gasoline", "tempo_por_10_litros", GASOLINE_SECONDS_PER_10_LITERS);
    GASOLINE_IDLE_LITERS_PER_MIN = (float)ini.GetDouble("gasoline", "idle_litros_por_min", GASOLINE_IDLE_LITERS_PER_MIN);
    GASOLINE_LOW_FUEL_WARNING = ini.GetBool("gasoline", "low_fuel_warning", GASOLINE_LOW_FUEL_WARNING);
    GASOLINE_LOW_FUEL_PERCENT = (float)ini.GetDouble("gasoline", "low_fuel_percent", GASOLINE_LOW_FUEL_PERCENT);
    GASOLINE_LOW_FUEL_WARNING_TIME = ini.GetInt("gasoline", "low_fuel_warning_time", GASOLINE_LOW_FUEL_WARNING_TIME);
    GASOLINE_RESERVE_ICON_ENABLED = ini.GetBool("gasoline", "reserve_icon_enabled", GASOLINE_RESERVE_ICON_ENABLED);
    GASOLINE_RESERVE_ICON_PERCENT = (float)ini.GetDouble("gasoline", "reserve_icon_percent", GASOLINE_RESERVE_ICON_PERCENT);
    GASOLINE_RESERVE_ICON_POS_X = (float)ini.GetDouble("gasoline", "reserve_icon_pos_x", GASOLINE_RESERVE_ICON_POS_X);
    GASOLINE_RESERVE_ICON_POS_Y = (float)ini.GetDouble("gasoline", "reserve_icon_pos_y", GASOLINE_RESERVE_ICON_POS_Y);
    GASOLINE_RESERVE_ICON_SCALE_X = (float)ini.GetDouble("gasoline", "reserve_icon_scale_x", GASOLINE_RESERVE_ICON_SCALE_X);
    GASOLINE_RESERVE_ICON_SCALE_Y = (float)ini.GetDouble("gasoline", "reserve_icon_scale_y", GASOLINE_RESERVE_ICON_SCALE_Y);

    // ===================== GASOLINE HELI =====================
    GASOLINE_HELI_ENABLED = ini.GetBool("gasoline heli", "enabled", GASOLINE_HELI_ENABLED);
    GASOLINE_HELI_LITERS_PER_1000M = (float)ini.GetDouble("gasoline heli", "litros_por_1000m", GASOLINE_HELI_LITERS_PER_1000M);
    GASOLINE_HELI_TANK_CAPACITY = (float)ini.GetDouble("gasoline heli", "capacidade_tanque", GASOLINE_HELI_TANK_CAPACITY);
    GASOLINE_HELI_SECONDS_PER_10_LITERS = (float)ini.GetDouble("gasoline heli", "tempo_por_10_litros", GASOLINE_HELI_SECONDS_PER_10_LITERS);
    GASOLINE_HELI_IDLE_LITERS_PER_MIN = (float)ini.GetDouble("gasoline heli", "idle_litros_por_min", GASOLINE_HELI_IDLE_LITERS_PER_MIN);
    GASOLINE_HELI_FUEL_TRUCK_ID = ini.GetInt("gasoline heli", "fuel_truck_id", GASOLINE_HELI_FUEL_TRUCK_ID);
    GASOLINE_HELI_LOW_FUEL_WARNING = ini.GetBool("gasoline heli", "low_fuel_warning", GASOLINE_HELI_LOW_FUEL_WARNING);
    GASOLINE_HELI_LOW_FUEL_PERCENT = (float)ini.GetDouble("gasoline heli", "low_fuel_percent", GASOLINE_HELI_LOW_FUEL_PERCENT);
    GASOLINE_HELI_LOW_FUEL_WARNING_TIME = ini.GetInt("gasoline heli", "low_fuel_warning_time", GASOLINE_HELI_LOW_FUEL_WARNING_TIME);
    GASOLINE_HELI_RESERVE_ICON_ENABLED = ini.GetBool("gasoline heli", "reserve_icon_enabled", GASOLINE_HELI_RESERVE_ICON_ENABLED);
    GASOLINE_HELI_RESERVE_ICON_PERCENT = (float)ini.GetDouble("gasoline heli", "reserve_icon_percent", GASOLINE_HELI_RESERVE_ICON_PERCENT);
    GASOLINE_HELI_RESERVE_ICON_POS_X = (float)ini.GetDouble("gasoline heli", "reserve_icon_pos_x", GASOLINE_HELI_RESERVE_ICON_POS_X);
    GASOLINE_HELI_RESERVE_ICON_POS_Y = (float)ini.GetDouble("gasoline heli", "reserve_icon_pos_y", GASOLINE_HELI_RESERVE_ICON_POS_Y);
    GASOLINE_HELI_RESERVE_ICON_SCALE_X = (float)ini.GetDouble("gasoline heli", "reserve_icon_scale_x", GASOLINE_HELI_RESERVE_ICON_SCALE_X);
    GASOLINE_HELI_RESERVE_ICON_SCALE_Y = (float)ini.GetDouble("gasoline heli", "reserve_icon_scale_y", GASOLINE_HELI_RESERVE_ICON_SCALE_Y);
    if (GASOLINE_HELI_TANK_CAPACITY < 5.0f) GASOLINE_HELI_TANK_CAPACITY = 5.0f;
    if (GASOLINE_HELI_SECONDS_PER_10_LITERS < 0.1f) GASOLINE_HELI_SECONDS_PER_10_LITERS = 0.1f;
    if (GASOLINE_HELI_FUEL_TRUCK_ID < 400) GASOLINE_HELI_FUEL_TRUCK_ID = 455;

    CREDITOS_ENABLED = ini.GetBool("creditos", "enabled", CREDITOS_ENABLED);
    CREDITOS_POS_X = (float)ini.GetDouble("creditos", "pos_x", CREDITOS_POS_X);
    CREDITOS_POS_Y = (float)ini.GetDouble("creditos", "pos_y", CREDITOS_POS_Y);
    CREDITOS_SIZE = (float)ini.GetDouble("creditos", "size", CREDITOS_SIZE);
    CREDITOS_MENU_STEP = ini.GetInt("creditos", "menu_step", CREDITOS_MENU_STEP);
    if (GASOLINE_BAR_WIDTH < 20.0f) GASOLINE_BAR_WIDTH = 20.0f;
    if (GASOLINE_BAR_HEIGHT < 8.0f) GASOLINE_BAR_HEIGHT = 8.0f;
    if (GASOLINE_FILL_SCALE_X < 0.1f) GASOLINE_FILL_SCALE_X = 0.1f;
    if (GASOLINE_FILL_SCALE_Y < 0.1f) GASOLINE_FILL_SCALE_Y = 0.1f;
    if (GASOLINE_ICON_SIZE < 8.0f) GASOLINE_ICON_SIZE = 8.0f;
    if (GASOLINE_TANK_CAPACITY < 5.0f) GASOLINE_TANK_CAPACITY = 5.0f;
    if (GASOLINE_MENU_STEP < 1) GASOLINE_MENU_STEP = 1;
    if (CREDITOS_SIZE < 8.0f) CREDITOS_SIZE = 8.0f;
    // ====================================================

    // Regrava o arquivo para incluir chaves novas (sem secao dualpatrol)
    SaveSettings();
}

void ModData::SaveSettings()
{
    // Garante pasta do mod
    CreateFolder(modFolderPath);

    auto pathSettings = GetFile("settings.ini");
    fileLog->Log(std::string("ModData::SaveSettings -> ") + pathSettings);

    IniReaderWriter ini;
    // Nao carrega o antigo de proposito: reescreve so as secoes do mod principal
    // (dualpatrol fica em data/dual_patrol/settings.ini)

    ini.SetInt("settings", "chase_vehicle_max_speed", CHASE_VEHICLE_MAX_SPEED);
    ini.SetInt("settings", "chase_police_max_speed", CHASE_POLICE_MAX_SPEED);
    ini.SetInt("settings", "chase_minimum_time_to_surrender", CHASE_MIN_TIME_TO_SURRENDER);
    ini.SetInt("settings", "auto_backup_enabled", AUTO_BACKUP_ENABLED);
    ini.SetInt("settings", "heli_messages", HELI_MESSAGES_ENABLED);
    ini.SetInt("settings", "qth_priority_enabled", QTH_PRIORITY_ENABLED);
    {
        std::string list;
        for (auto& k : QTH_PRIORITY_UNITS) { if (!list.empty()) list += "|"; list += k; }
        ini.Set("settings", "qth_priority_units", list);
    }
    ini.SetInt("settings", "transport_stop_distance", TRANSPORT_STOP_DISTANCE);
    ini.SetInt("settings", "silence_vehicle_check_voice", SILENCE_VEHICLE_CHECK_VOICE);
    VoiceSettings::Save(ini);
    ini.SetInt("settings", "show_run_stop_messages", SHOW_RUN_STOP_MESSAGES);
    ini.SetInt("settings", "show_screen_messages", SHOW_SCREEN_MESSAGES);
    ini.SetInt("settings", "reanimate_pos_x_cm", REANIMATE_POS_X_CM);
    ini.SetInt("settings", "reanimate_pos_y_cm", REANIMATE_POS_Y_CM);
    ini.SetInt("settings", "gps_auto_ocorrencia", GPS_AUTO_ROUTE_ENABLED);
    ini.SetInt("settings", "gps_missao_r", GPS_MISSION_R);
    ini.SetInt("settings", "gps_missao_g", GPS_MISSION_G);
    ini.SetInt("settings", "gps_missao_b", GPS_MISSION_B);
    ini.SetInt("settings", "gps_missao_a", GPS_MISSION_A);
    ini.SetInt("settings", "seconds_between_callouts", g_secondsBetweenCallouts);
    ini.SetBool("settings", "create_injured_ped", CREATE_INJURED_PED);
    ini.SetBool("partners", "auto_mira", g_partnerAutoAimEnabled);
    ini.SetBool("partners", "idle_armado", g_partnerIdleArmedEnabled);
    ini.SetBool("partners", "auto_abordagem", g_partnerAutoApproachEnabled);
    {
        static const char* aaNames[AA_COUNT] = { "revista", "rg", "cnh", "conversa" };
        for (int i = 0; i < AA_COUNT; i++)
        {
            ini.SetInt("auto_abordagem", std::string(aaNames[i]) + "_ordem", g_autoApproachOrder[i]);
            ini.SetInt("auto_abordagem", std::string(aaNames[i]) + "_tempo", g_autoApproachDelaySec[i]);
        }
    }
    ini.SetInt("partners", "skin_ped_id", g_partnerSavedSkinId);
    ini.SetInt("partners", "skin_index", g_partnerSavedSkinIndex);
    ini.SetBool("partners", "atribuir_funcao", g_partnerAssignRolesEnabled);
    ini.SetInt("partners", "motorista_funcao", g_partnerDriverRole);
    ini.SetInt("partners", "motorista_selecao", g_partnerDriverPick);   // V162
    ini.SetInt("partners", "motorista_modo", g_partnerDriverMode);
    ini.SetInt("partners", "manual_metodo", g_partnerManualMethod);   // V176
    ini.SetBool("partners", "duplo_clique_motorista_entra", g_partnerDoubleClickDriverEnter);   // V159
    ini.SetBool("partners", "widget_volante_ativo", g_partnerWheelWidgetEnabled);              // V161
    ini.SetInt("partners", "duplo_clique_ms", g_partnerDoubleClickMs);                         // V213
    ini.SetBool("partners", "motorista_nao_mexer_motor", g_partnerDriverNoEngine);   // V163
    ini.SetInt("partners", "banco_jogador", g_partnerPlayerSeat);                     // V164
    ini.SetBool("partners", "motorista_fica_viatura_v165", g_partnerStayInCar);
    ini.SetBool("partners", "desativar_entrada_auto", g_partnerNoAutoEnter);
    ini.SetBool("partners", "parceiro_agressivo", g_partnerAggressive);   // V220
    ini.SetInt("partners", "parceiro_agressivo_modo", g_partnerAggressiveTask ? 2 : (g_partnerAggressive ? 1 : 0));   // V230
    FuelAttendant::SaveSettings(ini);   // V233: [settings_extras]
    ini.SetInt("partners", "arma_parceiro_id", g_partnerSavedWeaponId);   // V230
    ini.SetBool("partners", "entrar_btn_dirige", g_partnerEnterBtnDrives);
    ini.SetBool("partners", "remap_ped_api", g_partnerRemapPedApi);
    ini.SetBool("settings", "tow_truck_siren", TOW_TRUCK_SIREN);
    ini.SetBool("settings", "disable_callouts_radio_sound", DISABLE_CALLOUTS_RADIO_SOUND);

    // Logs
    ini.SetBool("settings", "enable_log", g_enableLog);
    ini.SetBool("settings", "enable_deeplog", g_enableDeepLog);

    ini.SetBool("radio", "play_accept_callout_sound", RADIO_PLAY_ACCEPT_CALLOUT_SOUND);
    ini.SetInt("radio", "callout_volume", RADIO_CALLOUT_VOLUME);
    ini.SetInt("radio", "callout_distance", RADIO_CALLOUT_DISTANCE);
    ini.SetBool("radio", "vehicle_radio_enabled", RADIO_VEHICLE_RADIO_ENABLED);
    ini.SetInt("radio", "sound_index", RADIO_SOUND_INDEX);
    ini.SetInt("radio", "sound_volume", RADIO_SOUND_VOLUME);
    ini.SetInt("radio", "sound_distance", RADIO_SOUND_DISTANCE);
    ini.SetBool("radio", "fp_reduce_enabled", RADIO_FP_REDUCE_ENABLED);
    ini.SetBool("radio", "fp_reduce_outside", RADIO_FP_REDUCE_OUTSIDE);
    ini.SetInt("radio", "fp_volume_radio", RADIO_FP_VOLUME_RADIO);
    ini.SetInt("radio", "fp_volume_callout", RADIO_FP_VOLUME_CALLOUT);

    ini.SetInt("callouts", "ui_style", CALLOUT_UI_STYLE);
    ini.SetInt("callouts", "ui_duration_ms", CALLOUT_UI_DURATION_MS);
    ini.SetInt("callouts", "ui_pos_x", CALLOUT_UI_POS_X);
    ini.SetInt("callouts", "ui_pos_y", CALLOUT_UI_POS_Y);
    ini.SetInt("callouts", "ui_size", CALLOUT_UI_SIZE);
    ini.SetInt("callouts", "ui_anim", CALLOUT_UI_ANIM);
    ini.SetInt("callouts", "ui_anim_ms", CALLOUT_UI_ANIM_MS);
    ini.SetInt("callouts", "frisk_ui_style", FRISK_UI_STYLE);
    ini.SetInt("callouts", "frisk_ui_max_popups", FRISK_UI_MAX_POPUPS);
    ini.SetInt("callouts", "frisk_ui_popup_gap", FRISK_UI_POPUP_GAP);
    ini.SetInt("callouts", "frisk_ui_duration_ms", FRISK_UI_DURATION_MS);
    ini.SetInt("callouts", "ui_badge_code", CALLOUT_UI_BADGE_CODE);
    ini.SetInt("settings", "flee_during_approach_min_seconds", FLEE_DURING_APPROACH_MIN_SECONDS);
    ini.SetInt("settings", "flee_during_approach_max_seconds", FLEE_DURING_APPROACH_MAX_SECONDS);

    ini.SetDouble("chances", "chance_of_beeing_wanted_by_justice", CHANCE_BEEING_WANTED_BY_JUSTICE);
    ini.SetDouble("chances", "chance_of_fleeing_when_irregular", CHANCE_FLEE_WHEN_IRREGULAR);
    ini.SetDouble("chances", "chance_of_suspect_running_away_when_vehicle_is_irregular", CHANCE_FLEE_WHEN_IRREGULAR);
    ini.SetDouble("chances", "chance_of_vehicle_stolen", CHANCE_VEHICLE_STOLEN);
    ini.SetDouble("chances", "chance_of_vehicle_document_expired", CHANCE_VEHICLE_DOCUMENT_EXPIRED);
    ini.SetDouble("chances", "chance_of_fleeing_on_foot_after_crash", CHANCE_FLEE_ON_FOOT_AFTER_CRASH);
    ini.SetDouble("chances", "chance_of_exiting_vehicle_when_shot", CHANCE_EXIT_VEHICLE_WHEN_SHOT);
    ini.SetInt("aux_functions", "chase_join_by_passing_patrol", AUX_CHASE_JOIN);
    ini.SetDouble("aux_functions", "chase_join_chance", AUX_CHASE_JOIN_CHANCE);
    ini.SetDouble("chances", "chance_of_criminal_try_to_kill_cops_when_pulled_over", CHANCE_CRIMINAL_KILL_COPS);
    ini.SetDouble("chances", "chance_of_pedestrian_running_away_when_approached", CHANCE_PEDESTRIAN_RUNNING_AWAY_WHEN_APPROACHED);
    ini.SetDouble("chances", "chance_of_fleeing_during_approach", CHANCE_FLEE_DURING_APPROACH);
    ini.SetDouble("chances", "chance_of_fleeing_driving_during_approach", CHANCE_FLEE_DRIVING_DURING_APPROACH);
    ini.SetDouble("chances", "chance_of_kidnap_drive_off", CHANCE_KIDNAP_DRIVE_OFF);
    ini.SetDouble("chances", "chance_of_kidnap_flee_on_pullover", CHANCE_KIDNAP_FLEE_ON_PULLOVER);
    ini.SetDouble("chances", "chance_of_medic_reanimate_success", CHANCE_MEDIC_REANIMATE_SUCCESS);
    ini.SetInt("settings", "kidnap_wait_min_seconds", KIDNAP_WAIT_MIN_SECONDS);
    ini.SetInt("settings", "kidnap_wait_max_seconds", KIDNAP_WAIT_MAX_SECONDS);
    ini.SetInt("settings", "kidnap_show_vehicle_blip", KIDNAP_SHOW_VEHICLE_BLIP);
    ini.SetInt("settings", "flee_driving_during_approach_min_seconds", FLEE_DRIVING_DURING_APPROACH_MIN_SECONDS);
    ini.SetInt("settings", "flee_driving_during_approach_max_seconds", FLEE_DRIVING_DURING_APPROACH_MAX_SECONDS);
    ini.SetInt("settings", "flee_task_min_seconds", FLEE_TASK_MIN_SECONDS);
    ini.SetInt("settings", "flee_task_max_seconds", FLEE_TASK_MAX_SECONDS);
    ini.SetInt("settings", "vehicle_stopped_exit_seconds", VEHICLE_STOPPED_EXIT_SECONDS);
    ini.SetDouble("settings", "chase_min_flee_distance", CHASE_MIN_FLEE_DISTANCE);
    ini.SetDouble("settings", "chase_max_flee_distance", CHASE_MAX_FLEE_DISTANCE);
    ini.SetDouble("settings", "flee_stopped_surrender_seconds", FLEE_STOPPED_SURRENDER_SECONDS);
    ini.SetDouble("settings", "chase_stopped_exit_chance_step", CHASE_STOPPED_EXIT_CHANCE_STEP);

    ini.Set("widgets", "pullover_x", std::to_string((int)WIDGET_PULLOVER_X));
    ini.Set("widgets", "pullover_y", std::to_string((int)WIDGET_PULLOVER_Y));
    ini.Set("widgets", "pullover_size", std::to_string((int)WIDGET_PULLOVER_SIZE));
    ini.Set("widgets", "radio_x", std::to_string((int)WIDGET_RADIO_X));
    ini.Set("widgets", "radio_y", std::to_string((int)WIDGET_RADIO_Y));
    ini.Set("widgets", "radio_size", std::to_string((int)WIDGET_RADIO_SIZE));
    ini.SetInt("widgets", "menu_step", WIDGET_MENU_STEP);


    ini.SetInt("callouts", "weight_atm", CALLOUT_WEIGHT_ATM);
    ini.SetInt("callouts", "weight_stolen_car", CALLOUT_WEIGHT_STOLEN_CAR);
    ini.SetInt("callouts", "weight_abandoned_car", CALLOUT_WEIGHT_ABANDONED_CAR);
    ini.SetInt("callouts", "weight_drug_dealer", CALLOUT_WEIGHT_DRUG_DEALER);
    ini.SetInt("callouts", "weight_home_invasion", CALLOUT_WEIGHT_HOME_INVASION);
    ini.SetInt("callouts", "weight_kidnap", CALLOUT_WEIGHT_KIDNAP);
    ini.SetInt("callouts", "weight_bank_robbery", CALLOUT_WEIGHT_BANK_ROBBERY);
    ini.SetInt("callouts", "weight_armored_car", CALLOUT_WEIGHT_ARMORED_CAR);
    ini.SetInt("callouts", "weight_wanted_search", CALLOUT_WEIGHT_WANTED_SEARCH);
    ini.SetInt("callouts", "weight_shootout", CALLOUT_WEIGHT_SHOOTOUT);
    ini.SetInt("callouts", "weight_favela_shootout", CALLOUT_WEIGHT_FAVELA_SHOOTOUT);
    ini.SetInt("callouts", "weight_ambush_police_car", CALLOUT_WEIGHT_AMBUSH_POLICE_CAR);

    ini.SetInt("callouts", "level_atm", CALLOUT_LEVEL_ATM);
    ini.SetInt("callouts", "level_stolen_car", CALLOUT_LEVEL_STOLEN_CAR);
    ini.SetInt("callouts", "level_abandoned_car", CALLOUT_LEVEL_ABANDONED_CAR);
    ini.SetInt("callouts", "level_drug_dealer", CALLOUT_LEVEL_DRUG_DEALER);
    ini.SetInt("callouts", "level_home_invasion", CALLOUT_LEVEL_HOME_INVASION);
    ini.SetInt("callouts", "level_kidnap", CALLOUT_LEVEL_KIDNAP);
    ini.SetInt("callouts", "level_bank_robbery", CALLOUT_LEVEL_BANK_ROBBERY);
    ini.SetInt("callouts", "level_armored_car", CALLOUT_LEVEL_ARMORED_CAR);
    ini.SetInt("callouts", "level_wanted_search", CALLOUT_LEVEL_WANTED_SEARCH);
    ini.SetInt("callouts", "level_shootout", CALLOUT_LEVEL_SHOOTOUT);
    ini.SetInt("callouts", "level_favela_shootout", CALLOUT_LEVEL_FAVELA_SHOOTOUT);
    ini.SetInt("callouts", "level_ambush_police_car", CALLOUT_LEVEL_AMBUSH_POLICE_CAR);
    ini.SetInt("callouts", "selected_callout_level", CALLOUT_LEVEL_FILTER);
    ini.SetInt("resgate", "seconds_between_callouts", RESCUE_SECONDS_BETWEEN_CALLOUTS);
    ini.SetInt("resgate", "hospital_hold_ms", RESCUE_HOSPITAL_HOLD_MS);
    ini.SetInt("resgate", "far_callouts", RESCUE_FAR_CALLOUTS);
    ini.SetInt("resgate", "far_min_meters", RESCUE_FAR_MIN_METERS);
    ini.SetInt("resgate", "far_max_meters", RESCUE_FAR_MAX_METERS);
    ini.SetInt("resgate", "spawn_emergency_near_victim", RESCUE_SPAWN_EMERGENCY_NEAR_VICTIM);
    ini.SetInt("resgate", "veiculo_de_ambulancia", RESCUE_SPAWN_AMBULANCE);
    ini.SetInt("policia_cientifica", "seconds_between_callouts", SCIENCE_SECONDS_BETWEEN_CALLOUTS);
    ini.SetInt("policia_cientifica", "far_callouts", SCIENCE_FAR_CALLOUTS);
    ini.SetInt("policia_cientifica", "far_min_meters", SCIENCE_FAR_MIN_METERS);
    ini.SetInt("policia_cientifica", "far_max_meters", SCIENCE_FAR_MAX_METERS);
    ini.SetInt("policia_cientifica", "vehicle_model_id", SCIENCE_VEHICLE_MODEL_ID);
    ini.SetInt("policia_cientifica", "ped_model_id", SCIENCE_PED_MODEL_ID);
    ini.SetInt("policia_cientifica", "vehicle_occupants", SCIENCE_VEHICLE_OCCUPANTS);
    ini.SetInt("bombeiros", "seconds_between_callouts", FIRE_SECONDS_BETWEEN_CALLOUTS);
    ini.SetInt("bombeiros", "far_callouts", FIRE_FAR_CALLOUTS);
    ini.SetInt("bombeiros", "far_min_meters", FIRE_FAR_MIN_METERS);
    ini.SetInt("bombeiros", "far_max_meters", FIRE_FAR_MAX_METERS);
    ini.SetDouble("resgate", "chance_of_reanimate_success", RESCUE_REANIMATE_SUCCESS);


    ini.SetInt("callouts", "accept_callouts_other_cities", g_acceptCalloutsOtherCities);
    ini.SetDouble("chances", "chance_of_wanted_search_use_house_location", CHANCE_WANTED_SEARCH_USE_HOUSE);
    ini.SetDouble("chances", "chance_wanted_search_armed", CHANCE_WANTED_SEARCH_ARMED);
    ini.SetDouble("chances", "chance_of_armed_surrender", CHANCE_ARMED_SURRENDER);
    ini.SetInt("callouts", "aguia_no_banco", g_aguiaNoBanco);

    ini.SetInt("aguia_favela", "enabled", AGUIA_FAVELA_ENABLED);
    ini.SetInt("aguia_favela", "model_id", AGUIA_FAVELA_MODEL_ID);
    ini.SetInt("aguia_favela", "height", AGUIA_FAVELA_HEIGHT);
    ini.SetInt("aguia_favela", "radius", AGUIA_FAVELA_RADIUS);
    ini.SetInt("aguia_favela", "speed", AGUIA_FAVELA_SPEED);
    ini.SetInt("aguia_favela", "angle", AGUIA_FAVELA_ANGLE);
    ini.SetInt("aguia_favela", "direction", AGUIA_FAVELA_DIRECTION);

    // Nova categoria: veiculo roubado na regiao
    ini.SetInt("stolen_nearby", "interval_seconds", STOLEN_NEARBY_INTERVAL_SECONDS);
    ini.SetDouble("stolen_nearby", "chance", STOLEN_NEARBY_CHANCE);
    ini.SetInt("stolen_nearby", "show_blip_3d", STOLEN_NEARBY_SHOW_BLIP_3D);
    ini.SetInt("stolen_nearby", "blip_3d_seconds", STOLEN_NEARBY_BLIP_3D_SECONDS);
    ini.SetInt("stolen_nearby", "show_big_circle", STOLEN_NEARBY_SHOW_BIG_CIRCLE);
    ini.SetDouble("stolen_nearby", "weapon_chance", STOLEN_NEARBY_WEAPON_CHANCE);

    ini.SetInt("robbery_nearby", "enabled", ROBBERY_NEARBY_ENABLED);
    ini.SetInt("robbery_nearby", "interval_seconds", ROBBERY_NEARBY_INTERVAL_SECONDS);
    ini.SetDouble("robbery_nearby", "chance", ROBBERY_NEARBY_CHANCE);
    ini.SetDouble("robbery_nearby", "flee_chance", ROBBERY_NEARBY_FLEE_CHANCE);

    // Eventos aleatorios
    ini.SetInt("random_events", "enabled", RANDOM_EVENTS_ENABLED);
    ini.SetInt("random_events", "interval_seconds", RANDOM_EVENTS_INTERVAL_SECONDS);
    ini.SetDouble("random_events", "chance", RANDOM_EVENTS_CHANCE);
    ini.SetInt("random_events", "bike_escape", RANDOM_EVENT_BIKE_ENABLED);
    ini.SetInt("random_events", "ped_runs_away", RANDOM_EVENT_RUN_ENABLED);
    ini.SetInt("random_events", "ped_shoots", RANDOM_EVENT_SHOOT_ENABLED);

    ini.SetInt("blips", "show_blip_3d_emergency", SHOW_BLIP_3D_EMERGENCY);
    ini.SetInt("blips", "show_blip_radar_emergency", SHOW_BLIP_RADAR_EMERGENCY);
    ini.SetInt("blips", "show_blip_3d_criminal", SHOW_BLIP_3D_CRIMINAL);
    ini.SetInt("blips", "show_blip_radar_criminal", SHOW_BLIP_RADAR_CRIMINAL);
    ini.SetInt("blips", "show_blip_3d_station", SHOW_BLIP_3D_STATION);
    ini.SetInt("blips", "police_circle_scale", POLICE_CIRCLE_SCALE);
    ini.SetInt("blips", "police_hide_circle", POLICE_HIDE_CIRCLE);
    ini.SetInt("blips", "hospital_circle_scale", HOSPITAL_CIRCLE_SCALE);
    ini.SetInt("blips", "hospital_hide_circle", HOSPITAL_HIDE_CIRCLE);
    ini.SetInt("blips", "gas_circle_scale", GAS_CIRCLE_SCALE);
    ini.SetInt("blips", "gas_hide_circle", GAS_HIDE_CIRCLE);
    {
        std::ostringstream os;
        os << std::fixed << std::setprecision(4) << BLIP_SIZE_RADAR;
        ini.Set("blips", "blip_size_radar", os.str());
    }
    {
        std::ostringstream os;
        os << std::fixed << std::setprecision(4) << BLIP_SIZE_PAUSE;
        ini.Set("blips", "blip_size_pause", os.str());
    }
    {
        std::ostringstream os;
        os << std::fixed << std::setprecision(1) << LOCATION_BLIP_MAX_DIST;
        ini.Set("blips", "location_max_distance", os.str());
    }
    ini.SetInt("callouts", "weight_pursuit", CALLOUT_WEIGHT_PURSUIT);
    ini.SetInt("callouts", "level_pursuit", CALLOUT_LEVEL_PURSUIT);


    ini.SetDouble("widgets", "position_x", g_widgetsStartPosition.x);
    ini.SetDouble("widgets", "position_y", g_widgetsStartPosition.y);

    // ===================== GASOLINE =====================
    ini.SetBool("gasoline", "enabled", GASOLINE_ENABLED);
    ini.SetBool("gasoline", "show_refuel_marker", GASOLINE_SHOW_REFUEL_MARKER);
    ini.SetBool("gasoline", "show_border", GASOLINE_SHOW_BORDER);
    ini.SetBool("gasoline", "show_icon", GASOLINE_SHOW_ICON);
    ini.SetBool("gasoline", "show_world_blip", GASOLINE_SHOW_WORLD_BLIP);
    ini.SetDouble("gasoline", "bar_pos_x", GASOLINE_BAR_POS_X);
    ini.SetDouble("gasoline", "bar_pos_y", GASOLINE_BAR_POS_Y);
    ini.SetDouble("gasoline", "bar_width", GASOLINE_BAR_WIDTH);
    ini.SetDouble("gasoline", "bar_height", GASOLINE_BAR_HEIGHT);
    ini.SetDouble("gasoline", "fill_scale_x", GASOLINE_FILL_SCALE_X);
    ini.SetDouble("gasoline", "fill_scale_y", GASOLINE_FILL_SCALE_Y);
    ini.SetDouble("gasoline", "icon_pos_x", GASOLINE_ICON_POS_X);
    ini.SetDouble("gasoline", "icon_pos_y", GASOLINE_ICON_POS_Y);
    ini.SetDouble("gasoline", "icon_size", GASOLINE_ICON_SIZE);
    ini.SetDouble("gasoline", "icon_scale_x", GASOLINE_ICON_SCALE_X);
    ini.SetDouble("gasoline", "icon_scale_y", GASOLINE_ICON_SCALE_Y);
    ini.SetDouble("gasoline", "litros_por_1000m", GASOLINE_LITERS_PER_1000M);
    ini.SetDouble("gasoline", "bg_scale_x", GASOLINE_BG_SCALE_X);
    ini.SetDouble("gasoline", "bg_scale_y", GASOLINE_BG_SCALE_Y);
    ini.SetDouble("gasoline", "fill_pos_x", GASOLINE_FILL_POS_X);
    ini.SetDouble("gasoline", "fill_pos_y", GASOLINE_FILL_POS_Y);
    ini.SetBool("gasoline", "use_custom_color", GASOLINE_USE_CUSTOM_COLOR);
    ini.SetInt("gasoline", "custom_r", GASOLINE_CUSTOM_R);
    ini.SetInt("gasoline", "custom_g", GASOLINE_CUSTOM_G);
    ini.SetInt("gasoline", "custom_b", GASOLINE_CUSTOM_B);
    ini.SetInt("gasoline", "menu_step", GASOLINE_MENU_STEP);
    ini.SetDouble("gasoline", "capacidade_tanque", GASOLINE_TANK_CAPACITY);
    ini.SetDouble("gasoline", "tempo_por_10_litros", GASOLINE_SECONDS_PER_10_LITERS);
    ini.SetDouble("gasoline", "idle_litros_por_min", GASOLINE_IDLE_LITERS_PER_MIN);
    ini.SetBool("gasoline", "low_fuel_warning", GASOLINE_LOW_FUEL_WARNING);
    ini.SetDouble("gasoline", "low_fuel_percent", GASOLINE_LOW_FUEL_PERCENT);
    ini.SetInt("gasoline", "low_fuel_warning_time", GASOLINE_LOW_FUEL_WARNING_TIME);
    ini.SetBool("gasoline", "reserve_icon_enabled", GASOLINE_RESERVE_ICON_ENABLED);
    ini.SetDouble("gasoline", "reserve_icon_percent", GASOLINE_RESERVE_ICON_PERCENT);
    ini.SetDouble("gasoline", "reserve_icon_pos_x", GASOLINE_RESERVE_ICON_POS_X);
    ini.SetDouble("gasoline", "reserve_icon_pos_y", GASOLINE_RESERVE_ICON_POS_Y);
    ini.SetDouble("gasoline", "reserve_icon_scale_x", GASOLINE_RESERVE_ICON_SCALE_X);
    ini.SetDouble("gasoline", "reserve_icon_scale_y", GASOLINE_RESERVE_ICON_SCALE_Y);

    // Secao separada: gasolina de helicopteros e avioes
    ini.SetBool("gasoline heli", "enabled", GASOLINE_HELI_ENABLED);
    ini.SetDouble("gasoline heli", "litros_por_1000m", GASOLINE_HELI_LITERS_PER_1000M);
    ini.SetDouble("gasoline heli", "capacidade_tanque", GASOLINE_HELI_TANK_CAPACITY);
    ini.SetDouble("gasoline heli", "tempo_por_10_litros", GASOLINE_HELI_SECONDS_PER_10_LITERS);
    ini.SetDouble("gasoline heli", "idle_litros_por_min", GASOLINE_HELI_IDLE_LITERS_PER_MIN);
    ini.SetInt("gasoline heli", "fuel_truck_id", GASOLINE_HELI_FUEL_TRUCK_ID);
    ini.SetBool("gasoline heli", "low_fuel_warning", GASOLINE_HELI_LOW_FUEL_WARNING);
    ini.SetDouble("gasoline heli", "low_fuel_percent", GASOLINE_HELI_LOW_FUEL_PERCENT);
    ini.SetInt("gasoline heli", "low_fuel_warning_time", GASOLINE_HELI_LOW_FUEL_WARNING_TIME);
    ini.SetBool("gasoline heli", "reserve_icon_enabled", GASOLINE_HELI_RESERVE_ICON_ENABLED);
    ini.SetDouble("gasoline heli", "reserve_icon_percent", GASOLINE_HELI_RESERVE_ICON_PERCENT);
    ini.SetDouble("gasoline heli", "reserve_icon_pos_x", GASOLINE_HELI_RESERVE_ICON_POS_X);
    ini.SetDouble("gasoline heli", "reserve_icon_pos_y", GASOLINE_HELI_RESERVE_ICON_POS_Y);
    ini.SetDouble("gasoline heli", "reserve_icon_scale_x", GASOLINE_HELI_RESERVE_ICON_SCALE_X);
    ini.SetDouble("gasoline heli", "reserve_icon_scale_y", GASOLINE_HELI_RESERVE_ICON_SCALE_Y);
    ini.SetBool("gasoline heli", "reserve_sound_enabled", GASOLINE_HELI_RESERVE_SOUND_ENABLED);
    ini.SetInt("gasoline heli", "refuel_bar_r", GASOLINE_HELI_REFUEL_BAR_R);
    ini.SetInt("gasoline heli", "refuel_bar_g", GASOLINE_HELI_REFUEL_BAR_G);
    ini.SetInt("gasoline heli", "refuel_bar_b", GASOLINE_HELI_REFUEL_BAR_B);

    ini.SetBool("creditos", "enabled", CREDITOS_ENABLED);
    ini.SetDouble("creditos", "pos_x", CREDITOS_POS_X);
    ini.SetDouble("creditos", "pos_y", CREDITOS_POS_Y);
    ini.SetDouble("creditos", "size", CREDITOS_SIZE);
    ini.SetInt("creditos", "menu_step", CREDITOS_MENU_STEP);
    // ====================================================


    bool ok = ini.SaveToFile(pathSettings);
    if (!ok)
    {
        fileLog->Error(std::string("ModData::SaveSettings FALHOU ao gravar: ") + pathSettings);
        // fallback ofstream direto
        std::ofstream f(pathSettings);
        if (f.is_open())
        {
            f << "[settings]\n";
            f << "chase_vehicle_max_speed = " << CHASE_VEHICLE_MAX_SPEED << "\n";
            f << "chase_police_max_speed = " << CHASE_POLICE_MAX_SPEED << "\n";
            f << "chase_minimum_time_to_surrender = " << CHASE_MIN_TIME_TO_SURRENDER << "\n";
            f << "seconds_between_callouts = " << g_secondsBetweenCallouts << "\n";
            f << "create_injured_ped = " << (CREATE_INJURED_PED ? 1 : 0) << "\n";
            f << "disable_callouts_radio_sound = " << (DISABLE_CALLOUTS_RADIO_SOUND ? 1 : 0) << "\n";
            f << "enable_log = " << (g_enableLog ? 1 : 0) << "\n";
            f << "enable_deeplog = " << (g_enableDeepLog ? 1 : 0) << "\n";
            f << "\n[radio]\n";
            f << "play_accept_callout_sound = " << (RADIO_PLAY_ACCEPT_CALLOUT_SOUND ? 1 : 0) << "\n";
            f << "callout_volume = " << RADIO_CALLOUT_VOLUME << "\n";
            f << "callout_distance = " << RADIO_CALLOUT_DISTANCE << "\n";
            f << "vehicle_radio_enabled = " << (RADIO_VEHICLE_RADIO_ENABLED ? 1 : 0) << "\n";
            f << "sound_index = " << RADIO_SOUND_INDEX << "\n";
            f << "sound_volume = " << RADIO_SOUND_VOLUME << "\n";
            f << "sound_distance = " << RADIO_SOUND_DISTANCE << "\n";
            f << "fp_reduce_enabled = " << (RADIO_FP_REDUCE_ENABLED ? 1 : 0) << "  ; reduz o volume em 1a pessoa dentro do veiculo\n";
            f << "fp_reduce_outside = " << (RADIO_FP_REDUCE_OUTSIDE ? 1 : 0) << "  ; reduz tambem em 1a pessoa fora do veiculo\n";
            f << "fp_volume_radio = " << RADIO_FP_VOLUME_RADIO << "  ; 10..200 (100 = metade da 3a pessoa)\n";
            f << "fp_volume_callout = " << RADIO_FP_VOLUME_CALLOUT << "  ; 10..200 (100 = metade da 3a pessoa)\n";
            f << "flee_during_approach_min_seconds = " << FLEE_DURING_APPROACH_MIN_SECONDS << "\n";
            f << "flee_during_approach_max_seconds = " << FLEE_DURING_APPROACH_MAX_SECONDS << "\n";
            f << "flee_driving_during_approach_min_seconds = " << FLEE_DRIVING_DURING_APPROACH_MIN_SECONDS << "\n";
            f << "flee_driving_during_approach_max_seconds = " << FLEE_DRIVING_DURING_APPROACH_MAX_SECONDS << "\n";
            f << "flee_task_min_seconds = " << FLEE_TASK_MIN_SECONDS << "  ; duracao minima da fuga (s)\n";
            f << "flee_task_max_seconds = " << FLEE_TASK_MAX_SECONDS << "  ; duracao maxima da fuga (s)\n";
            f << "vehicle_stopped_exit_seconds = " << VEHICLE_STOPPED_EXIT_SECONDS << "  ; parado N s = desce do carro (nao fuga)\n";
            f << "chase_min_flee_distance = " << CHASE_MIN_FLEE_DISTANCE << "  ; metros: distancia minima de fuga antes de poder parar/descer\n";
            f << "chase_max_flee_distance = " << CHASE_MAX_FLEE_DISTANCE << "  ; metros: distancia maxima, alem disso o carro some\n";
            f << "flee_stopped_surrender_seconds = " << FLEE_STOPPED_SURRENDER_SECONDS << "  ; fuga: tempo parado (s) por intervalo; a cada intervalo parado a chance de descer sobe\n";
            f << "chase_stopped_exit_chance_step = " << CHASE_STOPPED_EXIT_CHANCE_STEP << "  ; quanto a chance de descer sobe a cada intervalo parado (0.25 = 25%, 50%, 75%, 100%)\n\n";
            f << "[chances]\n";
            f << "chance_of_beeing_wanted_by_justice = " << CHANCE_BEEING_WANTED_BY_JUSTICE << "\n";
            f << "chance_of_fleeing_when_irregular = " << CHANCE_FLEE_WHEN_IRREGULAR << "\n";
            f << "chance_of_suspect_running_away_when_vehicle_is_irregular = " << CHANCE_FLEE_WHEN_IRREGULAR << "\n";
            f << "chance_of_vehicle_stolen = " << CHANCE_VEHICLE_STOLEN << "  ; chance do veiculo nascer roubado (1.0 = sempre)\n";
            f << "chance_of_vehicle_document_expired = " << CHANCE_VEHICLE_DOCUMENT_EXPIRED << "  ; chance do documento nascer vencido (1.0 = sempre)\n";
            f << "chance_of_fleeing_on_foot_after_crash = " << CHANCE_FLEE_ON_FOOT_AFTER_CRASH << "  ; (IGNORADO) bateu/caiu da moto: agora SEMPRE corre; so dano do jogador rende\n";
            f << "chance_of_exiting_vehicle_when_shot = " << CHANCE_EXIT_VEHICLE_WHEN_SHOT << "  ; chance do fugitivo sair do veiculo ao ser alvejado (0.0 a 1.0)\n";
            f << "chance_of_criminal_try_to_kill_cops_when_pulled_over = " << CHANCE_CRIMINAL_KILL_COPS << "\n";
            f << "chance_of_pedestrian_running_away_when_approached = " << CHANCE_PEDESTRIAN_RUNNING_AWAY_WHEN_APPROACHED << "\n";
            f << "chance_of_fleeing_during_approach = " << CHANCE_FLEE_DURING_APPROACH << "\n";
            f << "chance_of_fleeing_driving_during_approach = " << CHANCE_FLEE_DRIVING_DURING_APPROACH << "\n";
            f << "chance_of_kidnap_drive_off = " << CHANCE_KIDNAP_DRIVE_OFF << "\n";
            f << "chance_of_kidnap_flee_on_pullover = " << CHANCE_KIDNAP_FLEE_ON_PULLOVER << "\n\n";
            f << "[callouts]\n";
            f << "weight_atm = " << CALLOUT_WEIGHT_ATM << "\n";
            f << "weight_stolen_car = " << CALLOUT_WEIGHT_STOLEN_CAR << "\n";
            f << "weight_abandoned_car = " << CALLOUT_WEIGHT_ABANDONED_CAR << "\n";
            f << "weight_drug_dealer = " << CALLOUT_WEIGHT_DRUG_DEALER << "\n";
            f << "weight_home_invasion = " << CALLOUT_WEIGHT_HOME_INVASION << "\n";
            f << "weight_kidnap = " << CALLOUT_WEIGHT_KIDNAP << "\n";
            f << "weight_bank_robbery = " << CALLOUT_WEIGHT_BANK_ROBBERY << "\n";
            f << "weight_favela_shootout = " << CALLOUT_WEIGHT_FAVELA_SHOOTOUT << "\n";
            f << "weight_ambush_police_car = " << CALLOUT_WEIGHT_AMBUSH_POLICE_CAR << "\n";
            f << "weight_armored_car = " << CALLOUT_WEIGHT_ARMORED_CAR << "\n";
            f << "aguia_no_banco = " << g_aguiaNoBanco << "  ; 1=aguia auto no banco, 0=nao\n";
            f << "ui_style = " << CALLOUT_UI_STYLE << "  ; 0=padrao 1=novo 2=ambos\n";
            f << "ui_duration_ms = " << CALLOUT_UI_DURATION_MS << "\n";
            f << "ui_pos_x = " << CALLOUT_UI_POS_X << "\n";
            f << "ui_pos_y = " << CALLOUT_UI_POS_Y << "\n";
            f << "ui_size = " << CALLOUT_UI_SIZE << "\n";
            f << "ui_anim = " << CALLOUT_UI_ANIM << "  ; 0=off 1=cima 2=baixo 3=esq 4=dir 5=fade\n";
            f << "ui_anim_ms = " << CALLOUT_UI_ANIM_MS << "\n";
            f << "frisk_ui_style = " << FRISK_UI_STYLE << "  ; 0=menu 1=painel 2=ambos\n";
            f << "frisk_ui_max_popups = " << FRISK_UI_MAX_POPUPS << "  ; 1..5 pop-ups simultaneos\n";
            f << "frisk_ui_popup_gap = " << FRISK_UI_POPUP_GAP << "  ; 0..50 espaco entre pop-ups\n";
            f << "frisk_ui_duration_ms = " << FRISK_UI_DURATION_MS << "  ; 3000..60000 tempo pop-ups\n";
            f << "ui_badge_code = " << CALLOUT_UI_BADGE_CODE << "  ; 0=911 1=190 2=192 3=193 4=197 5=153\n\n";
            f << "veiculo_de_ambulancia = " << RESCUE_SPAWN_AMBULANCE << "\n\n";
            f << "[policia_cientifica]\n";
            f << "seconds_between_callouts = " << SCIENCE_SECONDS_BETWEEN_CALLOUTS << "\n";
            f << "far_callouts = " << SCIENCE_FAR_CALLOUTS << "\n";
            f << "far_min_meters = " << SCIENCE_FAR_MIN_METERS << "\n";
            f << "far_max_meters = " << SCIENCE_FAR_MAX_METERS << "\n";
            f << "vehicle_model_id = " << SCIENCE_VEHICLE_MODEL_ID << "\n";
            f << "ped_model_id = " << SCIENCE_PED_MODEL_ID << "\n";
            f << "vehicle_occupants = " << SCIENCE_VEHICLE_OCCUPANTS << "\n";
            f << "\n[bombeiros]\n";
            f << "seconds_between_callouts = " << FIRE_SECONDS_BETWEEN_CALLOUTS << "\n";
            f << "far_callouts = " << FIRE_FAR_CALLOUTS << "\n";
            f << "far_min_meters = " << FIRE_FAR_MIN_METERS << "\n";
            f << "far_max_meters = " << FIRE_FAR_MAX_METERS << "\n";

            f << "[widgets]\n";
            f << "position_x = " << g_widgetsStartPosition.x << "\n";
            f << "position_y = " << g_widgetsStartPosition.y << "\n\n";
            f << "[gasoline]\n";
            f << "enabled = " << (GASOLINE_ENABLED ? 1 : 0) << "\n";
            f << "show_refuel_marker = " << (GASOLINE_SHOW_REFUEL_MARKER ? 1 : 0) << "\n";
            f << "show_border = " << (GASOLINE_SHOW_BORDER ? 1 : 0) << "\n";
            f << "show_icon = " << (GASOLINE_SHOW_ICON ? 1 : 0) << "\n";
            f << "show_world_blip = " << (GASOLINE_SHOW_WORLD_BLIP ? 1 : 0) << "\n";
            f << "bar_pos_x = " << GASOLINE_BAR_POS_X << "\n";
            f << "bar_pos_y = " << GASOLINE_BAR_POS_Y << "\n";
            f << "bar_width = " << GASOLINE_BAR_WIDTH << "\n";
            f << "bar_height = " << GASOLINE_BAR_HEIGHT << "\n";
            f << "fill_scale_x = " << GASOLINE_FILL_SCALE_X << "\n";
            f << "fill_scale_y = " << GASOLINE_FILL_SCALE_Y << "\n";
            f << "icon_pos_x = " << GASOLINE_ICON_POS_X << "\n";
            f << "icon_pos_y = " << GASOLINE_ICON_POS_Y << "\n";
            f << "icon_size = " << GASOLINE_ICON_SIZE << "\n";
            f << "icon_scale_x = " << GASOLINE_ICON_SCALE_X << "\n";
            f << "icon_scale_y = " << GASOLINE_ICON_SCALE_Y << "\n";
            f << "litros_por_1000m = " << GASOLINE_LITERS_PER_1000M << "\n";
            f << "bg_scale_x = " << GASOLINE_BG_SCALE_X << "\n";
            f << "bg_scale_y = " << GASOLINE_BG_SCALE_Y << "\n";
            f << "fill_pos_x = " << GASOLINE_FILL_POS_X << "\n";
            f << "fill_pos_y = " << GASOLINE_FILL_POS_Y << "\n";
            f << "use_custom_color = " << (GASOLINE_USE_CUSTOM_COLOR?1:0) << "\n";
            f << "custom_r = " << GASOLINE_CUSTOM_R << "\n";
            f << "custom_g = " << GASOLINE_CUSTOM_G << "\n";
            f << "custom_b = " << GASOLINE_CUSTOM_B << "\n";
            f << "menu_step = " << GASOLINE_MENU_STEP << "\n";
            f << "capacidade_tanque = " << GASOLINE_TANK_CAPACITY << "\n";
            f << "tempo_por_10_litros = " << GASOLINE_SECONDS_PER_10_LITERS << "\n";
            f << "idle_litros_por_min = " << GASOLINE_IDLE_LITERS_PER_MIN << "\n";
            f << "low_fuel_warning = " << (GASOLINE_LOW_FUEL_WARNING ? 1 : 0) << "\n";
            f << "low_fuel_percent = " << GASOLINE_LOW_FUEL_PERCENT << "\n";
            f << "low_fuel_warning_time = " << GASOLINE_LOW_FUEL_WARNING_TIME << "\n";
            f << "reserve_icon_enabled = " << (GASOLINE_RESERVE_ICON_ENABLED ? 1 : 0) << "\n";
            f << "reserve_icon_percent = " << GASOLINE_RESERVE_ICON_PERCENT << "\n";
            f << "reserve_icon_pos_x = " << GASOLINE_RESERVE_ICON_POS_X << "\n";
            f << "reserve_icon_pos_y = " << GASOLINE_RESERVE_ICON_POS_Y << "\n";
            f << "reserve_icon_scale_x = " << GASOLINE_RESERVE_ICON_SCALE_X << "\n";
            f << "reserve_icon_scale_y = " << GASOLINE_RESERVE_ICON_SCALE_Y << "\n";
            f << "\n[gasoline heli]\n";
            f << "enabled = " << (GASOLINE_HELI_ENABLED ? 1 : 0) << "\n";
            f << "litros_por_1000m = " << GASOLINE_HELI_LITERS_PER_1000M << "\n";
            f << "capacidade_tanque = " << GASOLINE_HELI_TANK_CAPACITY << "\n";
            f << "tempo_por_10_litros = " << GASOLINE_HELI_SECONDS_PER_10_LITERS << "\n";
            f << "idle_litros_por_min = " << GASOLINE_HELI_IDLE_LITERS_PER_MIN << "\n";
            f << "fuel_truck_id = " << GASOLINE_HELI_FUEL_TRUCK_ID << "\n";
            f << "low_fuel_warning = " << (GASOLINE_HELI_LOW_FUEL_WARNING ? 1 : 0) << "\n";
            f << "low_fuel_percent = " << GASOLINE_HELI_LOW_FUEL_PERCENT << "\n";
            f << "low_fuel_warning_time = " << GASOLINE_HELI_LOW_FUEL_WARNING_TIME << "\n";
            f << "reserve_icon_enabled = " << (GASOLINE_HELI_RESERVE_ICON_ENABLED ? 1 : 0) << "\n";
            f << "reserve_icon_percent = " << GASOLINE_HELI_RESERVE_ICON_PERCENT << "\n";
            f << "reserve_icon_pos_x = " << GASOLINE_HELI_RESERVE_ICON_POS_X << "\n";
            f << "reserve_icon_pos_y = " << GASOLINE_HELI_RESERVE_ICON_POS_Y << "\n";
            f << "reserve_icon_scale_x = " << GASOLINE_HELI_RESERVE_ICON_SCALE_X << "\n";
            f << "reserve_icon_scale_y = " << GASOLINE_HELI_RESERVE_ICON_SCALE_Y << "\n";
            f << "reserve_sound_enabled = " << (GASOLINE_HELI_RESERVE_SOUND_ENABLED ? 1 : 0) << "\n";
            f << "refuel_bar_r = " << GASOLINE_HELI_REFUEL_BAR_R << "\n";
            f << "refuel_bar_g = " << GASOLINE_HELI_REFUEL_BAR_G << "\n";
            f << "refuel_bar_b = " << GASOLINE_HELI_REFUEL_BAR_B << "\n";
            f << "\n[creditos]\n";
            f << "enabled = " << (CREDITOS_ENABLED?1:0) << "\n";
            f << "pos_x = " << CREDITOS_POS_X << "\n";
            f << "pos_y = " << CREDITOS_POS_Y << "\n";
            f << "size = " << CREDITOS_SIZE << "\n";
            f << "menu_step = " << CREDITOS_MENU_STEP << "\n";
            f.close();
            fileLog->Log("ModData::SaveSettings fallback OK");
        }
        else
        {
            fileLog->Error("ModData::SaveSettings fallback tambem falhou");
        }
    }
    else
    {
        // posicao das janelas
    {
        std::ofstream app(pathSettings, std::ios::app);
        if (app.is_open()) {
            app << "\n[menu]\n";
            app << "; Padrao antigo 64v2: window_x=400 window_y=320\n";
            app << "; Atual: window_x=480 window_y=680\n";
            app << "window_x = " << (int)g_defaultMenuPosition.x << "\n";
            app << "window_y = " << (int)g_defaultMenuPosition.y << "\n";
            app << "window_scale = " << (int)g_defaultMenuScale << "\n";
        }
    }
    fileLog->Log("ModData::SaveSettings OK");
    }
}


void ModData::CreateFolder(const std::string& path)
{
    // Cria pasta se não existir
    mkdir(path.c_str(), 0777);
}