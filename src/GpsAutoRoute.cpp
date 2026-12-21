#include "GpsAutoRoute.h"
#include "pch.h"
#include "CleoFunctions.h"
#include "Logger.h"

#include <dlfcn.h>
#include <string.h>
#include <mod/amlmod.h>

// NAO incluir aml-psdk aqui: redefine CVector/CVector2D/CRGBA (ja existem em include/simpleGta.h) e quebra o build.
// MobileMenu::m_nTargetBlipIndex (handle do blip de destino do mapa) fica em um offset fixo do objeto gMobileMenu:
// 72 no 32 bits (sizeof 0xB0) e 104 no 64 bits (sizeof 0xD0).
#if defined(__LP64__) || defined(__aarch64__)
static constexpr size_t kTargetBlipOffset = 104;
#else
static constexpr size_t kTargetBlipOffset = 72;
#endif
static inline int& TargetBlipRef(void* menu)
{
    return *reinterpret_cast<int*>(reinterpret_cast<uintptr_t>(menu) + kTargetBlipOffset);
}

// V134d: CRadar::ms_RadarTrace (array de blips do radar). Layout fixo (sem aml-psdk): m_nColour(4) m_nEntityHandle(4)
// m_vecPos(3 floats, offset 8) m_nCounter(uint16, offset 20). sizeof(tRadarTrace) = 0x28 no 32 bits e 0x30 no 64 bits.
#if defined(__LP64__) || defined(__aarch64__)
static constexpr size_t kRadarTraceSize = 0x30;
#else
static constexpr size_t kRadarTraceSize = 0x28;
#endif
static constexpr size_t kRadarTraceCount = 175;

namespace
{
    void* s_radarTrace = nullptr;   // CRadar::ms_RadarTrace (nulo = leitura do destino do mapa desativada)

    constexpr const char* kGpsGuid = "net.dk22pac.rusjj.gps";

    void* s_menu = nullptr;     // gMobileMenu do jogo (nulo = recurso desativado)
    bool s_gpsFound = false;          // GPS ja detectado (cache so do "achou")
    int s_gpsBlip = -1;               // blip de destino criado por nos
    int s_trackedMarker = -1;         // blip amarelo da ocorrencia que estamos seguindo
    int s_timerMs = 0;

    // Modo 2 (missao): o GPS so desenha a rota de missao quando CTheScripts::IsPlayerOnAMission() devolve true.
    // O blip amarelo da ocorrencia (CREATE_MARKER_AT: sem sprite, display 3) ja e exatamente o tipo de blip que o GPS
    // segue em missao, entao nao criamos nada: so respondemos "em missao" quando QUEM pergunta e o libGPS.so.
    // O resto do jogo continua vendo a resposta real (nao trava missoes, save, etc).
    bool s_missionActive = false;                 // modo missao ligado para a ocorrencia atual
    bool s_missionHookOk = false;                 // hook instalado com sucesso
    bool (*s_origIsOnAMission)() = nullptr;
    uintptr_t s_lastCallerPage = 0;
    bool s_lastCallerIsGps = false;

    bool CallerIsGps(void* addr)
    {
        uintptr_t page = reinterpret_cast<uintptr_t>(addr) & ~static_cast<uintptr_t>(0xFFF);
        if (page == s_lastCallerPage) return s_lastCallerIsGps;
        Dl_info info;
        bool isGps = false;
        if (dladdr(addr, &info) && info.dli_fname)
            isGps = strstr(info.dli_fname, "libGPS") != nullptr;
        s_lastCallerPage = page;
        s_lastCallerIsGps = isGps;
        return isGps;
    }

    bool Hook_IsPlayerOnAMission()
    {
        bool real = s_origIsOnAMission ? s_origIsOnAMission() : false;
        if (real) return true;
        if (!s_missionActive) return false;
        return CallerIsGps(__builtin_return_address(0));
    }

