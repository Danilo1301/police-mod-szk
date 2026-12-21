#pragma once

#include <aml/mod/amlmod.h> // define AML32/AML64 (usado nos #ifdef abaixo)

#include "ModData.h"
#include "Logger.h"

// CLEO 2.0.1.3 (so 32 bits; em 64 bits nao existe CLEO)
#ifdef AML32
#include "cleo.h"
extern cleo_ifs_t* cleo;
#endif

// SAUtils 1.6
#include "isautils.h"
extern ISAUtils* sautils;

// MenuSZK
#include "menuSZK/IMenuSZK.h"
extern IMenuSZK* menuSZK;

#define menuDebug menuSZK->debug

#define NO_PED_FOUND -1

#include "hooks.h"

#include <chrono>
#include <functional>
#include <map>
#include <string>
#include <sstream>
#include <iomanip>
#include <random>
#include <fstream>
#include <iostream>
#include <algorithm>

#include "EventListener.h"

#ifdef AML32
inline bool HasCleo()
{
    return cleo != nullptr;
}
#else
inline bool HasCleo()
{
    return true;
} // 64 bits: opcodes via chamador nativo
#endif

inline bool blockInput = false;

inline void* textureBlip = nullptr;
inline void* textureCircle = nullptr;
inline void* textureBigCircle = nullptr;

// Blip de regiao do sequestro (mesmo estilo QTH: textureBigCircle size 150, cor vermelha)
inline bool g_kidnapRegionActive = false;
inline CVector g_kidnapRegionPos = CVector(0, 0, 0);
inline void* texturePoliceDP = nullptr;
inline void* textureHospitalDP = nullptr;

inline CVector* g_playerPosition = new CVector(0, 0, 0);

#ifdef AML32
inline CVector2D g_defaultMenuPosition = CVector2D(480, 200);
#else
inline CVector2D g_defaultMenuPosition = CVector2D(480, 680);
#endif

inline float g_defaultMenuScale = 100.f; // 50..150 — altura+largura juntas
inline float g_defaultMenuBaseW = 800.f;
inline float g_defaultMenuWidth = 800.f;
inline void ApplyDefaultMenuScale()
{
    float s = g_defaultMenuScale / 100.f;
    if (s < 0.5f) s = 0.5f;
    if (s > 1.5f) s = 1.5f;
    g_defaultMenuWidth = g_defaultMenuBaseW * s;
}
inline int g_lastPlayerVehicle = -1;

inline EventListener<int>* g_onPedEnterVehicle = new EventListener<int>();
inline EventListener<int>* g_onPedLeaveVehicle = new EventListener<int>();
inline EventListener<int>* g_onVehicleDestroy = new EventListener<int>();

inline std::vector<int> g_vehiclesToDestroy;
inline std::vector<int> g_pedsToDestroy;

inline std::vector<int> g_criminalSkins = { 20, 18, 28, 66, 108 };

inline std::vector<int> g_stolenVehicleIds = { 405, 414, 440, 456, 461, 522, 482, 496, 499, 507 };

inline bool g_blockInteractions = false;

inline int CHASE_VEHICLE_MAX_SPEED = 50.0f;
inline int CHASE_POLICE_MAX_SPEED = 50.0f;
// Reforco automatico apos QTH (BackupUnits::SpawnRandomBackupUnit)
// Distancia (m) em que a viatura de CONDUZIR para do individuo. 0 = Padrao (comportamento original, nao altera nada); 3/5/7/10 = metros
inline int TRANSPORT_STOP_DISTANCE = 0;
// V224: ponteiros para CPools::ms_pPedPool / ms_pVehiclePool (preenchidos em hooks.cpp) — usados so para validar handles
inline void** g_ppPedPool = nullptr;
inline void** g_ppVehiclePool = nullptr;
// V224: mensagens/dialogos do helicoptero (padrao DESLIGADO)
inline int HELI_MESSAGES_ENABLED = 0;
// V223: prioridade do QTH — 0=off (padrao) 1=on; lista (ordem da selecao) de pastas de unidades que saem primeiro
inline int QTH_PRIORITY_ENABLED = 0;
inline std::vector<std::string> QTH_PRIORITY_UNITS;
inline int AUTO_BACKUP_ENABLED = 0; // 0=off (padrao) 1=on — so spawna reforco apos QTH se ON
// 1=mostra mensagens vermelhas/verdes de correu/parou/se rendeu (padrao ON), 0=oculta
inline int SHOW_RUN_STOP_MESSAGES = 1;
// V98: 1 = mostra as mensagens na tela (padrao); 0 = NENHUMA mensagem do mod aparece (BottomMessage e TopMessage)
inline int SHOW_SCREEN_MESSAGES = 1;
#define RUNSTOP_MSG(key, ms)                                                                                                               \
    do                                                                                                                                     \
    {                                                                                                                                      \
        if (SHOW_RUN_STOP_MESSAGES) BottomMessage::SetMessage(GetTranslatedText(key), ms);                                                 \
    } while (0)
