#include "FuelAttendant.h"
#include "IniReaderWriter.hpp"
#include "CleoFunctions.h"
#include "GasolineSystem.h"
#include "BottomMessage.h"
#include "ModData.h"
#include "menuSZK/IMenuSZK.h"
#include <cmath>
#include <cstring>
#include <algorithm>
#include <dlfcn.h>
#include <aml/mod/amlmod.h>

extern IMenuSZK_v1* menuSZK;

static int s_ped = 0;
static void* s_pedPtr = nullptr; // CPed* do frentista (comparado no hook de render)
static bool s_preview = false;   // "Mostrar NPC": nunca salvo
static int s_pedVehicle = 0;
static bool s_dirtyPos = false;
static bool s_dirtyGear = false;

// ---------------------------------------------------------------------------------------------------------------------
// dummy "petrolcap" do modelo: CVehicleModelInfo::m_pStructure (+0x90) -> CVehicleStructure::m_positions[8] (GAS_CAP).
// Modelo sem o dummy fica com (0,0,0) => nao gera o pedestre (e nunca da crash: toda leitura e validada).
// So 64 bits (layout do libGTASA_64_imodisa.h). Em 32 bits devolve false (sem pedestre).
// ---------------------------------------------------------------------------------------------------------------------
static bool ReadPetrolCap(int modelId, CVector& out)
{
#if defined(__LP64__) || defined(__aarch64__)
    static void** s_modelInfoPtrs = nullptr;
    static bool s_tried = false;
    if (!s_tried)
    {
        s_tried = true;
        void* h = dlopen("libGTASA.so", RTLD_LAZY);
        if (h && aml) s_modelInfoPtrs = (void**)aml->GetSym(h, "_ZN10CModelInfo16ms_modelInfoPtrsE");
        if (fileLog)
            fileLog->Log(s_modelInfoPtrs ? "FuelAttendant: CModelInfo::ms_modelInfoPtrs OK" :
                                           "FuelAttendant: CModelInfo::ms_modelInfoPtrs MISSING (sem pedestre)");
    }
    if (!s_modelInfoPtrs || modelId < 400 || modelId > 20000) return false;
    void* mi = nullptr;
    if (!SZK_SafeRead((char*)s_modelInfoPtrs + (size_t)modelId * sizeof(void*), &mi, sizeof(mi)) || !mi) return false;
    void* st = nullptr;
    if (!SZK_SafeRead((char*)mi + 0x90, &st, sizeof(st)) || !st) return false;
    float v[3] = { 0, 0, 0 };
    if (!SZK_SafeRead((char*)st + 8 * sizeof(float) * 3, v, sizeof(v))) return false;
    for (float f : v)
        if (!(f > -50.0f && f < 50.0f)) return false;
    if (std::fabs(v[0]) < 0.01f && std::fabs(v[1]) < 0.01f && std::fabs(v[2]) < 0.01f) return false; // dummy ausente
    out = CVector(v[0], v[1], v[2]);
    return true;
#else
    (void)modelId;
    (void)out;
    return false;
#endif
}

static bool IsAircraftOrTruckModel(int model)
{
    // helicopteros, avioes e caminhao-tanque (455 padrao do abastecimento de aeronaves): fora do escopo
    static const int heli[] = { 417, 425, 447, 469, 487, 488, 497, 548, 563 };
    static const int plane[] = { 460, 464, 476, 511, 512, 513, 519, 520, 553, 577, 592, 593 };
    for (int m : heli)
        if (m == model) return true;
    for (int m : plane)
        if (m == model) return true;
    return model == 455 || model == 584 || model == 435 || model == 450 || model == 591;
}

