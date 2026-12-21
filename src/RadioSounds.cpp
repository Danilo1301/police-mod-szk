#include "RadioSounds.h"

#include "CleoFunctions.h"
#include "Vehicles.h"
#include "BottomMessage.h"
#include "Callouts.h"
#include "Skins.h"

std::vector<IAudio*> g_radioAudios;
std::vector<int> g_playedIndices;

// Faixa do radio (pasta "radio") - continua tocando mesmo durante callout (so fica muda)
IAudio* g_radioAudio = nullptr;
int g_currentIndex = -1;

// Audio da ocorrencia (voz COPOM) - separado do radio
IAudio* g_calloutAudio = nullptr;
bool g_playingCalloutAudio = false;
bool g_radioMutedForCallout = false;
bool g_calloutDontAttach = false;

// Canal de voz (nome/abordagem/ped) — NAO e interrompido por callout/ocorrencia
IAudio* g_voiceAudio = nullptr;

int g_nextPlayDelay = 0;
const int RADIO_DELAY_MIN = 3000;
const int RADIO_DELAY_MAX = 7000;

// Distancia em METROS (1..100): volume cheio ate essa distancia; depois fade ate 2.5x
static float DistanceMeters(int setting)
{
    if (setting < 1) setting = 1;
    if (setting > 100) setting = 100;
    return (float)setting;
}

// Volume 10..1000 (step 10): 100 = 1.0 (normal)
static float ScaleVolume(int setting)
{
    if (setting < 10) setting = 10;
    if (setting > 1000) setting = 1000;
    return setting / 100.0f;
}

// volume com atenuacao: cheio ate maxDist, depois cai linear ate fadeEnd
static float VolumeAtDistance(float baseVol, float dist, float maxDist)
{
    if (maxDist < 1.0f) maxDist = 1.0f;
    if (dist <= maxDist)
        return baseVol;
    float fadeEnd = maxDist * 2.5f;
    if (dist >= fadeEnd)
        return 0.0f;
    float t = (dist - maxDist) / (fadeEnd - maxDist);
    float v = baseVol * (1.0f - t);
    if (v < 0.0f) v = 0.0f;
    return v;
}

// ---------------------------------------------------------------------------------------------
// V222: reduzir radio/chamados em PRIMEIRA PESSOA
// Em 3a pessoa o audio 3D precisa ficar alto para ser ouvido; em 1a pessoa (camera dentro do carro / na cabeca)
// ele fica alto demais. Fator = valor do seletor / 200: 100 = metade da 3a pessoa, 200 = igual, 10 = 5%.
// ---------------------------------------------------------------------------------------------
static bool s_fpActive = false;   // true = camera em 1a pessoa E a condicao (dentro/fora do veiculo) bate com as opcoes
static bool s_fpCamera = false;   // ultima leitura crua: camera em 1a pessoa
static int  s_fpTimer = 0;
static bool s_fpLoggedMissing = false;

// Camera em 1a pessoa? (CCamera do libGTASA 64 bits, offsets de libGTASA_64_imodisa.h:
// ActiveCam +0x5F, Cams[3] +0x178 (0x228 cada), CCam::Mode +0xE, CCam::Source +0x174)
static bool ReadFirstPersonCamera(CPed* player, int* outMode)
{
    if (outMode) *outMode = -1;
#ifdef AML64
    if (!g_TheCamera)
    {
        if (!s_fpLoggedMissing && fileLog)
        {
            s_fpLoggedMissing = true;
            fileLog->Error("[RadioSounds] TheCamera nao encontrado: reduzir em 1a pessoa desativado");
        }
        return false;
    }

    unsigned char activeCam = *(g_TheCamera + 0x5F);
    if (activeCam > 2) return false;

    unsigned char* cam = g_TheCamera + 0x178 + (size_t)activeCam * 0x228;
    int mode = (int)(*(short*)(cam + 0xE));
    if (outMode) *outMode = mode;

    // eCamMode: 16 = 1STPERSON (camera do paralama/capo dentro do carro), 34 = M16_1STPERSON,
    // 41 = 1ST_PERSON_RUNABOUT, 42 = M16_1ST_PERSON_RUNABOUT, 45 = HELICANNON_1ST_PERSON
    if (mode == 16 || mode == 34 || mode == 41 || mode == 42 || mode == 45)
        return true;

    // Mods de 1a pessoa a pe costumam usar outro modo de camera: a camera fica colada na cabeca do jogador.
    // Camera de 3a pessoa fica sempre a mais de ~1,5 m, entao <= 0.9 m do jogador = 1a pessoa.
    if (player)
    {
        const float* src = (const float*)(cam + 0x174);
        CVector* pp = SZK_GetPosSA(player);
        if (pp)
        {
            float dx = src[0] - pp->x, dy = src[1] - pp->y, dz = src[2] - pp->z;
            if ((dx * dx + dy * dy + dz * dz) <= (0.9f * 0.9f))
                return true;
        }
    }
    return false;
#else
    (void)player;
    return false; // offsets do CCamera so mapeados para 64 bits
#endif
}

