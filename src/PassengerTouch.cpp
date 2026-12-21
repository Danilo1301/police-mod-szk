#include "PassengerTouch.h"
#include "pch.h"
#include "Logger.h"

#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <string>

// ---------------------------------------------------------------------------------------------------------------------
// Sonda segura: write() de um endereco qualquer para um pipe devolve EFAULT em vez de derrubar o processo.
// ---------------------------------------------------------------------------------------------------------------------
static int s_pipe[2] = { -1, -1 };

static bool EnsurePipe()
{
    if (s_pipe[0] >= 0) return true;
    return pipe(s_pipe) == 0;
}

static bool SafeRead(const void* addr, void* out, size_t n)
{
    if (!addr || n == 0 || n > 512 || !EnsurePipe()) return false;
    const ssize_t w = write(s_pipe[1], addr, n);
    if (w != (ssize_t)n)
    {
        if (w > 0) { char tmp[512]; (void)!read(s_pipe[0], tmp, (size_t)w); }   // esvazia o que entrou
        return false;
    }
    return read(s_pipe[0], out, n) == (ssize_t)n;
}

// ---------------------------------------------------------------------------------------------------------------------
// Layout do CWidget (aml-psdk/game_sa/other/Widgets.h), calculado a mao a partir da struct (CHECKSIZE 0x90 / 0xA8 confere):
//   32 bits: m_HIDMapping = 0x04, m_bEnabled = 0x4D      64 bits: m_HIDMapping = 0x08, m_bEnabled = 0x59
// ---------------------------------------------------------------------------------------------------------------------
#if defined(__LP64__) || defined(__aarch64__)
static size_t OffHidMapping() { return 0x08; }
static size_t OffEnabled()    { return 0x59; }   // m_bCachedEnabled = +1
#else
static size_t OffHidMapping() { return 0x04; }
static size_t OffEnabled()    { return 0x4D; }
#endif

// Valores de HIDMapping (aml-psdk/game_sa/enum/HID.h) copiados aqui para nao depender desse cabecalho
enum : int
{
    PT_BRAKE = 0x06, PT_HANDBRAKE = 0x07, PT_ACCELERATE = 0x08, PT_HORN = 0x0B,
    PT_LOOK_LEFT = 0x13, PT_LOOK_RIGHT = 0x14, PT_LOOK_BACK = 0x15,
    PT_STEER_X = 0x18, PT_STEER_Y = 0x19, PT_STEER_LEFT = 0x1A, PT_STEER_RIGHT = 0x1B,
    PT_NITRO = 0x35, PT_NUM_MAPPINGS = 0x6D,
    PT_ATTACK = 0x01, PT_SPRINT = 0x02, PT_JUMP = 0x03, PT_CROUCH = 0x04, PT_PED_MOVE_X = 0x1E, PT_PED_MOVE_Y = 0x1F
};

static constexpr int kMaxSlots = 128;
static constexpr int kMaxCached = 32;

static void** s_table = nullptr;          // &CTouchInterface::m_pWidgets (array de CWidget*)
static bool s_wasActive = false;
static int s_rescanMs = 0;
static int s_cachedCount = 0;
static char* s_cached[kMaxCached];        // widgets de dirigir encontrados
static int s_cachedMap[kMaxCached];
static char* s_conflict[kMaxCached];      // widgets de andar a pe (ocupam o mesmo lugar da tela e pegam os toques)
static int s_conflictCount = 0;
static char* s_disabledByUs[kMaxCached];  // os que nos desligamos (para religar ao sair do modo Jogador)
static int s_disabledCount = 0;
static int s_forced = 0;

// --- V140: controle real do carro pelos botoes da tela --------------------------------------------------------------------
// Ligar o widget so o mostra/deixa clicar; o carro le os controles pelas funcoes CPad::GetAccelerate/GetBrake/GetHandBrake/
// GetSteeringLeftRight/GetHorn. Enquanto o modo Jogador esta ativo, estas funcoes sao interceptadas: se o original devolver 0
// (nada pressionado no controle fisico), devolvem o que os botoes da tela estao mandando (IsHeldDown do widget).
enum { R_ACCEL = 0, R_BRAKE, R_HANDBRAKE, R_LEFT, R_RIGHT, R_HORN, R_COUNT };
static char* s_role[R_COUNT] = {};                     // widget de cada papel
static const int kRoleHid[R_COUNT]  = { PT_ACCELERATE, PT_BRAKE, PT_HANDBRAKE, PT_STEER_LEFT, PT_STEER_RIGHT, PT_HORN };
static const int kRoleSlot[R_COUNT] = { 2, 3, 4, 5, 6, 7 };   // CTouchInterface::WidgetIDs (libGTASA 64 bits): usado se o HID nao bater
static char* s_slotPtr[128] = {};

static void* (*s_getPad)(int) = nullptr;               // CPad::GetPad(int)
static int16_t (*s_origAccel)(void*) = nullptr;
static int16_t (*s_origBrake)(void*) = nullptr;
static int16_t (*s_origHand)(void*) = nullptr;
static int16_t (*s_origSteer)(void*) = nullptr;
static bool (*s_origHorn)(void*, bool) = nullptr;
static void (*s_origUpdatePads)() = nullptr;
static int s_hookCount = 0;
static int s_ctrlLogCount = 0;                  // quantas vezes ligamos um widget que o jogo tinha desligado (diagnostico)

static bool IsOnFootMapping(int m)
{
    switch (m)
    {
        case PT_ATTACK: case PT_SPRINT: case PT_JUMP: case PT_CROUCH: case PT_PED_MOVE_X: case PT_PED_MOVE_Y: return true;
        default: return false;
    }
}