// Aproximar parceiros (menu de testes > parceiros > extras)
inline int PARTNER_APPROACH_DIST_CM = 100; // 50..300, passo 50
inline int PARTNER_APPROACH_AIM_MODE = 0;  // 0=Off 1=Mira (um mira, outro aproxima)
// Posicao de reanimar (cm, relativa ao corpo): vale para jogador e NPC do SAMU/ambulancia
inline int REANIMATE_POS_X_CM = 0;
inline int REANIMATE_POS_Y_CM = -100;
inline CVector ReanimateOffset()
{
    return CVector(REANIMATE_POS_X_CM / 100.0f, REANIMATE_POS_Y_CM / 100.0f, 0.0f);
}
inline int SILENCE_VEHICLE_CHECK_VOICE = 0; // 0=voz normal ao verificar veiculo, 1=silenciado
// Cor RGBA do blip/linha no On 2 (modo missao). So no settings.ini: gps_missao_r/g/b/a (0-255)
inline int GPS_MISSION_R = 255;
inline int GPS_MISSION_G = 255;
inline int GPS_MISSION_B = 0;
inline int GPS_MISSION_A = 255;
inline int GPS_AUTO_ROUTE_ENABLED =
    0; // 0=Off (padrao sem settings salvo) 1=On: marca a ocorrencia como DESTINO no mod GPS 2=On 2: marca como MISSAO no mod GPS (sem GPS instalado nao faz nada)

inline bool TOW_TRUCK_SIREN = true; // guincho: true=sirene+giroflex, false=so luz (sirene mutada)
inline int CHASE_MIN_TIME_TO_SURRENDER = 40;
inline float CHASE_MIN_FLEE_DISTANCE = 300.0f;       // metros: so pode "parar de fugir" depois disso (V96: 300; antes 1000 e nao lia o ini)
inline float CHASE_MAX_FLEE_DISTANCE = 5000.0f;      // metros: remove perseguição longe demais
inline float FLEE_STOPPED_SURRENDER_SECONDS = 10.0f; // parado N segundos -> se rende / sai
// V96: carro de fuga parado (bateu): a cada FLEE_STOPPED_SURRENDER_SECONDS parado ele rola o dado para descer; a chance
// sobe N a cada intervalo (0.25 = 25%, 50%, 75%, 100%). Antes descia depois de 1,2 s.
inline float CHASE_STOPPED_EXIT_CHANCE_STEP = 0.25f;
inline int CHASE_REISSUE_MS = 1200; // reemite PSYCHO/fuga se travou (ms)

inline bool CREATE_INJURED_PED = true;
inline bool DISABLE_CALLOUTS_RADIO_SOUND = false;

// Radio config (menu radio_configs)
inline bool RADIO_PLAY_ACCEPT_CALLOUT_SOUND = false; // som ao aceitar ocorrencia
inline int RADIO_CALLOUT_VOLUME = 100;               // 10..1000 step 10 (100 = normal)
inline int RADIO_CALLOUT_DISTANCE = 10;              // 1..100 metros (cheio ate X m, depois fade)
inline bool RADIO_VEHICLE_RADIO_ENABLED = true;      // on/off audios da pasta radio
inline int RADIO_SOUND_INDEX = 0;                    // indice do som do radio (0-based)
inline int RADIO_SOUND_VOLUME = 100;                 // 10..1000 step 10
inline int RADIO_SOUND_DISTANCE = 10;                // 1..100 metros

// V222: reduzir volume do radio/chamados em PRIMEIRA PESSOA (audio 3D fica alto demais na camera 1a pessoa)
// Valor do seletor 10..200: 100 = metade do volume da 3a pessoa, 200 = igual a 3a pessoa, 10 = 5% do volume da 3a pessoa
inline bool RADIO_FP_REDUCE_ENABLED = false; // padrao OFF: reduz em 1a pessoa DENTRO do veiculo
inline bool RADIO_FP_REDUCE_OUTSIDE = false; // tambem reduz em 1a pessoa FORA do veiculo (so vale com a opcao acima ligada)
inline int RADIO_FP_VOLUME_RADIO = 100;      // 10..200 (radio padrao)
inline int RADIO_FP_VOLUME_CALLOUT = 100;    // 10..200 (radio de ocorrencia/chamados)

// Estilo de chegada de ocorrencia:
// 0 = padrao (mensagem inferior)
// 1 = novo (painel 911 DISPATCH)
// 2 = ambos
inline int CALLOUT_UI_STYLE = 2;
// Tempo que o aviso fica na tela (ms). 3000..60000
inline int CALLOUT_UI_DURATION_MS = 12000;
// Posicao do painel (offset X / Y na tela)
inline int CALLOUT_UI_POS_X = 16;
inline int CALLOUT_UI_POS_Y = 20;
// Tamanho do painel 0..100 (100 = normal)
inline int CALLOUT_UI_SIZE = 100;
// Animacao do painel:
// 0 = desligada | 1 = de cima | 2 = de baixo | 3 = da esquerda | 4 = da direita | 5 = fade
inline int CALLOUT_UI_ANIM = 3;
// Duracao da animacao de entrada/saida (ms)
inline int CALLOUT_UI_ANIM_MS = 400;
// Estilo da revista: 0=padrao (menu) 1=novo (painel lateral) 2=ambos
inline int FRISK_UI_STYLE = 1;
// Quantidade maxima de pop-ups simultaneos (1..5)
inline int FRISK_UI_MAX_POPUPS = 3;
// Espaco vertical entre pop-ups empilhados (0..50)
inline int FRISK_UI_POPUP_GAP = 4;
// Duracao dos pop-ups de consulta/revista (ms) 3000..60000
inline int FRISK_UI_DURATION_MS = 8000;
// Codigo no badge vermelho: 0=911 1=190 2=192 3=193 4=197 5=153
inline int CALLOUT_UI_BADGE_CODE = 0;
inline const char* CALLOUT_UI_BADGE_CODES[] = { "911", "190", "192", "193", "197", "153" };
inline constexpr int CALLOUT_UI_BADGE_CODE_COUNT = 6;
inline const char* GetCalloutBadgeText()
{
    int i = CALLOUT_UI_BADGE_CODE;
    if (i < 0) i = 0;
    if (i >= CALLOUT_UI_BADGE_CODE_COUNT) i = 0;
    return CALLOUT_UI_BADGE_CODES[i];
}