    bool GpsLoaded()
    {
        if (s_gpsFound) return true;
        // O GPS pode carregar depois do mod policia, entao testa na hora de usar (ate achar).
        bool found = false;
        if (aml)
            found = aml->HasMod(kGpsGuid);
        if (!found)
        {
            void* h = dlopen("libGPS.so", RTLD_NOLOAD | RTLD_LAZY);
            if (h) { found = true; dlclose(h); }
        }
        if (found) s_gpsFound = true;
        return found;
    }

    void ForgetState()
    {
        s_gpsBlip = -1;
        s_trackedMarker = -1;
        s_missionActive = false;
    }
}

bool GpsAutoRoute::GetMapTargetPos(float& x, float& y, float& z)
{
    if (!s_menu || !s_radarTrace) return false;
    const int h = TargetBlipRef(s_menu);
    if (h <= 0) return false;
    if (s_gpsBlip > 0 && h == s_gpsBlip) return false;      // destino criado pelo mod (ocorrencia), nao e do jogador
    const unsigned int idx = (unsigned int)h & 0xFFFF;
    if (idx >= kRadarTraceCount) return false;
    const unsigned char* base = reinterpret_cast<const unsigned char*>(s_radarTrace) + idx * kRadarTraceSize;
    const unsigned short counter = *reinterpret_cast<const unsigned short*>(base + 20);
    if (counter != (unsigned short)(((unsigned int)h >> 16) & 0xFFFF)) return false;   // handle velho
    const float* pos = reinterpret_cast<const float*>(base + 8);
    if (!(pos[0] == pos[0]) || !(pos[1] == pos[1])) return false;                      // NaN
    if (pos[0] == 0.0f && pos[1] == 0.0f) return false;
    x = pos[0]; y = pos[1]; z = pos[2];
    return true;
}

void GpsAutoRoute::ClearMapTarget()
{
    if (!s_menu) return;
    const int h = TargetBlipRef(s_menu);
    if (h <= 0) return;
    if (s_gpsBlip > 0 && h == s_gpsBlip) return;   // destino da ocorrencia (do mod): quem cuida e o Clear()
    TargetBlipRef(s_menu) = 0;
    DISABLE_MARKER(h);                              // handle velho/ja limpo e ignorado pelo jogo (confere o contador do handle)
}

bool GpsAutoRoute::IsGpsPresent()
{
    return GpsLoaded();
}

void GpsAutoRoute::Init(void* hGTASA)
{
    s_menu = nullptr;
    if (!hGTASA || !aml) return;
    s_menu = (void*)aml->GetSym(hGTASA, "gMobileMenu");
    s_radarTrace = (void*)aml->GetSym(hGTASA, "_ZN6CRadar13ms_RadarTraceE");
    if (fileLog)
        fileLog->Log(s_radarTrace ? "GpsAutoRoute: ms_RadarTrace OK (destino do mapa legivel)" : "GpsAutoRoute: ms_RadarTrace MISSING (parceiro nao le o destino do mapa)");
    if (fileLog)
        fileLog->Log(s_menu ? "GpsAutoRoute: gMobileMenu OK" : "GpsAutoRoute: gMobileMenu MISSING (GPS automatico desativado)");

    // Modo 2 (missao): hook de CTheScripts::IsPlayerOnAMission (so responde "true" extra para o libGPS.so)
    s_missionHookOk = false;
    uintptr_t fn = aml->GetSym(hGTASA, "_ZN11CTheScripts18IsPlayerOnAMissionEv");
    if (fn)
    {
        s_missionHookOk = aml->Hook((void*)fn, (void*)&Hook_IsPlayerOnAMission, (void**)&s_origIsOnAMission);
        if (!s_origIsOnAMission) s_missionHookOk = false;
    }
    if (fileLog)
        fileLog->Log(s_missionHookOk ? "GpsAutoRoute: hook IsPlayerOnAMission OK (modo missao disponivel)"
                                     : "GpsAutoRoute: hook IsPlayerOnAMission FALHOU (modo 2 usa destino)");
}