// Chamada 1x por frame no Update(); le a camera a cada ~100 ms
static void RefreshFirstPerson()
{
    if (!RADIO_FP_REDUCE_ENABLED)
    {
        s_fpActive = false;
        s_fpCamera = false;
        s_fpTimer = 0;
        return;
    }

    s_fpTimer -= (menuSZK ? menuSZK->deltaTime : 50);
    if (s_fpTimer > 0)
        return;
    s_fpTimer = 100;

    int playerActor = GetPlayerActor();
    bool fp = false;
    bool inCar = false;
    int mode = -1;

    if (ACTOR_DEFINED(playerActor))
    {
        CPed* player = (CPed*)menuSZK->GetCPedFromRef(playerActor);
        fp = ReadFirstPersonCamera(player, &mode);
        inCar = IS_CHAR_IN_ANY_CAR(playerActor);
    }

    bool active = fp && (inCar || RADIO_FP_REDUCE_OUTSIDE);

    if (fp != s_fpCamera && fileLog)
    {
        fileLog->Log(std::string("[RadioSounds] camera 1a pessoa: ") + (fp ? "SIM" : "NAO") +
                     " (modo=" + std::to_string(mode) + ", no veiculo=" + (inCar ? "sim" : "nao") + ")");
    }
    s_fpCamera = fp;
    s_fpActive = active;
}

float RadioSounds::GetFirstPersonFactor(bool callout)
{
    if (!RADIO_FP_REDUCE_ENABLED || !s_fpActive)
        return 1.0f;

    int setting = callout ? RADIO_FP_VOLUME_CALLOUT : RADIO_FP_VOLUME_RADIO;
    if (setting < 10) setting = 10;
    if (setting > 200) setting = 200;
    return setting / 200.0f;
}

void RadioSounds::Initialize()
{
    std::string folder = modData->GetFileFromAssets("audios/radio/");
    g_radioAudios.clear();
    g_playedIndices.clear();
    g_radioAudio = nullptr;
    g_calloutAudio = nullptr;
    g_currentIndex = -1;
    g_playingCalloutAudio = false;
    g_radioMutedForCallout = false;
    g_calloutDontAttach = false;

    for (int i = 1; ; i++)
    {
        std::string path = folder + std::to_string(i) + ".wav";
        if (!file_exists(path))
            break;

        auto audio = menuSZK->Load3DAudio(path);
        if (audio)
        {
            g_radioAudios.push_back(audio);
            fileLog->Log("[RadioSounds] Loaded: " + path);
        }
        else
        {
            fileLog->Error("[RadioSounds] Failed to load: " + path);
        }
    }

    if (RADIO_SOUND_INDEX < 0)
        RADIO_SOUND_INDEX = 0;
    if (!g_radioAudios.empty() && RADIO_SOUND_INDEX >= (int)g_radioAudios.size())
        RADIO_SOUND_INDEX = (int)g_radioAudios.size() - 1;

    fileLog->Log("[RadioSounds] Total radio tracks: " + std::to_string(g_radioAudios.size()));
}