inline float CHANCE_CRIMINAL_KILL_COPS = 0.40f;

// Fuga NA HORA ao mandar parar se veiculo irregular (0.5 padrao; 1.0 = sempre)
inline float CHANCE_FLEE_WHEN_IRREGULAR = 0.50f;
// alias antigo (mesmo valor)
inline float CHANCE_RUNNING_AWAY_WHEN_VEHICLE_IRREGULAR = 0.50f;
// Chance do VEICULO nascer irregular (antes fixo no codigo em 20%/20%).
// 1.0 = todo veiculo nasce roubado (ou com documento vencido).
inline float CHANCE_VEHICLE_STOLEN = 0.20f;
inline float CHANCE_VEHICLE_DOCUMENT_EXPIRED = 0.20f;
// Apos cair/descer do veiculo em fuga (ex.: bateu de moto): chance de CORRER a pe.
// Se nao correr, fica parado 2-3s e se rende. 0.5 = padrao.
inline float CHANCE_FLEE_ON_FOOT_AFTER_CRASH = 0.50f;
// V104: ao ser alvejado (carro do fugitivo), chance de ele descer do veiculo (ini [chances])
inline float CHANCE_EXIT_VEHICLE_WHEN_SHOT = 0.25f;
// V104: funcoes auxiliares (menu de testes). Padrao Off.
inline int AUX_CHASE_JOIN = 0;              // viatura que passa perto entra na perseguicao
inline float AUX_CHASE_JOIN_CHANCE = 0.50f; // chance (por viatura) de entrar na perseguicao
inline float CHANCE_PEDESTRIAN_RUNNING_AWAY_WHEN_APPROACHED = 0.25f;
inline float CHANCE_FLEE_DURING_APPROACH = 0.10f;
inline float CHANCE_FLEE_DRIVING_DURING_APPROACH = 0.10f;
inline int FLEE_DRIVING_DURING_APPROACH_MIN_SECONDS = 10;
inline int FLEE_DRIVING_DURING_APPROACH_MAX_SECONDS = 30;
inline int FLEE_DURING_APPROACH_MIN_SECONDS = 5;
inline int FLEE_DURING_APPROACH_MAX_SECONDS = 30;

// Duracao do task de fuga (FLEE_FROM_ACTOR) em segundos — configuravel no ini
inline int FLEE_TASK_MIN_SECONDS = 50;
inline int FLEE_TASK_MAX_SECONDS = 120;

// Tempo com veiculo parado (s) para o criminoso descer na perseguicao
inline int VEHICLE_STOPPED_EXIT_SECONDS = 15;

inline float CHANCE_BEEING_WANTED_BY_JUSTICE = 0.10;

// Pesos das ocorrencias (maior = mais chance). Nao precisa somar 100.
inline int CALLOUT_WEIGHT_ATM = 33;
inline int CALLOUT_WEIGHT_STOLEN_CAR = 33;
inline int CALLOUT_WEIGHT_PURSUIT = 28;
inline int CALLOUT_WEIGHT_ABANDONED_CAR = 30;
inline int CALLOUT_WEIGHT_DRUG_DEALER = 34;
inline int CALLOUT_WEIGHT_HOME_INVASION = 25;
inline int CALLOUT_WEIGHT_KIDNAP = 30;
inline int CALLOUT_WEIGHT_BANK_ROBBERY = 0; // padrao 0 (sem settings.ini); ative no ini se quiser
inline int CALLOUT_WEIGHT_ARMORED_CAR = 30;
inline int CALLOUT_WEIGHT_WANTED_SEARCH = 28;
inline int CALLOUT_WEIGHT_SHOOTOUT = 28;
inline int CALLOUT_WEIGHT_FAVELA_SHOOTOUT = 0; // padrao 0 (sem settings.ini); ative no ini se quiser
inline int CALLOUT_WEIGHT_AMBUSH_POLICE_CAR = 20;