static void ApplyPosition(int vehicleRef)
{
    if (s_ped <= 0 || !ACTOR_DEFINED(s_ped) || !CAR_DEFINED(vehicleRef)) return;
    CVector cap;
    if (!ReadPetrolCap(GET_CAR_MODEL(vehicleRef), cap)) return;

    const float side = (cap.x >= 0.0f) ? 1.0f : -1.0f; // lado do tanque
    CVector local(cap.x + side * (FUELNPC_X_CM / 100.0f), cap.y + FUELNPC_Y_CM / 100.0f, cap.z + FUELNPC_Z_CM / 100.0f);
    CVector world = GetCarPositionWithOffset(vehicleRef, local);
    if (FUELNPC_GROUND)
    {
        // V235: leitura de solo. Le a altura do chao no ponto X/Y do pedestre (tomando como base a altura do carro)
        // e poe o pedestre em pe nele (centro do ped ~1.0 m acima do chao) + ajuste Z do menu. Falhou a leitura: usa o Z normal.
        CVector carPos = GetCarPosition(vehicleRef);
        float gz = GET_GROUND_Z_FOR_3D_COORD(world.x, world.y, carPos.z + 1.5f);
        if (gz > -50.0f && gz < 3000.0f && std::fabs(gz - carPos.z) < 6.0f) world.z = gz + 1.0f + FUELNPC_Z_CM / 100.0f;
    }

    // heading do carro a partir do vetor "frente" (sem opcode de heading de carro)
    CVector p0 = GetCarPositionWithOffset(vehicleRef, CVector(0, 0, 0));
    CVector p1 = GetCarPositionWithOffset(vehicleRef, CVector(0, 5, 0));
    float carHeading = std::atan2(-(p1.x - p0.x), (p1.y - p0.y)) * 57.2957795f;
    float heading = carHeading + (side > 0 ? 90.0f : -90.0f) + (float)FUELNPC_ROT_DEG; // olha para o veiculo
    while (heading < 0.0f) heading += 360.0f;
    while (heading >= 360.0f) heading -= 360.0f;

    FREEZE_CHAR_POSITION(s_ped, false);
    SET_CHAR_COORDINATES(s_ped, world.x, world.y, world.z);
    SET_CHAR_HEADING(s_ped, heading);
    FREEZE_CHAR_POSITION(s_ped, true);
}

// ---------------------------------------------------------------------------------------------------------------------
// BRACO PARA FRENTE SEM ANIMACAO (portado do MGL Trunk Opener, "Experimental 2"): depois que o jogo monta o esqueleto
// (hook de CPed::PreRenderAfterTest, so para o frentista), gira ombro/cotovelo direto nas matrizes dos ossos (coordenadas do
// mundo) ate o braco apontar na elevacao escolhida: 0 = para baixo, 50 = para frente na horizontal. Tudo validado; se algum
// simbolo faltar ou a calibracao falhar, o braco simplesmente nao e mexido (sem crash).
// ---------------------------------------------------------------------------------------------------------------------
typedef void* (*SkinHierFn)(void* clump);
typedef int (*BoneIndexFn)(void* hier, int id);
typedef float* (*BoneMatsFn)(void* hier);
static SkinHierFn fnSkinHier = nullptr;
static BoneIndexFn fnBoneIndex = nullptr;
static BoneMatsFn fnBoneMats = nullptr;
static void (*PreRender_o)(void*) = nullptr;
static bool s_armHookOk = false;
static int s_offMatrix = 0, s_offRw = 0;