void RadioSounds::MuteRadio()
{
    g_radioMutedForCallout = true;
    if (g_radioAudio)
        g_radioAudio->SetVolume(0.0f);
}

void RadioSounds::UnmuteRadio()
{
    g_radioMutedForCallout = false;
    // Restaura volume/attach normal se a faixa ainda estiver tocando
    if (g_radioAudio && !g_radioAudio->Finished())
        AttachAudio();
}

void RadioSounds::Update()
{
    RefreshFirstPerson(); // V222

    if (g_voiceAudio != nullptr)
    {
        try {
            if (g_voiceAudio->Finished())
                g_voiceAudio = nullptr;
            else if (RADIO_FP_REDUCE_ENABLED)
                g_voiceAudio->SetVolume(ScaleVolume(RADIO_CALLOUT_VOLUME) * GetFirstPersonFactor(true)); // V222: so quando a opcao esta ligada
        } catch (...) {
            g_voiceAudio = nullptr;
        }
    }

    // --- Audio da ocorrencia (voz) ---
    if (g_calloutAudio != nullptr)
    {
        if (g_calloutAudio->Finished())
        {
            g_calloutAudio = nullptr;
            g_playingCalloutAudio = false;
            g_calloutDontAttach = false;
            UnmuteRadio();
        }
        else
        {
            if (g_calloutDontAttach) {
                float vol = ScaleVolume(RADIO_CALLOUT_VOLUME);
                if (vol < 0.8f) vol = 0.8f;
                g_calloutAudio->SetVolume(vol * GetFirstPersonFactor(true)); // V222
            } else AttachAudioForCallout();
            if (g_radioAudio) g_radioAudio->SetVolume(0.0f);
        }
    }

    // --- Radio da pasta: continua a faixa mesmo com callout (so volume 0) ---
    auto playerActor = GetPlayerActor();
    auto skinModel = GET_ACTOR_MODEL(playerActor);

    if (!IsPoliceSkin(skinModel))
    {
        return;
    }

    // Radio de viaturas OFF, ou modo RESGATE (g_workMode==1): para os wav de fundo
    if (!RADIO_VEHICLE_RADIO_ENABLED || !g_onService || g_workMode == 1 || g_workMode == 2 || g_workMode == 3)
    {
        if (g_radioAudio != nullptr)
        {
            g_radioAudio->Stop();
            g_radioAudio = nullptr;
        }
        g_nextPlayDelay = 0;
        return;
    }

    // Se radio ainda tocando, so atualiza attach (ou mantem mudo se callout)
    if (g_radioAudio != nullptr)
    {
        if (g_radioAudio->Finished())
        {
            if (!g_radioAudios.empty())
            {
                int next = g_currentIndex + 1;
                if (next >= (int)g_radioAudios.size())
                    next = 0;
                RADIO_SOUND_INDEX = next;
            }

            g_radioAudio = nullptr;
            g_nextPlayDelay = getRandomNumber(RADIO_DELAY_MIN, RADIO_DELAY_MAX);
        }
        else
        {
            if (g_radioMutedForCallout || g_playingCalloutAudio)
                g_radioAudio->SetVolume(0.0f);
            else
                AttachAudio();
            return;
        }
    }

    // Delay entre faixas do radio
    if (g_nextPlayDelay > 0)
    {
        g_nextPlayDelay -= menuSZK->deltaTime;
        return;
    }

    // Nao inicia nova faixa se radio desligado ou modo resgate
    if (!RADIO_VEHICLE_RADIO_ENABLED || !g_onService || g_workMode == 1 || g_workMode == 2 || g_workMode == 3)
        return;

    // Pode iniciar proxima faixa mesmo durante callout (ela fica muda)
    if (!g_radioAudio)
    {
        PlayNext();
        // Se estiver em callout, ja deixa mudo
        if (g_radioAudio && (g_radioMutedForCallout || g_playingCalloutAudio))
            g_radioAudio->SetVolume(0.0f);
    }
}