static bool IsDrivingMapping(int m)
{
    switch (m)
    {
        case PT_BRAKE:
        case PT_HANDBRAKE:
        case PT_ACCELERATE:
        case PT_HORN:
        case PT_LOOK_LEFT:
        case PT_LOOK_RIGHT:
        case PT_LOOK_BACK:
        case PT_STEER_X:
        case PT_STEER_Y:
        case PT_STEER_LEFT:
        case PT_STEER_RIGHT:
        case PT_NITRO:
            return true;
        default:
            return false;
    }
}

static bool RoleHeld(int role)
{
    char* w = s_role[role];
    if (!w) return false;
    void** vt = nullptr;
    if (!SafeRead(w, &vt, sizeof(vt)) || !vt) return false;
    void* fn = nullptr;
    if (!SafeRead(&vt[11], &fn, sizeof(fn)) || !fn) return false;   // CWidget_vtbl::IsHeldDown (indice 11)
    return ((bool (*)(void*))fn)(w);
}

static bool IsPlayerPad(void* pad)
{
    return pad && s_getPad && pad == s_getPad(0);
}

static void LogCtrl(const char* what)
{
    if (s_ctrlLogCount < 6 && fileLog)
    {
        s_ctrlLogCount++;
        fileLog->Log(std::string("PassengerTouch: botao da tela controlando o carro: ") + what);
    }
}

static int16_t Hook_GetAccelerate(void* pad)
{
    int16_t v = s_origAccel ? s_origAccel(pad) : 0;
    if (v == 0 && s_wasActive && IsPlayerPad(pad) && RoleHeld(R_ACCEL)) { LogCtrl("acelerar"); return 255; }
    return v;
}
static int16_t Hook_GetBrake(void* pad)
{
    int16_t v = s_origBrake ? s_origBrake(pad) : 0;
    if (v == 0 && s_wasActive && IsPlayerPad(pad) && RoleHeld(R_BRAKE)) { LogCtrl("freio/re"); return 255; }
    return v;
}
static int16_t Hook_GetHandBrake(void* pad)
{
    int16_t v = s_origHand ? s_origHand(pad) : 0;
    if (v == 0 && s_wasActive && IsPlayerPad(pad) && RoleHeld(R_HANDBRAKE)) { LogCtrl("freio de mao"); return 255; }
    return v;
}
static int16_t Hook_GetSteeringLeftRight(void* pad)
{
    int16_t v = s_origSteer ? s_origSteer(pad) : 0;
    if (v == 0 && s_wasActive && IsPlayerPad(pad))
    {
        const bool l = RoleHeld(R_LEFT), r = RoleHeld(R_RIGHT);
        if (l != r) { LogCtrl(l ? "esquerda" : "direita"); return l ? -128 : 128; }
    }
    return v;
}
static bool Hook_GetHorn(void* pad, bool bEnableTouch)
{
    bool v = s_origHorn ? s_origHorn(pad, bEnableTouch) : false;
    if (!v && s_wasActive && IsPlayerPad(pad) && RoleHeld(R_HORN)) return true;
    return v;
}

// Escreve o estado dos botoes direto no CControllerState (NewState) do pad 0, logo depois de o jogo atualizar os pads. Cobre o caso
// do carro ler o estado do pad sem passar pelas funcoes CPad::Get... acima. Offsets de CControllerState (int16): LeftStickX +0x0,
// RightShoulder1 +0xC (freio de mao), ButtonSquare +0x1C (freio/re), ButtonCross +0x20 (acelerar), ShockButtonL +0x24 (buzina).
static void InjectPadState()
{
    if (!s_getPad) return;
    char* pad = (char*)s_getPad(0);
    if (!pad) return;
    int16_t cross = 0, square = 0, rs1 = 0, shock = 0, stick = 0;
    if (RoleHeld(R_ACCEL))     cross = 255;
    if (RoleHeld(R_BRAKE))     square = 255;
    if (RoleHeld(R_HANDBRAKE)) rs1 = 255;
    if (RoleHeld(R_HORN))      shock = 255;
    const bool l = RoleHeld(R_LEFT), r = RoleHeld(R_RIGHT);
    if (l != r) stick = l ? -128 : 128;
    int16_t* st = (int16_t*)pad;
    if (cross)  st[0x20 / 2] = cross;
    if (square) st[0x1C / 2] = square;
    if (rs1)    st[0x0C / 2] = rs1;
    if (shock)  st[0x24 / 2] = shock;
    if (stick)  st[0x00 / 2] = stick;
    if (cross || square || rs1 || shock || stick) LogCtrl("estado do pad escrito");
}

static void Hook_UpdatePads()
{
    if (s_origUpdatePads) s_origUpdatePads();
    if (s_wasActive) InjectPadState();
}

static bool HookFn(void* h, const char* sym, void* hook, void** orig)
{
    uintptr_t fn = aml->GetSym(h, sym);
    if (!fn) { if (fileLog) fileLog->Log(std::string("PassengerTouch: simbolo ausente: ") + sym); return false; }
    bool ok = aml->Hook((void*)fn, hook, orig);
    if (!*orig) ok = false;
    if (fileLog) fileLog->Log(std::string("PassengerTouch: hook ") + sym + (ok ? " OK" : " FALHOU"));
    if (ok) s_hookCount++;
    return ok;
}