// Nivel de cada ocorrencia (1..5). Usado pelo filtro do menu Ocorrencias.
inline int CALLOUT_LEVEL_ATM = 1;
inline int CALLOUT_LEVEL_STOLEN_CAR = 1;
inline int CALLOUT_LEVEL_PURSUIT = 1;
inline int CALLOUT_LEVEL_ABANDONED_CAR = 1;
inline int CALLOUT_LEVEL_DRUG_DEALER = 1;
inline int CALLOUT_LEVEL_HOME_INVASION = 1;
inline int CALLOUT_LEVEL_KIDNAP = 1;
inline int CALLOUT_LEVEL_BANK_ROBBERY = 1;
inline int CALLOUT_LEVEL_ARMORED_CAR = 1;
inline int CALLOUT_LEVEL_WANTED_SEARCH = 1;
inline int CALLOUT_LEVEL_SHOOTOUT = 1;
inline int CALLOUT_LEVEL_FAVELA_SHOOTOUT = 1;
inline int CALLOUT_LEVEL_AMBUSH_POLICE_CAR = 1;

// Filtro ativo no menu: 0 = Todas | 1..5 = so aquele nivel
inline int CALLOUT_LEVEL_FILTER = 0;

// Trabalho: 0 = Policial | 1 = Resgate | 2 = Policia Cientifica (sessao, nao salva no ini)
inline int g_workMode = 0; // 0=Policial, 1=Resgate, 2=Policia Cientifica, 3=Bombeiros

// --- [policia_cientifica] settings.ini ---
inline int SCIENCE_SECONDS_BETWEEN_CALLOUTS = 90;
inline int SCIENCE_FAR_CALLOUTS = 0;
inline int SCIENCE_FAR_MIN_METERS = 3000;
inline int SCIENCE_FAR_MAX_METERS = 10000;
inline int SCIENCE_VEHICLE_MODEL_ID = 596;
inline int SCIENCE_PED_MODEL_ID = 280;
inline int SCIENCE_VEHICLE_OCCUPANTS = 2;

// --- [resgate] settings.ini ---
inline int RESCUE_SECONDS_BETWEEN_CALLOUTS = 90;   // intervalo entre ocorrencias de resgate
inline int RESCUE_HOSPITAL_HOLD_MS = 3000;         // tempo parado no circulo do hospital
inline int RESCUE_FAR_CALLOUTS = 0;                // 1 = ocorrencias longe (3000m+ / outras cidades)
inline int RESCUE_FAR_MIN_METERS = 3000;           // distancia minima quando far ativo
inline int RESCUE_FAR_MAX_METERS = 10000;          // distancia maxima quando far ativo
inline int RESCUE_SPAWN_EMERGENCY_NEAR_VICTIM = 1; // 1 = spawna viatura policial perto da vitima ao chegar
inline int RESCUE_SPAWN_AMBULANCE = 0;             // 0 = somente viatura; 1 = viatura + ambulancia
inline float RESCUE_REANIMATE_SUCCESS = 1.0f;      // 0.000~1.000 chance do jogador reanimar a vitima

inline int FIRE_SECONDS_BETWEEN_CALLOUTS = 90;
inline int FIRE_FAR_CALLOUTS = 0;
inline int FIRE_FAR_MIN_METERS = 3000;
inline int FIRE_FAR_MAX_METERS = 10000;

// 0 = so cidade atual | 1 = aceita ocorrencias de outras cidades
inline int g_acceptCalloutsOtherCities = 0;

// Mensagem custom ao encerrar ocorrencia (vazio = padrao)
inline std::string g_customCalloutEndMessage;

// Marker amarelo da ocorrencia ativa (blip no mapa)
inline int g_activeCalloutMarker = -1;
// V134: posicao do marker amarelo da ocorrencia ativa (o parceiro motorista dirige ate la, igual ao GPS)
inline CVector g_activeCalloutPos = CVector(0, 0, 0);
inline bool g_activeCalloutPosValid = false;

// --- [stolen_nearby] veiculo roubado na regiao (pega carro ja spawnado) ---
inline int STOLEN_NEARBY_ENABLED = 1;               // sistema ligado (usa chance/intervalo)
inline int STOLEN_NEARBY_INTERVAL_SECONDS = 60;     // a cada N s tenta gerar
inline double STOLEN_NEARBY_CHANCE = 0.6000;        // chance de aparecer
inline int STOLEN_NEARBY_SHOW_BLIP_3D = 1;          // blip 3d no veiculo
inline int STOLEN_NEARBY_BLIP_3D_SECONDS = 0;       // 0 = nao some
inline int STOLEN_NEARBY_SHOW_BIG_CIRCLE = 1;       // big circle no radar (reposiciona a cada 10s)
inline double STOLEN_NEARBY_WEAPON_CHANCE = 0.5000; // chance do motorista ter arma

// --- [random_events] eventos aleatorios ambientes (so em servico) ---
inline int RANDOM_EVENTS_ENABLED = 1;           // 0 = desliga todos os eventos
inline int RANDOM_EVENTS_INTERVAL_SECONDS = 60; // a cada N s sorteia um evento
inline double RANDOM_EVENTS_CHANCE = 0.5000;    // chance de gerar a cada sorteio
inline int RANDOM_EVENT_BIKE_ENABLED = 1;       // 2 NPCs de moto fugindo apos roubo
inline int RANDOM_EVENT_RUN_ENABLED = 1;        // NPC corre quando a viatura chega a 30 m
inline int RANDOM_EVENT_SHOOT_ENABLED = 1;      // NPC atira na viatura

// 1 = aguia automatico no assalto a banco; 0 = nao (favela usa [aguia_favela])
inline int g_aguiaNoBanco = 1;