void RadioSounds::PlayNext()
{
    if (!RADIO_VEHICLE_RADIO_ENABLED || !g_onService || g_workMode == 1 || g_workMode == 2 || g_workMode == 3)
        return;

    if (g_radioAudios.empty())
        return;

    int idx = RADIO_SOUND_INDEX;
    if (idx < 0 || idx >= (int)g_radioAudios.size())
        idx = 0;

    g_currentIndex = idx;
    g_radioAudio = g_radioAudios[g_currentIndex];

    if (!g_radioAudio)
        return;

    AttachAudio();
    g_radioAudio->Play();

    // Se callout esta falando, deixa mudo imediatamente
    if (g_radioMutedForCallout || g_playingCalloutAudio)
        g_radioAudio->SetVolume(0.0f);
}

void RadioSounds::PlaySelectedIndex()
{
    if (!RADIO_VEHICLE_RADIO_ENABLED || !g_onService || g_workMode == 1 || g_workMode == 2 || g_workMode == 3)
        return;

    if (g_radioAudios.empty())
        return;

    int idx = RADIO_SOUND_INDEX;
    if (idx < 0 || idx >= (int)g_radioAudios.size())
        idx = 0;

    if (g_radioAudio)
        g_radioAudio->Stop();

    g_currentIndex = idx;
    g_radioAudio = g_radioAudios[g_currentIndex];
    g_nextPlayDelay = 0;

    if (!g_radioAudio)
        return;

    AttachAudio();
    g_radioAudio->Play();

    if (g_radioMutedForCallout || g_playingCalloutAudio)
        g_radioAudio->SetVolume(0.0f);
}

void RadioSounds::AttachAudio()
{
    if (!g_radioAudio)
        return;

    if (g_radioMutedForCallout || g_playingCalloutAudio)
    {
        g_radioAudio->SetVolume(0.0f);
        return;
    }

    CPed* player = (CPed*)menuSZK->GetCPedFromRef(GetPlayerActor());
    if (!player)
    {
        g_radioAudio->SetVolume(0.0f);
        return;
    }

    CVehicle* vehicle = nullptr;
    float dist = 9999.0f;
    const float maxDist = DistanceMeters(RADIO_SOUND_DISTANCE);
    const float baseVol = ScaleVolume(RADIO_SOUND_VOLUME) * GetFirstPersonFactor(false); // V222

    if (g_lastPlayerVehicle > 0 && CAR_DEFINED(g_lastPlayerVehicle))
    {
        vehicle = (CVehicle*)menuSZK->GetCVehicleFromRef(g_lastPlayerVehicle);
        if (vehicle)
            dist = (float)distanceBetweenPoints(*SZK_GetPosSA(vehicle), *SZK_GetPosSA(player));
    }

    if (vehicle)
    {
        float vol = VolumeAtDistance(baseVol, dist, maxDist);
        g_radioAudio->SetVolume(vol);
        g_radioAudio->AttachToCPlaceable(vehicle);
    }
    else
    {
        g_radioAudio->SetVolume(0.0f);
    }
}

void RadioSounds::AttachAudioForCallout()
{
    if (!g_calloutAudio)
        return;

    CPed* player = (CPed*)menuSZK->GetCPedFromRef(GetPlayerActor());
    if (!player)
    {
        g_calloutAudio->SetVolume(0.0f);
        return;
    }

    CVehicle* vehicle = nullptr;
    float dist = 9999.0f;
    const float maxDist = DistanceMeters(RADIO_CALLOUT_DISTANCE);
    const float baseVol = ScaleVolume(RADIO_CALLOUT_VOLUME) * GetFirstPersonFactor(true); // V222

    if (g_lastPlayerVehicle > 0 && CAR_DEFINED(g_lastPlayerVehicle))
    {
        vehicle = (CVehicle*)menuSZK->GetCVehicleFromRef(g_lastPlayerVehicle);
        if (vehicle)
            dist = (float)distanceBetweenPoints(*SZK_GetPosSA(vehicle), *SZK_GetPosSA(player));
    }

    if (vehicle)
    {
        float vol = VolumeAtDistance(baseVol, dist, maxDist);
        g_calloutAudio->SetVolume(vol);
        g_calloutAudio->AttachToCPlaceable(vehicle);
    }
    else
    {
        g_calloutAudio->SetVolume(0.0f);
    }
}