void PassengerTouch::Init(void* hGTASA)
{
    s_table = nullptr;
    if (!hGTASA || !aml) return;
    s_table = (void**)aml->GetSym(hGTASA, "_ZN15CTouchInterface10m_pWidgetsE");
    if (fileLog)
        fileLog->Log(s_table ? "PassengerTouch: CTouchInterface::m_pWidgets OK"
                             : "PassengerTouch: CTouchInterface::m_pWidgets MISSING (botoes de dirigir do passageiro indisponiveis)");

    // V140: intercepta as leituras de controle do carro (so agem com o modo Jogador ativo; fora dele devolvem o original)
    s_getPad = (void* (*)(int))aml->GetSym(hGTASA, "_ZN4CPad6GetPadEi");
    HookFn(hGTASA, "_ZN4CPad13GetAccelerateEv", (void*)&Hook_GetAccelerate, (void**)&s_origAccel);
    HookFn(hGTASA, "_ZN4CPad8GetBrakeEv", (void*)&Hook_GetBrake, (void**)&s_origBrake);
    HookFn(hGTASA, "_ZN4CPad12GetHandBrakeEv", (void*)&Hook_GetHandBrake, (void**)&s_origHand);
    HookFn(hGTASA, "_ZN4CPad20GetSteeringLeftRightEv", (void*)&Hook_GetSteeringLeftRight, (void**)&s_origSteer);
    HookFn(hGTASA, "_ZN4CPad7GetHornEb", (void*)&Hook_GetHorn, (void**)&s_origHorn);
    HookFn(hGTASA, "_ZN4CPad10UpdatePadsEv", (void*)&Hook_UpdatePads, (void**)&s_origUpdatePads);
    if (fileLog) fileLog->Log("PassengerTouch: " + std::to_string(s_hookCount) + "/6 hooks de controle instalados, GetPad " + std::string(s_getPad ? "OK" : "MISSING"));
}

static void Rescan(bool logTable)
{
    s_cachedCount = 0;
    s_conflictCount = 0;
    for (int i = 0; i < 128; i++) s_slotPtr[i] = nullptr;
    for (int i = 0; i < R_COUNT; i++) s_role[i] = nullptr;
    if (!s_table) return;

    const size_t offMap = OffHidMapping();
    int invalidRun = 0;
    int valid = 0;
    for (int i = 0; i < kMaxSlots && invalidRun < 8; i++)
    {
        void* p = nullptr;
        if (!SafeRead(&s_table[i], &p, sizeof(p))) { invalidRun++; continue; }
        if (!p) continue;                       // slot vazio: segue
        if ((uintptr_t)p & 3u) { invalidRun++; continue; }

        void* vt = nullptr;
        int32_t mapping = -1;
        if (!SafeRead(p, &vt, sizeof(vt)) || !vt) { invalidRun++; continue; }
        if (!SafeRead((char*)p + offMap, &mapping, sizeof(mapping))) { invalidRun++; continue; }
        if (mapping < 0 || mapping >= PT_NUM_MAPPINGS) { invalidRun++; continue; }
        invalidRun = 0;
        valid++;
        s_slotPtr[i] = (char*)p;
        for (int rr = 0; rr < R_COUNT; rr++) if (mapping == kRoleHid[rr] && !s_role[rr]) s_role[rr] = (char*)p;

        if (logTable && fileLog)
        {
            uint8_t en = 0;
            SafeRead((char*)p + OffEnabled(), &en, 1);
            fileLog->Log("PassengerTouch: widget[" + std::to_string(i) + "] hid=" + std::to_string(mapping) +
                         " enabled=" + std::to_string((int)en));
        }

        if (IsOnFootMapping(mapping) && s_conflictCount < kMaxCached)
            s_conflict[s_conflictCount++] = (char*)p;

        if (IsDrivingMapping(mapping) && s_cachedCount < kMaxCached)
        {
            s_cached[s_cachedCount] = (char*)p;
            s_cachedMap[s_cachedCount] = mapping;
            s_cachedCount++;
        }
    }
    for (int rr = 0; rr < R_COUNT; rr++)      // HID nao achado: usa a posicao da tabela (CTouchInterface::WidgetIDs)
        if (!s_role[rr] && kRoleSlot[rr] < 128) s_role[rr] = s_slotPtr[kRoleSlot[rr]];
    if (logTable && fileLog)
        fileLog->Log("PassengerTouch: papeis acelerar=" + std::to_string(s_role[R_ACCEL] != nullptr) + " freio=" + std::to_string(s_role[R_BRAKE] != nullptr) +
                     " mao=" + std::to_string(s_role[R_HANDBRAKE] != nullptr) + " esq=" + std::to_string(s_role[R_LEFT] != nullptr) +
                     " dir=" + std::to_string(s_role[R_RIGHT] != nullptr) + " buzina=" + std::to_string(s_role[R_HORN] != nullptr));
    if (logTable && fileLog)
        fileLog->Log("PassengerTouch: " + std::to_string(valid) + " widgets validos, " + std::to_string(s_cachedCount) + " de dirigir");
}