// --- [aguia_favela] config do aguia automatico SO na ocorrencia de tiro na favela ---
inline int AGUIA_FAVELA_ENABLED = 1;    // 1=spawn automatico na favela, 0=nao
inline int AGUIA_FAVELA_MODEL_ID = 497; // modelo do heli (497 = polmav)
inline int AGUIA_FAVELA_HEIGHT = 80;    // altura % (ou 1001-1004 variavel)
inline int AGUIA_FAVELA_RADIUS = 60;    // raio %
inline int AGUIA_FAVELA_SPEED = 1003;   // velocidade % ou 1001-1004 variavel
inline int AGUIA_FAVELA_ANGLE = 50;     // inclinacao/bank em graus
inline int AGUIA_FAVELA_DIRECTION = 0;  // 0=horario, 1=anti-horario

// Heli do banco ativo (nao dispara auto heli pos-ocorrencia)
inline bool g_bankRobberyHeliActive = false;
inline int g_bankRobberyHeliCarRef = -1;

// Sequestro (kidnap callout)
inline float CHANCE_KIDNAP_DRIVE_OFF = 0.35f;        // chance de acelerar apos o timer (sem marcar o carro)
inline float CHANCE_KIDNAP_FLEE_ON_PULLOVER = 0.55f; // chance de fugir na ordem de parada (e atirar)
// 1 = blip pequeno no veiculo (radar); desliga big circle da regiao | 0 = big circle antigo
inline int KIDNAP_SHOW_VEHICLE_BLIP = 1;
inline float CHANCE_MEDIC_REANIMATE_SUCCESS = 0.70f; // 0.00~1.00 chance do SAMU reanimar
inline float CHANCE_WANTED_SEARCH_USE_HOUSE = 0.50f; // busca e apreensao: chance de usar casa (invasao)
inline float CHANCE_WANTED_SEARCH_ARMED = 0.50f;     // busca e apreensao: chance de estar armado e atacar
inline float CHANCE_ARMED_SURRENDER = 0.10f;         // chance de armado se render na ordem de parada/mira/buzina
inline int KIDNAP_WAIT_MIN_SECONDS = 3;
inline int KIDNAP_WAIT_MAX_SECONDS = 30;

inline CVector2D g_widgetsStartPosition = CVector2D(450, 50);
// Posicao/tamanho dos widgets de abordagem e radio (settings.ini)
inline float WIDGET_PULLOVER_X = 450.0f;
inline float WIDGET_PULLOVER_Y = 50.0f;
inline float WIDGET_PULLOVER_SIZE = 150.0f;
inline float WIDGET_RADIO_X = 620.0f;
inline float WIDGET_RADIO_Y = 50.0f;
inline float WIDGET_RADIO_SIZE = 150.0f;
inline int WIDGET_MENU_STEP = 1;
inline float EXTRAF1_VEHICLE_DISTANCE = 5.0f;

// --- roubo proximo (NearbyRobberySystem; ainda nao e chamado pelo PoliceMod) ---
inline int ROBBERY_NEARBY_ENABLED = 1;            // 0 = desliga
inline int ROBBERY_NEARBY_INTERVAL_SECONDS = 120; // a cada N s tenta gerar (minimo 10)
inline float ROBBERY_NEARBY_CHANCE = 0.35f;       // chance por tentativa (media: 1 a cada ~6 min)
inline float ROBBERY_NEARBY_FLEE_CHANCE = 0.50f;  // chance do suspeito correr quando voce chega a 15 m

inline void QueueDestroyPed(int ref)
{
    g_pedsToDestroy.push_back(ref);
}

inline void QueueDestroyVehicle(int ref)
{
    g_vehiclesToDestroy.push_back(ref);
}

#define COLOR_CRIMINAL CRGBA(255, 0, 0)
#define COLOR_GREEN CRGBA(0, 220, 0)
#define COLOR_YELLOW CRGBA(255, 255, 0)
#define COLOR_POLICE CRGBA(0, 150, 255)

// --- Blips (1 = show, 0 = hide). Independent 3D world vs radar ---
inline int SHOW_BLIP_3D_EMERGENCY = 1;
inline int SHOW_BLIP_RADAR_EMERGENCY = 1;
inline int SHOW_BLIP_3D_CRIMINAL = 1;
inline int SHOW_BLIP_RADAR_CRIMINAL = 1;
// Blip 3D (mundo) da delegacia: independente dos blips 3D de policia/criminoso. So 3D, nao mexe no radar.
inline int SHOW_BLIP_3D_STATION = 1;

// Circulo vermelho (esfera) de delegacia / hospital / posto.
// *_CIRCLE_SCALE = tamanho em % (100 = normal, minimo 10). *_HIDE_CIRCLE = 1 some com o circulo
// (todas as delegacias / todos os hospitais / todos os postos). O gatilho continua funcionando.
inline int POLICE_CIRCLE_SCALE = 100;
inline int POLICE_HIDE_CIRCLE = 0;
inline int HOSPITAL_CIRCLE_SCALE = 100;
inline int HOSPITAL_HIDE_CIRCLE = 0;
inline int GAS_CIRCLE_SCALE = 100;
inline int GAS_HIDE_CIRCLE = 0;