static inline float Dot3(const float* a, const float* b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
static inline void Cross3(const float* a, const float* b, float* o)
{
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}
static inline bool Norm3(float* v)
{
    float l = std::sqrt(Dot3(v, v));
    if (!(l > 1e-4f)) return false;
    v[0] /= l;
    v[1] /= l;
    v[2] /= l;
    return true;
}
static void Rodrigues(float* v, const float* k, float c, float sn)
{
    float x[3];
    Cross3(k, v, x);
    float d = Dot3(k, v) * (1.0f - c);
    for (int i = 0; i < 3; ++i) v[i] = v[i] * c + x[i] * sn + k[i] * d;
}
static void TurnBones(float** m, int first, int n, const float* pivotIn, const float* from, const float* to, const float* fallback, float w)
{
    float pivot[3] = { pivotIn[0], pivotIn[1], pivotIn[2] };
    float k[3];
    Cross3(from, to, k);
    float ang = std::atan2(std::sqrt(Dot3(k, k)), Dot3(from, to)) * w;
    if (!Norm3(k))
    {
        k[0] = fallback[0];
        k[1] = fallback[1];
        k[2] = fallback[2];
    }
    float c = std::cos(ang), sn = std::sin(ang);
    for (int i = first; i < n; ++i)
    {
        if (!m[i]) continue;
        for (int r = 0; r < 3; ++r) Rodrigues(m[i] + r * 4, k, c, sn);
        float rel[3] = { m[i][12] - pivot[0], m[i][13] - pivot[1], m[i][14] - pivot[2] };
        Rodrigues(rel, k, c, sn);
        for (int j = 0; j < 3; ++j) m[i][12 + j] = pivot[j] + rel[j];
    }
}
// bones: [0]=ombro [1]=cotovelo [2]=punho [3..4]=mao/dedos; R/F/U = eixos do pedestre. height 0..100 (0 baixo, 50 frente).
static void PoseArm(float** bones, const float* R, const float* F, const float* U, float height, float side)
{
    if (!bones[0] || !bones[1] || !bones[2]) return;
    float S[3], E[3], W[3];
    for (int i = 0; i < 3; ++i)
    {
        S[i] = bones[0][12 + i];
        E[i] = bones[1][12 + i];
        W[i] = bones[2][12 + i];
    }
    float upper[3], fore[3];
    for (int i = 0; i < 3; ++i)
    {
        upper[i] = E[i] - S[i];
        fore[i] = W[i] - E[i];
    }
    const float a = std::sqrt(Dot3(upper, upper)), b = std::sqrt(Dot3(fore, fore)), L = a + b;
    if (!Norm3(upper) || !Norm3(fore)) return;

    const float elev = (std::max(0.0f, std::min(100.0f, height)) / 100.0f - 0.5f) * 3.14159265f;
    float fwd = L * std::max(0.25f, (float)std::cos(elev));
    float up = L * std::sin(elev);
    float upLim = std::sqrt(std::max(0.0f, L * L - fwd * fwd));
    up = std::max(-upLim, std::min(upLim, up));

    float dir[3];
    for (int i = 0; i < 3; ++i) dir[i] = S[i] + F[i] * fwd + U[i] * up - S[i];
    float d = std::sqrt(Dot3(dir, dir));
    if (!Norm3(dir)) return;
    d = std::max((float)std::fabs(a - b) + 0.01f, std::min(L, d));

    float pole[3];
    for (int i = 0; i < 3; ++i) pole[i] = -U[i] + R[i] * side * 0.3f; // cotovelo para baixo e um pouco para fora
    float pd = Dot3(pole, dir);
    for (int i = 0; i < 3; ++i) pole[i] -= dir[i] * pd;
    if (!Norm3(pole))
    {
        for (int i = 0; i < 3; ++i) pole[i] = R[i] * side;
    }

    float x = (a * a - b * b + d * d) / (2.0f * d);
    float y = std::sqrt(std::max(0.0f, a * a - x * x));
    float newUpper[3], newFore[3];
    for (int i = 0; i < 3; ++i)
    {
        newUpper[i] = dir[i] * x + pole[i] * y;
        newFore[i] = dir[i] * d - newUpper[i];
    }
    if (!Norm3(newUpper) || !Norm3(newFore)) return;
    TurnBones(bones, 0, 5, S, upper, newUpper, R, 1.0f);
    float elbow[3], now[3];
    for (int i = 0; i < 3; ++i)
    {
        elbow[i] = bones[1][12 + i];
        now[i] = bones[2][12 + i] - elbow[i];
    }
    if (!Norm3(now)) return;
    TurnBones(bones, 1, 5, elbow, now, newFore, R, 1.0f);
}

static struct
{
    void* ped;
    float* mats;
    float* bone[5];
    float orig[5][16], mine[5][16];
} g_armBak = {};

static inline const float* MatOfPed(void* ped)
{
    if (!ped || !s_offMatrix) return nullptr;
    void* m = nullptr;
    if (!SZK_SafeRead((const char*)ped + s_offMatrix, &m, sizeof(m)) || !m || ((uintptr_t)m & 3)) return nullptr;
    return (const float*)m;
}

// acha o ponteiro da matriz (CPlaceable) e o RpClump dentro do CPed validando contra a posicao real do pedestre
static bool CalibratePed(void* ped, const CVector& pos)
{
    if (s_offMatrix && s_offRw) return true;
    s_offMatrix = s_offRw = 0;
    for (int off = (int)sizeof(void*); off <= 0x60; off += (int)sizeof(void*))
    {
        void* m = nullptr;
        if (!SZK_SafeRead((const char*)ped + off, &m, sizeof(m)) || !m || ((uintptr_t)m & 3)) continue;
        float f[16];
        if (!SZK_SafeRead(m, f, sizeof(f))) continue;
        float fl = std::sqrt(f[4] * f[4] + f[5] * f[5] + f[6] * f[6]);
        if (std::fabs(fl - 1.0f) > 0.05f) continue;
        if (std::fabs(f[12] - pos.x) < 1.5f && std::fabs(f[13] - pos.y) < 1.5f && std::fabs(f[14] - pos.z) < 3.0f)
        {
            s_offMatrix = off;
            break;
        }
    }
    if (!s_offMatrix)
    {
        if (fileLog) fileLog->Log("FuelAttendant: matriz do ped nao encontrada (braco desativado)");
        return false;
    }
    for (int k = 1; k <= 3; ++k)
    {
        int off = s_offMatrix + k * (int)sizeof(void*);
        void* c = nullptr;
        unsigned char type = 0;
        if (!SZK_SafeRead((const char*)ped + off, &c, sizeof(c)) || !c || ((uintptr_t)c & 3)) continue;
        if (SZK_SafeRead(c, &type, 1) && type == 2)
        {
            s_offRw = off;
            break;
        }
    }
    if (!s_offRw)
    {
        s_offMatrix = 0;
        if (fileLog) fileLog->Log("FuelAttendant: RpClump do ped nao encontrado (braco desativado)");
        return false;
    }
    if (fileLog)
        fileLog->Log(
            "FuelAttendant: calibracao do ped OK (matriz +" + std::to_string(s_offMatrix) + ", clump +" + std::to_string(s_offRw) + ")");
    return true;
}

static float* PedMats(void* ped, void** hierOut)
{
    if (!s_offRw || !fnSkinHier || !fnBoneMats) return nullptr;
    void* clump = nullptr;
    if (!SZK_SafeRead((const char*)ped + s_offRw, &clump, sizeof(clump)) || !clump) return nullptr;
    void* hier = fnSkinHier(clump);
    if (!hier) return nullptr;
    if (hierOut) *hierOut = hier;
    return fnBoneMats(hier);
}

static void ArmRestore(void* ped)
{
    if (!g_armBak.mats) return;
    if (g_armBak.ped == ped && PedMats(ped, nullptr) == g_armBak.mats)
        for (int i = 0; i < 5; ++i)
            if (g_armBak.bone[i] && !memcmp(g_armBak.bone[i], g_armBak.mine[i], sizeof(g_armBak.mine[i])))
                memcpy(g_armBak.bone[i], g_armBak.orig[i], sizeof(g_armBak.orig[i]));
    g_armBak.mats = nullptr;
}

static void ArmApply(void* ped)
{
    void* hier = nullptr;
    float* mats = PedMats(ped, &hier);
    const float* pm = MatOfPed(ped);
    if (!mats || !pm || !hier || !fnBoneIndex) return;
    const int base = FUELNPC_ARM_SIDE == 1 ? 32 : 22; // eBoneTag: ombro direito 22 / esquerdo 32
    float* bones[5];
    for (int i = 0; i < 5; ++i)
    {
        int ix = fnBoneIndex(hier, base + i);
        bones[i] = ix >= 0 ? mats + ix * 16 : nullptr;
        g_armBak.bone[i] = bones[i];
        if (bones[i]) memcpy(g_armBak.orig[i], bones[i], sizeof(g_armBak.orig[i]));
    }
    PoseArm(bones, pm, pm + 4, pm + 8, (float)FUELNPC_ARM_LIFT, FUELNPC_ARM_SIDE == 1 ? -1.0f : 1.0f);
    for (int i = 0; i < 5; ++i)
        if (bones[i]) memcpy(g_armBak.mine[i], bones[i], sizeof(g_armBak.mine[i]));
    g_armBak.ped = ped;
    g_armBak.mats = mats;
}

static void PreRender_h(void* self)
{
    const bool me = self && self == s_pedPtr && FUELNPC_HAND_OUT && s_armHookOk;
    if (me) ArmRestore(self);
    PreRender_o(self);
    if (me) ArmApply(self);
}

// instala o hook uma unica vez, na primeira vez que um frentista e criado (jogo ja rodando, thread do jogo)
static void EnsureArmHook()
{
    static bool tried = false;
    if (tried) return;
    tried = true;
    void* h = dlopen("libGTASA.so", RTLD_LAZY);
    if (!h || !aml) return;
    fnSkinHier = (SkinHierFn)aml->GetSym(h, "_Z29GetAnimHierarchyFromSkinClumpP7RpClump");
    fnBoneIndex = (BoneIndexFn)aml->GetSym(h, "_Z17RpHAnimIDGetIndexP16RpHAnimHierarchyi");
    fnBoneMats = (BoneMatsFn)aml->GetSym(h, "_Z30RpHAnimHierarchyGetMatrixArrayP16RpHAnimHierarchy");
    uintptr_t rProc = aml->GetSym(h, "_ZN4CPed18PreRenderAfterTestEv");
    if (!rProc) rProc = aml->GetSym(h, "_ZN7CEntity13UpdateRpHAnimEv");
    if (rProc && fnSkinHier && fnBoneIndex && fnBoneMats)
        s_armHookOk = aml->Hook((void*)rProc, (void*)PreRender_h, (void**)&PreRender_o) && PreRender_o;
    if (fileLog)
        fileLog->Log(s_armHookOk ? "FuelAttendant: hook do braco OK" :
                                   "FuelAttendant: hook do braco FALHOU (simbolos ausentes; braco fica parado para baixo)");
}

static void ApplyGear()
{
    if (s_ped <= 0 || !ACTOR_DEFINED(s_ped)) return;
    if (FUELNPC_WEAPON_ENABLED && FUELNPC_WEAPON_ID > 0)
    {
        GIVE_ACTOR_WEAPON(s_ped, FUELNPC_WEAPON_ID, 200);
        SET_CURRENT_ACTOR_WEAPON(s_ped, FUELNPC_WEAPON_ID);
    }
    else
    {
        SET_CURRENT_ACTOR_WEAPON(s_ped, 0);
    }
}

void FuelAttendant::Remove()
{
    if (s_ped > 0 && ACTOR_DEFINED(s_ped))
    {
        FREEZE_CHAR_POSITION(s_ped, false);
        DESTROY_ACTOR(s_ped);
    }
    ArmRestore(s_pedPtr);
    s_ped = 0;
    s_pedPtr = nullptr;
    s_pedVehicle = 0;
}

void FuelAttendant::Reposition()
{
    s_dirtyPos = true;
}
void FuelAttendant::ReapplyLoadout()
{
    s_dirtyGear = true;
}

void FuelAttendant::SetPreview(bool on)
{
    s_preview = on;
    if (!on) Remove();
}
bool FuelAttendant::IsPreview()
{
    return s_preview;
}

void FuelAttendant::Tick(int vehicleRef, bool active)
{
    const bool want = (active && FUELNPC_ENABLED) || s_preview; // "Mostrar NPC" ignora estar abastecendo
    if (!want || vehicleRef <= 0 || !CAR_DEFINED(vehicleRef))
    {
        if (s_ped) Remove();
        return;
    }
    const int model = GET_CAR_MODEL(vehicleRef);
    if (IsAircraftOrTruckModel(model))
    {
        if (s_ped) Remove();
        return;
    }

    if (s_ped > 0 && (!ACTOR_DEFINED(s_ped) || s_pedVehicle != vehicleRef)) Remove();

    if (s_ped <= 0)
    {
        CVector cap;
        if (!ReadPetrolCap(model, cap)) return; // sem petrolcap: nao gera (e sem crash)
        if (FUELNPC_MODEL < 0 || FUELNPC_MODEL > 311) FUELNPC_MODEL = 7;
        CVector pos = GetCarPosition(vehicleRef);
        int ped = CREATE_ACTOR_PEDTYPE(PedType::CivMale, FUELNPC_MODEL, pos.x, pos.y, pos.z + 3.0f);
        if (ped <= 0 || !ACTOR_DEFINED(ped)) return;
        s_ped = ped;
        s_pedVehicle = vehicleRef;
        s_pedPtr = menuSZK ? menuSZK->GetCPedFromRef(ped) : nullptr;
        SET_CHAR_PROOFS(s_ped, true, true, true, true, true);
        EnsureArmHook();
        if (s_pedPtr && !CalibratePed(s_pedPtr, GetPedPosition(s_ped))) s_pedPtr = nullptr; // sem calibracao: braco parado
        s_dirtyPos = true;
        s_dirtyGear = true;
        ApplyPosition(vehicleRef);
        ApplyGear();
        s_dirtyPos = s_dirtyGear = false;
        return;
    }

    if (s_dirtyPos)
    {
        s_dirtyPos = false;
        ApplyPosition(vehicleRef);
    }
    if (s_dirtyGear)
    {
        s_dirtyGear = false;
        ApplyGear();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// INI
// ---------------------------------------------------------------------------------------------------------------------
void FuelAttendant::LoadSettings(const IniReaderWriter& ini)
{
    const char* S = "settings_extras";
    FUELNPC_ENABLED = ini.GetBool(S, "abastecer_npc_ativo", false) ? 1 : 0;
    FUELNPC_MODEL = ini.GetInt(S, "abastecer_npc_modelo", FUELNPC_MODEL);
    FUELNPC_X_CM = ini.GetInt(S, "abastecer_npc_x_cm", FUELNPC_X_CM);
    FUELNPC_Y_CM = ini.GetInt(S, "abastecer_npc_y_cm", FUELNPC_Y_CM);
    FUELNPC_Z_CM = ini.GetInt(S, "abastecer_npc_z_cm", FUELNPC_Z_CM);
    FUELNPC_ROT_DEG = ini.GetInt(S, "abastecer_npc_rotacao", FUELNPC_ROT_DEG);
    FUELNPC_HAND_OUT = ini.GetBool(S, "abastecer_npc_mao_esticada", true) ? 1 : 0;
    FUELNPC_ARM_LIFT = std::max(0, std::min(100, ini.GetInt(S, "abastecer_npc_braco_altura", FUELNPC_ARM_LIFT)));
    FUELNPC_ARM_SIDE = ini.GetInt(S, "abastecer_npc_braco", 0) == 1 ? 1 : 0;
    FUELNPC_GROUND = ini.GetBool(S, "abastecer_npc_solo", false) ? 1 : 0;
    FUELNPC_STEP_IDX = std::max(0, std::min(5, ini.GetInt(S, "abastecer_npc_passo", 0)));
    FUELNPC_WEAPON_ENABLED = ini.GetBool(S, "abastecer_npc_arma_ativa", false) ? 1 : 0;
    FUELNPC_WEAPON_ID = ini.GetInt(S, "abastecer_npc_arma_id", FUELNPC_WEAPON_ID);
}

void FuelAttendant::SaveSettings(IniReaderWriter& ini)
{
    const char* S = "settings_extras";
    ini.SetBool(S, "abastecer_npc_ativo", FUELNPC_ENABLED != 0);
    ini.SetInt(S, "abastecer_npc_modelo", FUELNPC_MODEL);
    ini.SetInt(S, "abastecer_npc_x_cm", FUELNPC_X_CM);
    ini.SetInt(S, "abastecer_npc_y_cm", FUELNPC_Y_CM);
    ini.SetInt(S, "abastecer_npc_z_cm", FUELNPC_Z_CM);
    ini.SetInt(S, "abastecer_npc_rotacao", FUELNPC_ROT_DEG);
    ini.SetBool(S, "abastecer_npc_mao_esticada", FUELNPC_HAND_OUT != 0);
    ini.SetInt(S, "abastecer_npc_braco_altura", FUELNPC_ARM_LIFT);
    ini.SetInt(S, "abastecer_npc_braco", FUELNPC_ARM_SIDE);
    ini.SetBool(S, "abastecer_npc_solo", FUELNPC_GROUND != 0);
    ini.SetInt(S, "abastecer_npc_passo", FUELNPC_STEP_IDX);
    ini.SetBool(S, "abastecer_npc_arma_ativa", FUELNPC_WEAPON_ENABLED != 0);
    ini.SetInt(S, "abastecer_npc_arma_id", FUELNPC_WEAPON_ID);
}

// ---------------------------------------------------------------------------------------------------------------------
// Menus
// ---------------------------------------------------------------------------------------------------------------------
void FuelAttendant::OpenConfigMenu(void (*onBack)())
{
    if (!menuSZK) return;
    static const int kSteps[6] = { 1, 5, 10, 20, 50, 100 };
    static int x, y, z, rot, lift, wid, lx, ly, lz, lrot, llift, lwid;
    x = FUELNPC_X_CM;
    y = FUELNPC_Y_CM;
    z = FUELNPC_Z_CM;
    rot = FUELNPC_ROT_DEG;
    lift = FUELNPC_ARM_LIFT;
    wid = FUELNPC_WEAPON_ID;
    lx = x;
    ly = y;
    lz = z;
    lrot = rot;
    llift = lift;
    lwid = wid;

    auto w = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 720, GetTranslatedText("t_fuelnpc_config"));
    auto save = []() { modData->SaveSettings(); };
    // o passo escolhido vale para TODOS os ajustes numericos abaixo (a seta anda de 1 em 1; aqui vira o passo)
    auto stepApply = [](int* value, int* last, int mn, int mx)
    {
        const int step = kSteps[FUELNPC_STEP_IDX];
        const int cur = *value;
        if (cur == *last + 1)
            *value = *last + step;
        else if (cur == *last - 1)
            *value = *last - step;
        if (*value < mn) *value = mn;
        if (*value > mx) *value = mx;
        *last = *value;
    };

    { // passo
        auto o = w->AddOptions(GetTranslatedText("t_fuelnpc_step"));
        for (int i = 0; i < 6; i++) o->AddOption(std::to_string(kSteps[i]), i);
        o->SetOptionIndex(FUELNPC_STEP_IDX);
        o->onOptionChange->Add(
            [o, save]()
            {
                FUELNPC_STEP_IDX = o->GetCurrentOptionValue();
                save();
            });
    }
    { // mostrar NPC (nunca salvo)
        auto o = w->AddOptions(GetTranslatedText("t_fuelnpc_show"));
        o->AddOption(GetTranslatedText("t_off"), 0);
        o->AddOption(GetTranslatedText("t_on"), 1);
        o->SetOptionIndex(s_preview ? 1 : 0);
        o->onOptionChange->Add([o]() { SetPreview(o->GetCurrentOptionValue() == 1); });
    }
    { // NPC abastecer ON/OFF
        auto o = w->AddOptions(GetTranslatedText("t_fuelnpc_on"));
        o->AddOption(GetTranslatedText("t_off"), 0);
        o->AddOption(GetTranslatedText("t_on"), 1);
        o->SetOptionIndex(FUELNPC_ENABLED ? 1 : 0);
        o->onOptionChange->Add(
            [o, save]()
            {
                FUELNPC_ENABLED = o->GetCurrentOptionValue();
                if (!FUELNPC_ENABLED && !s_preview) Remove();
                save();
            });
    }

    auto ix = w->AddIntRange(GetTranslatedText("t_fuelnpc_x"), &x, -1000, 1000);
    ix->addBy = 1;
    ix->onOptionChange->Add(
        [stepApply, save]()
        {
            stepApply(&x, &lx, -1000, 1000);
            FUELNPC_X_CM = x;
            Reposition();
            save();
        });
    auto iy = w->AddIntRange(GetTranslatedText("t_fuelnpc_y"), &y, -1000, 1000);
    iy->addBy = 1;
    iy->onOptionChange->Add(
        [stepApply, save]()
        {
            stepApply(&y, &ly, -1000, 1000);
            FUELNPC_Y_CM = y;
            Reposition();
            save();
        });
    { // V235: leitura de solo (altura do chao em vez do Z do petrolcap). Padrao OFF
        auto o = w->AddOptions(GetTranslatedText("t_fuelnpc_ground"));
        o->AddOption(GetTranslatedText("t_off"), 0);
        o->AddOption(GetTranslatedText("t_on"), 1);
        o->SetOptionIndex(FUELNPC_GROUND ? 1 : 0);
        o->onOptionChange->Add(
            [o, save]()
            {
                FUELNPC_GROUND = o->GetCurrentOptionValue();
                Reposition();
                save();
            });
    }
    auto iz = w->AddIntRange(GetTranslatedText("t_fuelnpc_z"), &z, -1000, 1000);
    iz->addBy = 1;
    iz->onOptionChange->Add(
        [stepApply, save]()
        {
            stepApply(&z, &lz, -1000, 1000);
            FUELNPC_Z_CM = z;
            Reposition();
            save();
        });
    auto ir = w->AddIntRange(GetTranslatedText("t_fuelnpc_rot"), &rot, -180, 180);
    ir->addBy = 1;
    ir->onOptionChange->Add(
        [stepApply, save]()
        {
            stepApply(&rot, &lrot, -180, 180);
            FUELNPC_ROT_DEG = rot;
            Reposition();
            save();
        });

    { // braco para frente (sem animacao)
        auto o = w->AddOptions(GetTranslatedText("t_fuelnpc_arm"));
        o->AddOption(GetTranslatedText("t_off"), 0);
        o->AddOption(GetTranslatedText("t_on"), 1);
        o->SetOptionIndex(FUELNPC_HAND_OUT ? 1 : 0);
        o->onOptionChange->Add(
            [o, save]()
            {
                FUELNPC_HAND_OUT = o->GetCurrentOptionValue();
                save();
            });
    }
    auto il = w->AddIntRange(GetTranslatedText("t_fuelnpc_arm_lift"), &lift, 0, 100);
    il->addBy = 1;
    il->onOptionChange->Add(
        [stepApply, save]()
        {
            stepApply(&lift, &llift, 0, 100);
            FUELNPC_ARM_LIFT = lift;
            save();
        });

    { // arma
        auto o = w->AddOptions(GetTranslatedText("t_fuelnpc_weapon_on"));
        o->AddOption(GetTranslatedText("t_off"), 0);
        o->AddOption(GetTranslatedText("t_on"), 1);
        o->SetOptionIndex(FUELNPC_WEAPON_ENABLED ? 1 : 0);
        o->onOptionChange->Add(
            [o, save]()
            {
                FUELNPC_WEAPON_ENABLED = o->GetCurrentOptionValue();
                ReapplyLoadout();
                save();
            });
    }
    auto iwid = w->AddIntRange(GetTranslatedText("t_fuelnpc_weapon_id"), &wid, 1, 46);
    iwid->addBy = 1;
    iwid->onOptionChange->Add(
        [stepApply, save]()
        {
            stepApply(&wid, &lwid, 1, 46);
            FUELNPC_WEAPON_ID = wid;
            ReapplyLoadout();
            save();
        });

    auto back = w->AddButton(GetTranslatedText("t_back_2"));
    back->onClick->Add(
        [w, onBack]()
        {
            SetPreview(false);
            w->Close();
            if (onBack) onBack();
        }); // ao sair, o "Mostrar NPC" desliga
}

static void BackToFuelTestMenu()
{
    FuelAttendant::OpenFuelTestMenu();
}

void FuelAttendant::OpenFuelTestMenu()
{
    if (!menuSZK) return;
    auto w = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 600, GetTranslatedText("t_refuel"));

    auto b1 = w->AddButton(GetTranslatedText("t_refuel"));
    b1->onClick->Add([]() { GasolineSystem::ForceRefuelFromTest(); });

    auto b2 = w->AddButton(GetTranslatedText("t_fuelnpc_config"));
    b2->onClick->Add(
        [w]()
        {
            w->Close();
            OpenConfigMenu(&BackToFuelTestMenu);
        });

    auto back = w->AddButton(GetTranslatedText("t_back_2"));
    back->onClick->Add([w]() { w->Close(); });
}