void PassengerTouch::Update(bool active, int dtMs)
{
    if (!active)
    {
        if (s_wasActive)
        {
            s_wasActive = false;
            const size_t offEn0 = OffEnabled();
            for (int i = 0; i < s_disabledCount; i++)    // religa os widgets de andar a pe que desligamos
            {
                uint8_t cur = 0;
                if (SafeRead(s_disabledByUs[i] + offEn0, &cur, 1)) { s_disabledByUs[i][offEn0] = 1; s_disabledByUs[i][offEn0 + 1] = 1; }
            }
            s_disabledCount = 0;
            s_cachedCount = 0;
            s_conflictCount = 0;
            if (fileLog) fileLog->Log("PassengerTouch: desativado (widgets forcados=" + std::to_string(s_forced) + ")");
        }
        return;   // fora do modo Jogador: custo zero
    }
    if (!s_table) return;

    if (!s_wasActive)
    {
        s_wasActive = true;
        s_forced = 0;
        s_disabledCount = 0;
        s_rescanMs = 0;
        Rescan(true);   // 1a vez: loga a tabela inteira
        if (s_cachedCount == 0 && fileLog)
            fileLog->Log("PassengerTouch: AVISO nenhum widget de dirigir encontrado na tabela (envie este log)");
    }
    else
    {
        s_rescanMs += dtMs;
        if (s_rescanMs >= 1000) { s_rescanMs = 0; Rescan(false); }   // os widgets podem ser recriados (troca de layout/pausa)
    }

    static int s_diagMs = 0, s_diagLines = 0;
    s_diagMs += dtMs;
    if (s_diagMs >= 1500 && s_diagLines < 40 && fileLog)
    {
        s_diagMs = 0; s_diagLines++;
        static const char* kName[R_COUNT] = { "acel", "freio", "mao", "esq", "dir", "buzina" };
#if defined(__LP64__) || defined(__aarch64__)
        const size_t offTouch = 0x84;
#else
        const size_t offTouch = 0x78;
#endif
        std::string line = "PassengerTouch: diag";
        for (int i = 0; i < R_COUNT; i++)
        {
            int32_t ti = -99; uint8_t en = 0, ca = 0;
            if (s_role[i]) { SafeRead(s_role[i] + offTouch, &ti, sizeof(ti)); SafeRead(s_role[i] + OffEnabled(), &en, 1); SafeRead(s_role[i] + OffEnabled() + 1, &ca, 1); }
            line += std::string(" | ") + kName[i] + (s_role[i] ? "" : "(NULO)") + " seg=" + std::to_string((int)RoleHeld(i)) +
                    " touch=" + std::to_string(ti) + " en=" + std::to_string((int)en) + "/" + std::to_string((int)ca);
        }
        fileLog->Log(line);
    }

    const size_t offEn = OffEnabled();
    const size_t offCache = offEn + 1;   // m_bCachedEnabled: e o que o processamento de toque costuma consultar

    // 1) widgets de dirigir: liga os DOIS flags (visivel + recebe toque)
    for (int i = 0; i < s_cachedCount; i++)
    {
        uint8_t en = 0, ca = 0;
        if (!SafeRead(s_cached[i] + offEn, &en, 1)) continue;
        SafeRead(s_cached[i] + offCache, &ca, 1);
        if (!en || !ca)
        {
            s_cached[i][offEn] = 1;      // ponteiro ja validado pela sonda segura
            s_cached[i][offCache] = 1;
            s_forced++;
            if (s_forced == 1 && fileLog)
                fileLog->Log("PassengerTouch: widget hid=" + std::to_string(s_cachedMap[i]) + " estava desligado (enabled=" +
                             std::to_string((int)en) + " cached=" + std::to_string((int)ca) + ") - ligado");
        }
    }

    // 2) widgets de andar a pe (atacar, correr, pular, agachar, joystick): ocupam o mesmo lugar da tela que acelerar/freio e
    //    ficam com os toques. Desliga enquanto eu dirijo de passageiro; religa ao sair do modo Jogador.
    for (int i = 0; i < s_conflictCount; i++)
    {
        uint8_t en = 0;
        if (!SafeRead(s_conflict[i] + offEn, &en, 1)) continue;
        if (en)
        {
            bool known = false;
            for (int k = 0; k < s_disabledCount; k++) if (s_disabledByUs[k] == s_conflict[i]) { known = true; break; }
            if (!known && s_disabledCount < kMaxCached) s_disabledByUs[s_disabledCount++] = s_conflict[i];
            s_conflict[i][offEn] = 0;
            s_conflict[i][offCache] = 0;
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// V142: aplicar os botoes da tela DIRETO na viatura.
// Os hooks de CPad e o estado do pad so ajudam se a viatura ler o pad. Com um ped da IA no volante o jogo pode simplesmente nao
// chamar CVehicle::ProcessControlInputs (que e quem le o pad e escreve os pedais). Entao, no modo Jogador, chamamos essa funcao
// virtual nos mesmos (vtable +0xC8 = indice 25, igual em 32 e 64 bits) com o pad 0: ela le os nossos hooks (botoes da tela) e
// faz tudo igual ao jogador dirigindo (direcao suavizada, re, freio de mao).
// Se depois disso o pedal continuar em 0 com o botao apertado, escreve o pedal direto (so 64 bits; offsets do libGTASA_64_imodisa.h):
//   CVehicle: m_nVehicleFlags +0x568 (bit 5 = bIsHandbrakeOn), m_fSteerAngle +0x600, m_fGasPedal +0x608, m_fBrakePedal +0x60C.
// ---------------------------------------------------------------------------------------------------------------------
#if defined(__LP64__) || defined(__aarch64__)
static constexpr size_t kVehFlags = 0x568, kVehSteer = 0x600, kVehGas = 0x608, kVehBrake = 0x60C;
static constexpr size_t kVtblProcessControlInputs = 25 * 8;
static constexpr bool kDirectWrite = true;
#else
static constexpr size_t kVehFlags = 0, kVehSteer = 0, kVehGas = 0, kVehBrake = 0;
static constexpr size_t kVtblProcessControlInputs = 25 * 4;
static constexpr bool kDirectWrite = false;   // offsets de 32 bits nao conferidos: so usa a rotina do jogo
#endif

static bool PedalOk(float v) { return v == v && v > -2.0f && v < 2.0f; }   // descarta NaN / lixo

// V172: o que NOS escrevemos por ultimo nos pedais/direcao (para soltar quando o botao e solto; ver DriveVehicle)
static bool  s_wroteGasBrake = false, s_wroteSteer = false;
static float s_lastGas = 0.0f, s_lastBrk = 0.0f, s_lastSteer = 0.0f;
static void* s_lastVeh = nullptr;

void PassengerTouch::HoldNoGas(void* veh, float fwdSpeed)
{
    if (!kDirectWrite || !veh) return;
    char* v = (char*)veh;
    float gas = 0.0f;
    if (!SafeRead(v + kVehGas, &gas, 4) || !PedalOk(gas)) return;
    if (gas < -0.001f || (gas > 0.001f && fabsf(fwdSpeed) < 3.0f))
        *(float*)(v + kVehGas) = 0.0f;
}

void PassengerTouch::DriveVehicle(void* veh, float fwdSpeed)
{
    if (!veh || !s_wasActive) return;
    char* v = (char*)veh;

    // 1) rotina do proprio jogo (le CPad::GetPad(0) -> nossos hooks)
    void** vt = nullptr;
    void* fn = nullptr;
    if (SafeRead(v, &vt, sizeof(vt)) && vt && SafeRead((char*)vt + kVtblProcessControlInputs, &fn, sizeof(fn)) && fn)
        ((void (*)(void*, uint8_t))fn)(veh, 0);

    const bool accel = RoleHeld(R_ACCEL), brake = RoleHeld(R_BRAKE), hand = RoleHeld(R_HANDBRAKE);
    const bool left = RoleHeld(R_LEFT), right = RoleHeld(R_RIGHT);

    // 2) confere o resultado e, se o jogo nao aplicou, escreve direto
    float gas = 0, brk = 0, steer = 0; uint8_t flags = 0;
    bool rd = kDirectWrite && SafeRead(v + kVehGas, &gas, 4) && SafeRead(v + kVehBrake, &brk, 4) &&
              SafeRead(v + kVehSteer, &steer, 4) && SafeRead(v + kVehFlags, &flags, 1) && PedalOk(gas) && PedalOk(brk) && PedalOk(steer);

    static int s_dLines = 0, s_dMs = 0, s_fixLog = 0;
    s_dMs += 16;
    if (s_dMs >= 1500 && s_dLines < 60 && fileLog && (accel || brake || hand || left || right))
    {
        s_dMs = 0; s_dLines++;
        fileLog->Log("PassengerTouch: DriveVehicle botoes a=" + std::to_string(accel) + " f=" + std::to_string(brake) + " m=" + std::to_string(hand) +
                     " e=" + std::to_string(left) + " d=" + std::to_string(right) + " | pedais gas=" + std::to_string(gas) +
                     " freio=" + std::to_string(brk) + " dir=" + std::to_string(steer) + " vel=" + std::to_string(fwdSpeed) + " leitura=" + std::to_string(rd));
    }
    if (!rd) return;

    // V172: trocou de viatura -> esquece o que escrevemos antes
    if (veh != s_lastVeh) { s_lastVeh = veh; s_wroteGasBrake = false; s_wroteSteer = false; }

    // V172: SOLTEI o botao. Com um ped da IA no volante a rotina do jogo nao zera os pedais (o pad dela e do jogador), entao o
    // pedal que NOS escrevemos ficava preso em 1.0: o motor continuava no maximo (som do ronco travado), o carro seguia acelerando e o
    // freio parecia demorar. Agora, ao soltar, zera so o que nos escrevemos (se o jogo ja mudou o valor, nao mexe: ex. volante da tela).
    if (s_wroteGasBrake && !accel && !brake)
    {
        if (fabsf(gas - s_lastGas) < 0.01f && fabsf(brk - s_lastBrk) < 0.01f)
        {
            *(float*)(v + kVehGas) = 0.0f;
            *(float*)(v + kVehBrake) = 0.0f;
            gas = 0.0f; brk = 0.0f;
        }
        s_wroteGasBrake = false;
    }
    if (s_wroteSteer && !left && !right)
    {
        if (fabsf(steer - s_lastSteer) < 0.01f) { *(float*)(v + kVehSteer) = 0.0f; steer = 0.0f; }
        s_wroteSteer = false;
    }

    bool fixed = false;
    if (accel && !brake && gas < 0.05f)                        { gas = 1.0f; brk = 0.0f; fixed = true; }
    else if (brake && !accel && gas > -0.05f && brk < 0.05f)   // freio: se esta quase parado vira re, senao freia
    {
        if (fwdSpeed < 1.0f) { gas = -1.0f; brk = 0.0f; } else { gas = 0.0f; brk = 1.0f; }
        fixed = true;
    }
    if (fixed)
    {
        *(float*)(v + kVehGas) = gas;       // ponteiro ja validado pela sonda segura acima
        *(float*)(v + kVehBrake) = brk;
        s_wroteGasBrake = true; s_lastGas = gas; s_lastBrk = brk;
    }
    {
        // V172: motor LIGADO enquanto eu acelero/freio (bEngineOn = bit 0x10 do mesmo byte de flags do freio de mao 0x20).
        // Sem isso, com a viatura de motor desligado o som do ronco so aparecia segundos depois.
        unsigned char nf = flags;
        if (accel || brake) nf |= 0x10;
        if (hand) nf |= 0x20;
        if (nf != flags) { v[kVehFlags] = (char)nf; if (hand && !(flags & 0x20)) fixed = true; }
    }
    if (left != right && fabsf(steer) < 0.01f)
    {
        // a rotina do jogo nao estercou: sem o limite de esterco do handling nao da pra calcular o angulo exato; usa um angulo seguro
        *(float*)(v + kVehSteer) = left ? 0.35f : -0.35f;   // radianos (~20 graus); o sinal pode precisar inverter: veja o log
        s_wroteSteer = true; s_lastSteer = left ? 0.35f : -0.35f;
        fixed = true;
    }
    if (fixed && s_fixLog < 6 && fileLog)
    {
        s_fixLog++;
        fileLog->Log("PassengerTouch: o jogo NAO aplicou os botoes na viatura - pedais escritos direto (gas=" + std::to_string(gas) + " freio=" + std::to_string(brk) + ")");
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// V161: o jogador esta executando a tarefa nativa ENTRAR COMO MOTORISTA? (botao padrao de entrar no carro do jogo)
// Layout (libGTASA_64_imodisa.h): CPed::m_pPedIntelligence +0x538; CPedIntelligence::m_taskManager +0x8 (m_tasks[5] no inicio);
// CTask vtable: GetSubTask +0x18 (indice 3), GetTaskType +0x28 (indice 5); CTaskComplexEnterCar::m_pTargetVehicle +0x18.
// TASK_COMPLEX_ENTER_CAR_AS_DRIVER = 701.
// ---------------------------------------------------------------------------------------------------------------------
void* PassengerTouch::GetEnterAsDriverTarget(void* cped)
{
#if defined(__LP64__) || defined(__aarch64__)
    if (!cped) return nullptr;
    char* intel = nullptr;
    if (!SafeRead((const char*)cped + 0x538, &intel, sizeof(intel)) || !intel) return nullptr;
    void* tasks[5] = { nullptr, nullptr, nullptr, nullptr, nullptr };
    if (!SafeRead(intel + 0x8, tasks, sizeof(tasks))) return nullptr;
    for (int i = 0; i < 5; i++)
    {
        void* t = tasks[i];
        for (int depth = 0; t && depth < 4; depth++)
        {
            void** vt = nullptr;
            if (!SafeRead(t, &vt, sizeof(vt)) || !vt) break;
            void* fnType = nullptr;
            void* fnSub = nullptr;
            if (!SafeRead(&vt[5], &fnType, sizeof(fnType)) || !fnType) break;
            const int type = ((int (*)(void*))fnType)(t);
            if (type == 701)
            {
                void* target = nullptr;
                if (SafeRead((const char*)t + 0x18, &target, sizeof(target)) && target) return target;
                return nullptr;
            }
            if (!SafeRead(&vt[3], &fnSub, sizeof(fnSub)) || !fnSub) break;
            t = ((void* (*)(void*))fnSub)(t);
        }
    }
#else
    (void)cped;
#endif
    return nullptr;
}

// V163/V165: estado do motor da viatura. Offsets conferidos nos headers imodisa: CVehicle::m_nVehicleFlags = +0x568 (64 bits) / +0x42C (32 bits);
// bEngineOn = bit 4 do primeiro byte. Leitura e escrita com sonda segura (nao crasha se a viatura sumiu / layout diferente).
#if defined(__LP64__) || defined(__aarch64__)
static constexpr size_t kVehFlagsOff = 0x568;
#else
static constexpr size_t kVehFlagsOff = 0x42C;
#endif

bool PassengerTouch::ReadVehicleEngineOn(void* veh, bool& on)
{
    if (!veh) return false;
    unsigned char b = 0;
    if (!SafeRead((const char*)veh + kVehFlagsOff, &b, 1)) return false;
    on = (b & 0x10) != 0;
    return true;
}

// V165: escreve o bit bEngineOn DIRETO (silencioso: sem passar pelo opcode do motor, que dispara o som de ligar/desligar).
bool PassengerTouch::WriteVehicleEngineOn(void* veh, bool on)
{
    if (!veh) return false;
    unsigned char b = 0;
    if (!SafeRead((const char*)veh + kVehFlagsOff, &b, 1)) return false;   // ponteiro validado pela sonda segura
    const unsigned char nb = on ? (unsigned char)(b | 0x10) : (unsigned char)(b & ~0x10);
    if (nb != b) ((unsigned char*)veh)[kVehFlagsOff] = nb;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// V175: DIAGNOSTICO DE AUDIO (somente leitura). Offsets 64 bits (libGTASA_64_imodisa.h):
//   CEntity status: byte +0x5A (bits altos >>3) | CVehicle::m_VehicleAudioEntity +0x198 | pDriver +0x5A0
//   audio (relativo a +0x198): m_bInitialised +0xB8, m_bPlayerDriven +0xB9, m_bPlayerOnlyAttached +0xBA, m_bPlayerDriverAboutToExit +0xBB,
//     m_State +0xBD, m_AudioGear +0xBE, m_bSilentStalled +0xD0, m_DummyEngineBank +0xF0 (i16), m_PlayerEngineBank +0xF2 (i16),
//     m_CurrentDummyEngineVolume +0x2F4 (f), m_CurrentDummyEngineFrequency +0x2F8 (f), m_fFadeIn +0x300 (f), m_fFadeOut +0x304 (f)
//   CVehicle: m_nCurrentGear +0x628 (u8), m_fGearChangeCount +0x62C (f), m_fWheelSpinForAudio +0x630 (f), gas +0x608, freio +0x60C,
//     flags +0x568 (bit 0x10 = motor ligado), AutoPilot +0x4C0: DrivingMode +0x29, Mission +0x2A, ActualSpeed +0x38, CruiseSpeed +0x40
// Loga uma linha quando muda um campo discreto (modo do audio, estado, marcha, bancos, status) e uma linha a cada 500 ms se a viatura esta
// em movimento ou eu estou acelerando/freando (ate 400 linhas por sessao do modo manual).
// ---------------------------------------------------------------------------------------------------------------------
struct AudioDiagSnap {
    bool valid = false;
    int status = -1, pd = -1, pa = -1, ex = -1, st = -1, ag = -1, dBank = -99, pBank = -99, gear = -1, eng = -1, drv = -1;
};
static AudioDiagSnap s_adPrev;
static int s_adMs = 0, s_adLines = 0;
static void* s_adVeh = nullptr;

void PassengerTouch::AudioDiagReset() { s_adPrev = AudioDiagSnap(); s_adMs = 0; s_adLines = 0; s_adVeh = nullptr; }

void PassengerTouch::AudioDiagTick(void* veh, float fwdSpeed)
{
#if defined(__LP64__) || defined(__aarch64__)
    if (!veh || !fileLog || s_adLines >= 400) return;
    char* v = (char*)veh;
    const size_t A = 0x198;
    unsigned char init = 0;
    if (!SafeRead(v + A + 0xB8, &init, 1) || !init) return;
    if (veh != s_adVeh) { s_adVeh = veh; s_adPrev = AudioDiagSnap(); s_adMs = 0; }

    unsigned char stb = 0, pd = 0, pa = 0, ex = 0, st = 0, ag = 0, fl = 0, gear = 0, ss = 0;
    int16_t dBank = 0, pBank = 0;
    float dVol = 0, dFreq = 0, fIn = 0, fOut = 0, gas = 0, brk = 0, gcc = 0, wsa = 0, apSpeed = 0;
    unsigned char apMode = 0, apMission = 0, apCruise = 0;
    void* drv = nullptr;
    SafeRead(v + 0x5A, &stb, 1);
    SafeRead(v + A + 0xB9, &pd, 1); SafeRead(v + A + 0xBA, &pa, 1); SafeRead(v + A + 0xBB, &ex, 1);
    SafeRead(v + A + 0xBD, &st, 1); SafeRead(v + A + 0xBE, &ag, 1); SafeRead(v + A + 0xD0, &ss, 1);
    SafeRead(v + A + 0xF0, &dBank, 2); SafeRead(v + A + 0xF2, &pBank, 2);
    SafeRead(v + A + 0x2F4, &dVol, 4); SafeRead(v + A + 0x2F8, &dFreq, 4);
    SafeRead(v + A + 0x300, &fIn, 4); SafeRead(v + A + 0x304, &fOut, 4);
    SafeRead(v + kVehGas, &gas, 4); SafeRead(v + kVehBrake, &brk, 4); SafeRead(v + kVehFlags, &fl, 1);
    SafeRead(v + 0x628, &gear, 1); SafeRead(v + 0x62C, &gcc, 4); SafeRead(v + 0x630, &wsa, 4);
    SafeRead(v + 0x4C0 + 0x29, &apMode, 1); SafeRead(v + 0x4C0 + 0x2A, &apMission, 1);
    SafeRead(v + 0x4C0 + 0x38, &apSpeed, 4); SafeRead(v + 0x4C0 + 0x40, &apCruise, 1);
    SafeRead(v + 0x5A0, &drv, sizeof(drv));

    AudioDiagSnap cur;
    cur.valid = true; cur.status = (stb >> 3) & 0x1F; cur.pd = pd; cur.pa = pa; cur.ex = ex; cur.st = st; cur.ag = ag;
    cur.dBank = dBank; cur.pBank = pBank; cur.gear = gear; cur.eng = (fl & 0x10) ? 1 : 0; cur.drv = drv ? 1 : 0;

    auto dump = [&](const char* why) {
        s_adLines++;
        fileLog->Log(std::string("PassengerTouch: audio diag [") + why + "] status=" + std::to_string(cur.status) + " playerDriven=" + std::to_string(cur.pd) +
            " onlyAttached=" + std::to_string(cur.pa) + " saindo=" + std::to_string(cur.ex) + " estado=" + std::to_string(cur.st) +
            " marchaAudio=" + std::to_string(cur.ag) + " bancoDummy=" + std::to_string((int)dBank) + " bancoJogador=" + std::to_string((int)pBank) +
            " | volDummy=" + std::to_string(dVol) + " freqDummy=" + std::to_string(dFreq) + " fadeIn=" + std::to_string(fIn) + " fadeOut=" + std::to_string(fOut) +
            " estolMudo=" + std::to_string((int)ss) + " | marcha=" + std::to_string((int)gear) + " trocaMarcha=" + std::to_string(gcc) +
            " giroRoda=" + std::to_string(wsa) + " gas=" + std::to_string(gas) + " freio=" + std::to_string(brk) + " motor=" + std::to_string(cur.eng) +
            " | piloto modo=" + std::to_string((int)apMode) + " missao=" + std::to_string((int)apMission) + " vAtual=" + std::to_string(apSpeed) +
            " vCruzeiro=" + std::to_string((int)apCruise) + " | motoristaPtr=" + std::to_string(cur.drv) + " vel=" + std::to_string(fwdSpeed));
    };

    s_adMs += 16;
    const bool changed = s_adPrev.valid && (cur.status != s_adPrev.status || cur.pd != s_adPrev.pd || cur.pa != s_adPrev.pa || cur.ex != s_adPrev.ex ||
                         cur.st != s_adPrev.st || cur.ag != s_adPrev.ag || cur.dBank != s_adPrev.dBank || cur.pBank != s_adPrev.pBank ||
                         cur.gear != s_adPrev.gear || cur.eng != s_adPrev.eng || cur.drv != s_adPrev.drv);
    if (!s_adPrev.valid) { dump("inicio"); s_adMs = 0; }
    else if (changed) { dump("MUDOU"); s_adMs = 0; }
    else if (s_adMs >= 500 && (fabsf(fwdSpeed) > 2.0f || RoleHeld(R_ACCEL) || RoleHeld(R_BRAKE))) { dump("amostra"); s_adMs = 0; }
    s_adPrev = cur;
#else
    (void)veh; (void)fwdSpeed;
#endif
}

// ---------------------------------------------------------------------------------------------------------------------
// V176: leitura dos meus controles (botoes da tela + controle fisico) para o metodo "IA guiada" do manual.
// Usa as funcoes ORIGINAIS de CPad (o que o controle fisico manda) e soma os widgets da tela. Nao escreve nada em lugar nenhum.
// Convencao igual a dos hooks acima: esquerda = negativo (-128), direita = positivo (+128).
// ---------------------------------------------------------------------------------------------------------------------
static float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

void PassengerTouch::ReadManualInput(float& accel, float& brake, float& steer, bool& hand)
{
    accel = 0.0f; brake = 0.0f; steer = 0.0f; hand = false;
    int a = 0, b = 0, h = 0, s = 0;
    void* pad = s_getPad ? s_getPad(0) : nullptr;
    if (pad)
    {
        if (s_origAccel) a = s_origAccel(pad);
        if (s_origBrake) b = s_origBrake(pad);
        if (s_origHand)  h = s_origHand(pad);
        if (s_origSteer) s = s_origSteer(pad);
    }
    if (RoleHeld(R_ACCEL))     a = 255;
    if (RoleHeld(R_BRAKE))     b = 255;
    if (RoleHeld(R_HANDBRAKE)) h = 255;
    const bool l = RoleHeld(R_LEFT), r = RoleHeld(R_RIGHT);
    if (l != r) s = l ? -128 : 128;
    accel = Clamp01((float)a / 255.0f);
    brake = Clamp01((float)b / 255.0f);
    hand = h > 40;
    float st = (float)s / 128.0f;
    steer = st < -1.0f ? -1.0f : (st > 1.0f ? 1.0f : st);
}

// ---------------------------------------------------------------------------------------------------------------------
// V176: metodo 3 "DOIS MOTORISTAS" (experimental, so 64 bits). CVehicle::pDriver = +0x5A0 (libGTASA_64_imodisa.h).
// Enquanto ativo, pDriver aponta para o ped do JOGADOR (o jogo passa a ver o jogador como motorista da viatura: som/controle), mas o
// parceiro continua sentado no volante (a tarefa dele nao e mexida). Tudo com sonda segura. O ponteiro original e devolvido no Restore.
// ---------------------------------------------------------------------------------------------------------------------
static void* s_twoVeh = nullptr;
static void* s_twoOrig = nullptr;
static void* s_twoPlayer = nullptr;

bool PassengerTouch::TwoDriversApply(void* veh, void* partnerPed, void* playerPed)
{
#if defined(__LP64__) || defined(__aarch64__)
    if (!veh || !playerPed) return false;
    char* v = (char*)veh;
    void* cur = nullptr;
    if (!SafeRead(v + 0x5A0, &cur, sizeof(cur))) return false;
    if (!s_twoOrig)
    {
        if (!partnerPed || cur != partnerPed) return false;      // so entra quando o motorista atual e mesmo o parceiro
        s_twoOrig = partnerPed; s_twoVeh = veh; s_twoPlayer = playerPed;
        if (fileLog) fileLog->Log("PassengerTouch: dois motoristas ATIVO (pDriver da viatura agora aponta para o jogador; parceiro segue no volante)");
    }
    else if (veh != s_twoVeh || playerPed != s_twoPlayer) { s_twoOrig = nullptr; s_twoVeh = nullptr; s_twoPlayer = nullptr; return false; }
    else if (cur != s_twoOrig && cur != s_twoPlayer)
    {
        // o jogo trocou o motorista por conta propria (parceiro saiu, viatura reciclada...): abandona sem escrever nada
        if (fileLog) fileLog->Log("PassengerTouch: dois motoristas abandonado (o jogo mudou o motorista da viatura)");
        s_twoOrig = nullptr; s_twoVeh = nullptr; s_twoPlayer = nullptr;
        return false;
    }
    if (cur != s_twoPlayer) *(void**)(v + 0x5A0) = s_twoPlayer;   // ponteiro ja validado pela sonda segura acima
    return true;
#else
    (void)veh; (void)partnerPed; (void)playerPed;
    return false;
#endif
}

void PassengerTouch::TwoDriversRestore(void* veh)
{
#if defined(__LP64__) || defined(__aarch64__)
    if (!s_twoOrig) return;
    void* orig = s_twoOrig; void* sv = s_twoVeh; void* pl = s_twoPlayer;
    s_twoOrig = nullptr; s_twoVeh = nullptr; s_twoPlayer = nullptr;
    if (!veh || veh != sv) return;
    void* cur = nullptr;
    if (!SafeRead((char*)veh + 0x5A0, &cur, sizeof(cur))) return;
    if (cur == pl) *(void**)((char*)veh + 0x5A0) = orig;          // so desfaz se ainda esta do jeito que NOS deixamos
    if (fileLog) fileLog->Log("PassengerTouch: dois motoristas encerrado (pDriver devolvido ao parceiro)");
#else
    (void)veh;
#endif
}