inline float ScaledCircleRadius(float baseRadius, int percent)
{
    if (percent < 10) percent = 10;
    if (percent > 100) percent = 100;
    float r = baseRadius * (float)percent / 100.0f;
    if (r < 0.5f) r = 0.5f;
    return r;
}

// Tamanho dos blips no radar (escala percentual).
// 100.0000 = tamanho atual/normal do mod | 50 = metade | 200 = dobro
// Aplica em TODOS os blips do radar do mod (assets/map e demais).
// radar = minimapa jogando | pause = mapa/pausa abertos
inline float BLIP_SIZE_RADAR = 100.0000f;
inline float BLIP_SIZE_PAUSE = 100.0000f;
// Distancia maxima (metros) SO para blips de LOCAIS (delegacia/hospital/posto).
// Com o jogo pausado (mapa aberto), mostra TODOS os locais (sem limite).
inline float LOCATION_BLIP_MAX_DIST = 3000.0f;

inline bool IsGamePausedForRadar()
{
    return (m_UserPause && *m_UserPause) || (m_CodePause && *m_CodePause);
}

// 100 = 1.0 (tamanho original). Ex.: 50 -> 0.5, 25 -> 0.25
inline float GetBlipSizeScale()
{
    float s = IsGamePausedForRadar() ? BLIP_SIZE_PAUSE : BLIP_SIZE_RADAR;
    // Valores muito baixos ainda reduzem; minimo ~1% do original
    if (s < 1.0f) s = 1.0f;
    if (s > 500.0f) s = 500.0f;
    return s / 100.0f;
}

// Reduz/aumenta TODOS os blips na mesma proporcao (100->50, 300->150, etc.)
inline float ApplyBlipSize(float originalPx)
{
    float out = originalPx * GetBlipSizeScale();
    if (out < 2.0f) out = 2.0f;
    if (out > 400.0f) out = 400.0f;
    return out;
}

template <typename T> inline T* loadInterface(T** out, std::string name, bool optional = false)
{
    fileLog->Log("Looking for " + name + "...");

    void* interface = GetInterface(name.c_str());

    *out = static_cast<T*>(interface);

    if (*out) { fileLog->Log(name + " loaded"); }
    else
    {

        if (optional) { fileLog->Log(name + " was not found, but its optional"); }
        else
        {

            fileLog->Error(name + " was not found");
        }
    }

    return *out;
}

inline double distanceBetweenPoints(CVector point1, CVector point2)
{
    double dx = point1.x - point2.x;
    double dy = point1.y - point2.y;
    double dz = point1.z - point2.z;

    return sqrt(dx * dx + dy * dy + dz * dz);
}

inline double distanceBetweenPoints2D(CVector2D point1, CVector2D point2)
{
    double dx = point1.x - point2.x;
    double dy = point1.y - point2.y;

    return sqrt(dx * dx + dy * dy);
}