void GpsAutoRoute::Clear()
{
    s_missionActive = false;
    if (s_gpsBlip <= 0)
    {
        ForgetState();
        return;
    }

    // So solta o destino se ele ainda for o nosso (o jogador pode ter marcado outro no mapa, ou o GPS ja limpou ao chegar).
    if (s_menu && TargetBlipRef(s_menu) == s_gpsBlip)
        TargetBlipRef(s_menu) = 0;

    // Handle antigo/ja limpo pelo GPS e ignorado pelo jogo (ClearBlip confere o contador do handle).
    DISABLE_MARKER(s_gpsBlip);
    ForgetState();
}

void GpsAutoRoute::OnCalloutMarkerCreated(float x, float y, float z, int markerHandle)
{
    if (!GPS_AUTO_ROUTE_ENABLED) return;
    if (!s_menu) return;
    if (markerHandle <= 0) return;
    if (!GpsLoaded()) return;   // sem GPS: nao faz nada

    // Nova ocorrencia/marcador: troca o destino anterior que era nosso
    if (s_gpsBlip > 0 || s_missionActive)
        Clear();

    // Modo 2 (On 2): marca como MISSAO. Nada de destino do mapa e nenhum blip extra: o GPS segue o proprio
    // blip amarelo da ocorrencia (so que ele precisa achar que esta em missao, ver Hook_IsPlayerOnAMission).
    if (GPS_AUTO_ROUTE_ENABLED == 2 && s_missionHookOk)
    {
        s_missionActive = true;
        s_trackedMarker = markerHandle;

        // O GPS pinta a rota de missao com a cor do proprio blip (valor RGBA 0xRRGGBBAA, o GPS ignora o alfa).
        // Entao a cor configurada em settings.ini (gps_missao_r/g/b/a) vale para o blip e para a linha.
        unsigned int rgba = ((unsigned int)GPS_MISSION_R << 24) | ((unsigned int)GPS_MISSION_G << 16) |
                            ((unsigned int)GPS_MISSION_B << 8) | (unsigned int)GPS_MISSION_A;
        if (rgba <= 8) rgba |= 0x100; // 0..8 sao cores fixas do jogo, nao RGBA
        SET_MARKER_COLOR_TO(markerHandle, (int)rgba);
        return;
    }

    // Blip de coordenada escondido (display 0): so serve de destino do GPS; o amarelo da ocorrencia continua sendo
    // o que aparece no radar e e removido pelo proprio fluxo da ocorrencia (o GPS limpa o destino ao chegar perto e
    // apagaria o amarelo se ele fosse o destino).
    int blip = CREATE_MARKER_AT(x, y, z, 4, 0);
    if (blip <= 0) return;

    s_gpsBlip = blip;
    s_trackedMarker = markerHandle;
    TargetBlipRef(s_menu) = blip;
}

void GpsAutoRoute::Update(int dtMs)
{
    if (s_gpsBlip <= 0 && !s_missionActive) return;

    s_timerMs += dtMs;
    if (s_timerMs < 500) return;
    s_timerMs = 0;

    // Chave desligada no meio da ocorrencia: remove a marcacao
    if (!GPS_AUTO_ROUTE_ENABLED || !s_menu)
    {
        Clear();
        return;
    }

    // Modo missao: some quando o amarelo some (ocorrencia acabou/cancelada/chegou) ou se trocou de modo
    if (s_missionActive)
    {
        if (GPS_AUTO_ROUTE_ENABLED != 2 || g_activeCalloutMarker != s_trackedMarker)
            Clear();
        return;
    }

    // Modo destino mudou para missao no meio da ocorrencia: solta o destino
    if (GPS_AUTO_ROUTE_ENABLED == 2)
    {
        Clear();
        return;
    }

    // Destino mudou fora do nosso controle (GPS limpou ao chegar perto, jogador marcou outro, load de save...):
    // so descarta o blip escondido e para de acompanhar.
    if (TargetBlipRef(s_menu) != s_gpsBlip)
    {
        DISABLE_MARKER(s_gpsBlip);
        ForgetState();
        return;
    }

    // O blip amarelo da ocorrencia sumiu (ocorrencia terminou/cancelada/chegou): some a marcacao
    if (g_activeCalloutMarker != s_trackedMarker)
        Clear();
}