bool RadioSounds::IsCalloutAudioPlaying()
{
    return g_playingCalloutAudio && g_calloutAudio != nullptr;
}

void RadioSounds::PlayAudioNow(IAudio* audio)
{
    if (!audio)
        return;

    // Se ja tem outro audio de ocorrencia, para o anterior e toca o novo
    // (antes descartava o novo — fazia o de tiros nao tocar apos carro roubado)
    if (g_playingCalloutAudio && g_calloutAudio && g_calloutAudio != audio)
    {
        g_calloutAudio->Stop();
        g_calloutAudio = nullptr;
        g_playingCalloutAudio = false;
    }

    // NAO para o radio: so deixa mudo. A faixa continua tocando em silencio.
    MuteRadio();

    g_calloutAudio = audio;
    g_playingCalloutAudio = true;
    g_calloutDontAttach = false;
    AttachAudioForCallout();
    g_calloutAudio->Play();
}

void RadioSounds::PlayAudioNowDontAttach(IAudio* audio)
{
    if (!audio) return;
    if (g_calloutAudio && g_calloutAudio != audio) {
        try { g_calloutAudio->Stop(); } catch (...) {}
        g_calloutAudio = nullptr;
        g_playingCalloutAudio = false;
    }
    MuteRadio();
    g_calloutAudio = audio;
    g_playingCalloutAudio = true;
    g_calloutDontAttach = true;
    try {
        float vol = ScaleVolume(RADIO_CALLOUT_VOLUME);
        if (vol < 0.8f) vol = 0.8f;
        g_calloutAudio->SetVolume(vol * GetFirstPersonFactor(true)); // V222
        g_calloutAudio->Play();
    } catch (...) {
        g_calloutAudio = nullptr;
        g_playingCalloutAudio = false;
        g_calloutDontAttach = false;
    }
}


// Voz independente: nao para callout e callout nao para esta voz
void RadioSounds::PlayVoiceDontStop(IAudio* audio)
{
    if (!audio) return;
    // Nao para g_calloutAudio — permite ocorrencia + nome ao mesmo tempo
    if (g_voiceAudio && g_voiceAudio != audio) {
        try { g_voiceAudio->Stop(); } catch (...) {}
        g_voiceAudio = nullptr;
    }
    g_voiceAudio = audio;
    try {
        float vol = ScaleVolume(RADIO_CALLOUT_VOLUME) * GetFirstPersonFactor(true); // V222
        g_voiceAudio->SetVolume(vol);
        g_voiceAudio->Play();
    } catch (...) {
        g_voiceAudio = nullptr;
    }
}

void RadioSounds::StopCurrent()
{
    // Para por completo a faixa da pasta audios/radio (1.wav, 2.wav, ...)
    if (g_radioAudio != nullptr)
    {
        g_radioAudio->Stop();
        g_radioAudio = nullptr;
    }
    g_nextPlayDelay = 0;
}

void RadioSounds::ApplyCurrentVolume()
{
    s_fpTimer = 0;       // V222: forca reler a camera ja na proxima chamada de Update
    if (RADIO_FP_REDUCE_ENABLED) RefreshFirstPerson();
    else { s_fpActive = false; s_fpCamera = false; }

    if (g_calloutAudio && g_playingCalloutAudio)
        g_calloutAudio->SetVolume(ScaleVolume(RADIO_CALLOUT_VOLUME) * GetFirstPersonFactor(true));

    if (g_radioAudio)
    {
        if (!RADIO_VEHICLE_RADIO_ENABLED || !g_onService || g_workMode == 1 || g_workMode == 2 || g_workMode == 3)
        {
            g_radioAudio->Stop();
            g_radioAudio = nullptr;
            return;
        }
        if (g_radioMutedForCallout || g_playingCalloutAudio)
            g_radioAudio->SetVolume(0.0f);
        else
            AttachAudio();
    }
}

int RadioSounds::GetAudioCount()
{
    return (int)g_radioAudios.size();
}