// Distancia padrao legada; preferir LOCATION_BLIP_MAX_DIST nos locais
#ifndef RADAR_ICON_MAX_DIST
#define RADAR_ICON_MAX_DIST 3000.0f
#endif
inline bool ShouldDrawRadarIcon(CVector worldPos, float maxDist = -1.0f)
{
    // Pausado / mapa aberto: mostra todos os blips de local (sem limite)
    if (IsGamePausedForRadar()) return true;

    // Jogando: vale o location_max_distance do ini
    if (maxDist < 0.0f) maxDist = LOCATION_BLIP_MAX_DIST;
    if (maxDist <= 0.0f) return true; // 0 = sem limite

    extern CVector* g_playerPosition;
    // Posicao do jogador ainda nao atualizada (0,0,0): medir a partir da origem do mapa
    // faria quase todos os locais passarem no limite (parecia "mostrar tudo"). Esconde ate ter a posicao real.
    if (!g_playerPosition || (g_playerPosition->x == 0.0f && g_playerPosition->y == 0.0f && g_playerPosition->z == 0.0f)) return false;

    float dx = worldPos.x - g_playerPosition->x;
    float dy = worldPos.y - g_playerPosition->y;
    float dist2 = dx * dx + dy * dy;
    bool show = dist2 <= (maxDist * maxDist);

    // Diagnostico (no policeModSZK.log, no maximo 1x a cada 5 s): confirma limite e distancia reais jogando.
    {
        static long long s_lastLogMs = 0;
        long long nowMs =
            (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (fileLog && nowMs - s_lastLogMs >= 5000)
        {
            s_lastLogMs = nowMs;
            std::ostringstream os;
            os << std::fixed << std::setprecision(1) << "radar local (jogando): limite=" << maxDist << " m, distancia=" << sqrtf(dist2)
               << " m -> " << (show ? "mostra" : "esconde") << " | jogador=(" << g_playerPosition->x << ", " << g_playerPosition->y << ")";
            fileLog->Log(os.str());
        }
    }
    return show;
}

inline std::string VectorToString(const CVector& vec, int precision = 2)
{
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(precision);
    oss << "(" << vec.x << ", " << vec.y << ", " << vec.z << ")";
    return oss.str();
}

inline int getRandomNumber(int min, int max)
{
    int n = max - min + 1;
    int remainder = RAND_MAX % n;
    int x;
    do { x = rand(); } while (x >= RAND_MAX - remainder);
    return min + x % n;
}

inline int GetFleeTaskDurationMs()
{
    int mn = FLEE_TASK_MIN_SECONDS;
    int mx = FLEE_TASK_MAX_SECONDS;
    if (mn < 5) mn = 5;
    if (mx < mn) mx = mn;
    return getRandomNumber(mn, mx) * 1000;
}

inline bool calculateProbability(float chance)
{
    int i = getRandomNumber(0, 99);
    return i < (int)(chance * 100.0f);
}

// Skins civis seguros (nunca especiais 274+ medic etc.)
inline const int kSafeCriminalSkins[] = { 7,
    14,
    15,
    16,
    17,
    18,
    19,
    20,
    21,
    22,
    23,
    28,
    29,
    30,
    47,
    48,
    49,
    50,
    66,
    67,
    68,
    98,
    100,
    101,
    102,
    103,
    104,
    105,
    106,
    107,
    108,
    109,
    110,
    111,
    112,
    113,
    114,
    115,
    116,
    117 };
inline const int kSafeCriminalSkinCount = (int)(sizeof(kSafeCriminalSkins) / sizeof(kSafeCriminalSkins[0]));

inline int GetSafeRandomPedSkin()
{
    int index = getRandomNumber(0, kSafeCriminalSkinCount - 1);
    return kSafeCriminalSkins[index];
}

inline int GetRandomCriminalSkin()
{
    // Prefer lista configuravel, mas so se o id for valido/civil
    if (!g_criminalSkins.empty())
    {
        for (int attempt = 0; attempt < 8; attempt++)
        {
            int index = getRandomNumber(0, static_cast<int>(g_criminalSkins.size()) - 1);
            int id = g_criminalSkins[index];
            if (id > 0 && id < 265) // evita especiais e 0
                return id;
        }
    }
    return GetSafeRandomPedSkin();
}

inline bool file_exists(const std::string& path)
{
    std::ifstream f(path.c_str());
    return f.good();
}

inline std::string randomPlate()
{
    // Letras permitidas (pode adicionar/remover)
    static const std::vector<std::string> prefixes = { "EGC",
        "BRA",
        "MNT",
        "CPU",
        "LVR",
        "SJP",
        "FGT",
        "QXZ",
        "HJK",
        "VPE",
        "NDO",
        "RSC",
        "YAB",
        "ZGM",
        "PQL",
        "TJS",
        "WFM",
        "LXN",
        "CBF",
        "GVN" };

    // RNG (random device + Mersenne Twister)
    static std::random_device rd;
    static std::mt19937 gen(rd());

    // Sorteia prefixo
    std::uniform_int_distribution<> prefixDist(0, prefixes.size() - 1);
    std::string plate = prefixes[prefixDist(gen)];

    // Sorteia números (0000–9999)
    std::uniform_int_distribution<> numDist(0, 9999);
    int number = numDist(gen);

    // Formata para sempre ter 4 dígitos
    char buf[10];
    snprintf(buf, sizeof(buf), " %04d", number);

    plate += buf;
    return plate;
}

inline std::string randomPlateLimited()
{
    // Letras permitidas para o prefixo
    static const std::vector<char> letters = { 'A', 'C', 'E', 'P' };
    // Números permitidos para os dígitos
    static const std::vector<char> numbers = { '3', '4', '6', '7', '8' };

    static std::random_device rd;
    static std::mt19937 gen(rd());

    std::uniform_int_distribution<> distLetters(0, letters.size() - 1);
    std::uniform_int_distribution<> distNumbers(0, numbers.size() - 1);

    std::string plate;

    // 3 letras
    for (int i = 0; i < 3; ++i) plate += letters[distLetters(gen)];

    plate += " "; // espaço antes dos números

    // 4 números
    for (int i = 0; i < 4; ++i) plate += numbers[distNumbers(gen)];

    return plate;
}

inline std::string randomVIN()
{
    static const std::string allowedChars = "0123456789ABCDEFGHJKLMNPRSTUVWXYZ";

    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, allowedChars.size() - 1);

    std::string vin;
    vin.reserve(17);

    // WMI brasileiro (opcional)
    std::string wmi = "9BD"; // FIAT
    vin += wmi;

    // restante até 17 chars
    for (int i = 0; i < 14; i++) { vin += allowedChars[dis(gen)]; }

    return vin;
}

inline std::string randomRENAVAM()
{
    // Gera 10 dígitos aleatórios (0-9)
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dist(0, 9);

    int nums[10];
    for (int i = 0; i < 10; i++) nums[i] = dist(gen);

    // Cálculo do dígito verificador (DV)
    // Peso oficial: 3 2 9 8 7 6 5 4 3 2
    static const int pesos[10] = { 3, 2, 9, 8, 7, 6, 5, 4, 3, 2 };

    int soma = 0;
    for (int i = 0; i < 10; i++) soma += nums[i] * pesos[i];

    int dv = (soma * 10) % 11;
    if (dv == 10) dv = 0;

    // Monta a string final
    std::string renavam;
    renavam.reserve(11);
    for (int i = 0; i < 10; i++) renavam += std::to_string(nums[i]);
    renavam += std::to_string(dv);

    return renavam;
}

// ===================== GASOLINE =====================
// Secao [gasoline] no settings.ini do PoliceMod
inline bool GASOLINE_ENABLED = false;
inline bool GASOLINE_SHOW_REFUEL_MARKER = true;
inline bool GASOLINE_SHOW_BORDER = true;      // gasoline1.png (borda/fundo)
inline bool GASOLINE_SHOW_ICON = true;        // Icongasoline.png
inline bool GASOLINE_SHOW_WORLD_BLIP = false; // blip 3D no mundo (perto)

// Fundo (gasoline1) posicao
inline float GASOLINE_BAR_POS_X = 16.0f;
inline float GASOLINE_BAR_POS_Y = 210.0f;
inline float GASOLINE_BAR_WIDTH = 220.0f;
inline float GASOLINE_BAR_HEIGHT = 28.0f;

// Escala do fill colorido
inline float GASOLINE_FILL_SCALE_X = 1.0f;
inline float GASOLINE_FILL_SCALE_Y = 1.0f;

// Icone
inline float GASOLINE_ICON_POS_X = 16.0f;
inline float GASOLINE_ICON_POS_Y = 180.0f;
inline float GASOLINE_ICON_SIZE = 32.0f;
inline float GASOLINE_ICON_SCALE_X = 1.0f;
inline float GASOLINE_ICON_SCALE_Y = 1.0f;

// Escala do fundo
inline float GASOLINE_BG_SCALE_X = 1.0f;
inline float GASOLINE_BG_SCALE_Y = 1.0f;

// Cor custom (settings.ini) — se true usa RGB fixo
inline bool GASOLINE_USE_CUSTOM_COLOR = false;
inline int GASOLINE_CUSTOM_R = 255;
inline int GASOLINE_CUSTOM_G = 220;
inline int GASOLINE_CUSTOM_B = 0;

// Fill colorido posicao independente
inline float GASOLINE_FILL_POS_X = 16.0f;
inline float GASOLINE_FILL_POS_Y = 210.0f;

// Passo de movimento/escala no menu (1,5,10,20,50)
inline int GASOLINE_MENU_STEP = 1;

// Creditos overlay
inline bool CREDITOS_ENABLED = false;
inline float CREDITOS_POS_X = 100.0f;
inline float CREDITOS_POS_Y = 100.0f;
inline float CREDITOS_SIZE = 128.0f;
inline int CREDITOS_MENU_STEP = 1;

// Consumo a cada 1000 metros
inline float GASOLINE_LITERS_PER_1000M = 8.0f;
inline float GASOLINE_TANK_CAPACITY = 60.0f;
inline float GASOLINE_SECONDS_PER_10_LITERS = 3.0f;
inline float GASOLINE_IDLE_LITERS_PER_MIN = 0.5f;
inline bool GASOLINE_LOW_FUEL_WARNING = true;
inline float GASOLINE_LOW_FUEL_PERCENT = 30.0f;
inline int GASOLINE_LOW_FUEL_WARNING_TIME = 10;
inline bool GASOLINE_RESERVE_ICON_ENABLED = false;
inline float GASOLINE_RESERVE_ICON_PERCENT = 30.0f;
inline float GASOLINE_RESERVE_ICON_POS_X = 16.0f;
inline float GASOLINE_RESERVE_ICON_POS_Y = 145.0f;
inline float GASOLINE_RESERVE_ICON_SCALE_X = 1.0f;
inline float GASOLINE_RESERVE_ICON_SCALE_Y = 1.0f;

// Gasolina exclusiva para aeronaves (helicopteros e avioes)
inline bool GASOLINE_HELI_ENABLED = false;
inline float GASOLINE_HELI_LITERS_PER_1000M = 8.0f;
inline float GASOLINE_HELI_TANK_CAPACITY = 120.0f;
inline float GASOLINE_HELI_SECONDS_PER_10_LITERS = 3.0f;
inline float GASOLINE_HELI_IDLE_LITERS_PER_MIN = 1.0f;
inline int GASOLINE_HELI_FUEL_TRUCK_ID = 455;
inline bool GASOLINE_HELI_LOW_FUEL_WARNING = true;
inline float GASOLINE_HELI_LOW_FUEL_PERCENT = 30.0f;
inline int GASOLINE_HELI_LOW_FUEL_WARNING_TIME = 10;
inline bool GASOLINE_HELI_RESERVE_ICON_ENABLED = false;
inline float GASOLINE_HELI_RESERVE_ICON_PERCENT = 30.0f;
inline bool GASOLINE_HELI_RESERVE_SOUND_ENABLED = true;
inline int GASOLINE_HELI_REFUEL_BAR_R = 0;
inline int GASOLINE_HELI_REFUEL_BAR_G = 255;
inline int GASOLINE_HELI_REFUEL_BAR_B = 255;
inline float GASOLINE_HELI_RESERVE_ICON_POS_X = 16.0f;
inline float GASOLINE_HELI_RESERVE_ICON_POS_Y = 145.0f;
inline float GASOLINE_HELI_RESERVE_ICON_SCALE_X = 1.0f;
inline float GASOLINE_HELI_RESERVE_ICON_SCALE_Y = 1.0f;

// Compat: nome antigo ainda pode aparecer em saves antigos
inline float GASOLINE_LITERS_PER_100M = 8.0f;

// ====================================================

inline float CVectorDistance(const CVector& a, const CVector& b)
{
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}