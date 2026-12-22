#include "DualPatrol.h"
#include "Partners.h"   // V230: OpenListPicker (lista clicavel)
#include "Skins.h"
#include "IMultiRemap.h"
extern IMultiRemap* multiRemap;
#include "OptionsWindow.h"

#include "BottomMessage.h"
#include "CleoFunctions.h"
#include "ModelLoader.h"
#include "Vehicles.h"
#include "Peds.h"
#include "PoliceVehicles.h"
#include "ModData.h"
#include "IniReaderWriter.hpp"
#include "BackupUnits.h"
#include "simpleGta.h"
#include "FileCache.h"
#include <atomic>

#include <filesystem>
#include <fstream>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

std::vector<Vehicle*> DualPatrol::escortVehicles;
int DualPatrol::selectedVehicleIndex = 0;
int DualPatrol::selectedHeliIndex = 0;
float DualPatrol::followDistance = 10.0f;
bool DualPatrol::showBlips = true;
bool DualPatrol::followOnFoot = false;
bool DualPatrol::unitsPaused = false;
int DualPatrol::selectedOccupants = 2;
int DualPatrol::selectedSkinIndex = 0;
int DualPatrol::selectedRemapIndex = 0;
int DualPatrol::selectedHeliRemapIndex = 0;

int DualPatrol::selectedHeliMode = 0;
int DualPatrol::selectedHeliHeight = 100;
int DualPatrol::selectedHeliRadius = 100;
int DualPatrol::selectedHeliSpeed = 100;
int DualPatrol::selectedHeliAngle = 0;
int DualPatrol::selectedHeliDirection = 0;
bool DualPatrol::autoHeliEnabled = false;
bool DualPatrol::autoPosition = true;

static int s_playerCarRef = -1; // viatura do jogador, mesmo quando ele esta a pe
void DualPatrol::SetPlayerCar(int carRef) { s_playerCarRef = carRef; }

static int GetPlayerCarAnchor()
{
    int actor = GetPlayerActor();
    if (IS_CHAR_IN_ANY_CAR(actor)) return ACTOR_USED_CAR(actor);
    if (s_playerCarRef > 0 && CAR_DEFINED(s_playerCarRef)) return s_playerCarRef;
    return -1;
}
static int g_pendingGroundSpawns = 0;
int DualPatrol::autoHeliOrbitSeconds = 10;

// Estado por handle do heli (orbit / follow)
struct HeliOrbitState {
    int mode = 0; // 0 follow, 1 orbit, 2 orbit lock
    float orbitAngle = 0.0f;
    float heightScale = 1.0f;
    float radiusScale = 1.0f;
    float speedScale = 1.0f;
    float bankDeg = 0.0f;
    bool clockwise = false;
    bool fixedCenter = false;
    CVector orbitCenter = CVector(0, 0, 0);
    bool variableRadius = false;
    bool variableHeight = false;
    float varRadius = 115.0f;
    float varHeight = 100.0f;
    float varRadiusDir = 1.0f;
    float varHeightDir = 1.0f;
    bool followInit = false;
    // Anti-travamento do heli
    bool manual = false;          // movimento manual (PUT_CAR_AT) quando a AI do jogo nao move o heli
    CVector lastPos = CVector(0, 0, 0);
    CVector manualPos = CVector(0, 0, 0);
    bool manualInit = false;
    int stuckSeconds = 0;
    int stuckStage = 0;
    bool isCalloutEagle = false; // aguia criada por SpawnOrbitLockHeliAt (ocorrencia): nao congela com 'parar parceiros' e sempre vai embora
    // Parar parceiros + FOLLOW: congela o ALVO (pos do jogador), nao o heli
    bool followHoldActive = false;
    bool followHoldInit = false;
    CVector followHoldPos = CVector(0, 0, 0);
    // Variavel (menu escala): sobe/desce 10 a cada 5s entre min/max
    bool variableSpeed = false;
    float varSpeed = 100.0f;
    float varSpeedMin = 10.0f;
    float varSpeedMax = 50.0f;
    float varSpeedDir = 1.0f;
    float varSpeedTimer = 0.0f;

    float varRadiusMin = 10.0f;
    float varRadiusMax = 50.0f;
    float varRadiusTimer = 0.0f;

    float varHeightMin = 10.0f;
    float varHeightMax = 50.0f;
    float varHeightTimer = 0.0f;
};

static std::map<int, HeliOrbitState> g_heliStates;

// Helicoptero de apoio/ocorrencia (Aguia, favela, orbit...) ou qualquer modelo de helicoptero.
// Usado para NUNCA sincronizar sirene/luzes (integracao Giroflex/LightsFuncs) com helicopteros:
// essa integracao e so para VIATURAS do DualPatrol.
static bool IsEscortHeliUnit(Vehicle* v)
{
    if (!v) return false;
    if (g_heliStates.find(v->ref) != g_heliStates.end()) return true;
    const int m = v->GetModelId();
    if (IsModelAPoliceHelicopter(m)) return true;
    // helicopteros do GTA SA: Leviathan, Hunter, Seasparrow, Sparrow, Maverick, News Maverick, Police Maverick, Cargobob
    return m == 417 || m == 425 || m == 447 || m == 469 || m == 487 || m == 488 || m == 497 || m == 548 || m == 563;
}
static std::map<int, bool> g_escortOnFoot; // viatura -> ocupantes a pe
static std::map<int, bool> g_escortStandingStill; // ja mandou ficar parado

// Estado do auto heli pos-ocorrencia
struct AutoHeliState {
    int carRef = -1;
    int phase = 0; // 0=idle, 1=orbiting, 2=leaving
    float timer = 0.0f;
    float leaveRadiusBoost = 0.0f;
    float leaveHeightBoost = 0.0f;
};
static AutoHeliState g_autoHeli;

// Codigos variavel: 1001=10-50, 1002=50-100, 1003=100-160, 1004=10-150
static void ApplyVariableMode(int code, float& vmin, float& vmax, float& val)
{
    if (code == 1001) { vmin = 10.0f; vmax = 50.0f; val = 10.0f; }
    else if (code == 1002) { vmin = 50.0f; vmax = 100.0f; val = 50.0f; }
    else if (code == 1003) { vmin = 100.0f; vmax = 160.0f; val = 100.0f; }
    else if (code == 1004) { vmin = 10.0f; vmax = 150.0f; val = 10.0f; }
    else { vmin = 10.0f; vmax = 50.0f; val = 10.0f; }
}

static bool IsVariableCode(int code)
{
    return code == 1001 || code == 1002 || code == 1003 || code == 1004 || code == 999;
}




static std::string GetDualPatrolFolder()
{
    return modData->GetFile("data/dual_patrol");
}

struct DualApoioVehicle {
    std::string name;
    int vehicleModelId = 0;
    int skinModelId = 280;
    int occupants = 2;
    bool isHelicopter = false;
};

static std::vector<DualApoioVehicle> LoadApoioVehiclesFromIni(const std::string& fileName, bool isHeli)
{
    std::vector<DualApoioVehicle> list;
    std::string path = GetDualPatrolFolder() + "/" + fileName;

    if (!std::filesystem::exists(path))
        return list;

    std::ifstream in(path);
    if (!in.is_open()) return list;

    DualApoioVehicle cur;
    bool inSection = false;
    bool isPedSection = false; // evita usar ped_id como vehicle_id
    std::string line;
    auto flush = [&]() {
        // Para [PED] usamos apenas skinModelId; para [VEICULO]/[HELI] usamos vehicleModelId
        int id = isPedSection ? cur.skinModelId : (cur.vehicleModelId > 0 ? cur.vehicleModelId : cur.skinModelId);
        if (inSection && id > 0)
        {
            if (cur.name.empty()) cur.name = "Item " + std::to_string(id);
            if (!isPedSection)
            {
                // só preenche defaults em seções de veículo
                if (cur.skinModelId <= 0 && cur.vehicleModelId > 0) cur.skinModelId = 280;
                if (cur.vehicleModelId <= 0 && cur.skinModelId > 0) cur.vehicleModelId = cur.skinModelId;
            }
            else
            {
                // seção PED: nunca promove ped_id para vehicleModelId
                cur.vehicleModelId = 0;
                if (cur.skinModelId <= 0) cur.skinModelId = id;
            }
            cur.isHelicopter = isHeli;
            list.push_back(cur);
        }
        cur = DualApoioVehicle();
        inSection = false;
        isPedSection = false;
    };

    while (std::getline(in, line))
    {
        while (!line.empty() && (line.back()=='\r' || line.back()==' ' || line.back()=='\t')) line.pop_back();
        size_t a=0; while(a<line.size() && (line[a]==' '||line[a]=='\t')) a++;
        line = line.substr(a);
        if (line.empty() || line[0]=='#' || line[0]==';') continue;

        if (line.front()=='[' && line.back()==']')
        {
            flush();
            std::string sec = line.substr(1, line.size()-2);
            for (char& ch : sec) if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
            if (sec == "VEICULO" || sec == "HELI" || sec == "PED")
            {
                inSection = true;
                isPedSection = (sec == "PED");
            }
            continue;
        }
        if (!inSection) continue;

        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq+1);
        while (!key.empty() && (key.back()==' '||key.back()=='\t')) key.pop_back();
        while (!val.empty() && (val.front()==' '||val.front()=='\t'||val.front()=='"')) val.erase(val.begin());
        while (!val.empty() && (val.back()==' '||val.back()=='\t'||val.back()=='"')) val.pop_back();

        if (key == "name") cur.name = val;
        else if (key == "vehicle_id" || key == "model_id") {
            try { cur.vehicleModelId = std::stoi(val); } catch(...) {}
        }
        else if (key == "skin_id" || key == "ped_id") {
            try { cur.skinModelId = std::stoi(val); } catch(...) {}
        }
        else if (key == "occupants") {
            try { cur.occupants = std::stoi(val); } catch(...) {}
        }
    }
    flush();

    // viaturas e helicopteros sempre em ordem crescente de ID (peds mantem a ordem do ini)
    if (fileName != "backup_peds.ini")
        std::stable_sort(list.begin(), list.end(), [](const DualApoioVehicle& a, const DualApoioVehicle& b) {
            return a.vehicleModelId < b.vehicleModelId;
        });
    return list;
}

std::vector<std::pair<int, std::string>> DualPatrol::ListBackupVehicles(bool helicopters)
{
    std::vector<std::pair<int, std::string>> list;
    for (const auto& v : LoadApoioVehiclesFromIni(helicopters ? "backup_helicopters.ini" : "backup_vehicles.ini", helicopters))
        if (v.vehicleModelId > 0) list.push_back({ v.vehicleModelId, v.name });
    return list;
}

static void EnsureFolder()
{
    ModData::CreateFolder(modData->GetFile("data"));
    ModData::CreateFolder(GetDualPatrolFolder());

    // Gera backup_peds.ini padrão se não existir (fardas para comboio e parceiros)
    std::string apoioP = GetDualPatrolFolder() + "/backup_peds.ini";
    if (!std::filesystem::exists(apoioP))
    {
        std::ofstream out(apoioP);
        if (out.is_open())
        {
            out << "; Skins/policiais de apoio - adicione quantos [PED] quiser\n";
            out << "; name = nome exibido no menu\n";
            out << "; ped_id = ID do modelo do ped\n\n";
            out << "[PED]\nname = LS Officer\nped_id = 280\n\n";
            out << "[PED]\nname = SF Officer\nped_id = 281\n\n";
            out << "[PED]\nname = LV Officer\nped_id = 282\n\n";
            out << "[PED]\nname = County Sheriff\nped_id = 283\n\n";
            out << "[PED]\nname = Motorbike Cop\nped_id = 284\n\n";
            out << "[PED]\nname = SWAT\nped_id = 285\n\n";
            out << "[PED]\nname = FBI\nped_id = 286\n\n";
            out << "[PED]\nname = Army\nped_id = 287\n";
            out.close();
        }
    }

    // Gera backup_vehicles.ini padrão se não existir — SOMENTE veículos padrão do jogo (sem ID 19000+)
    std::string apoioV = GetDualPatrolFolder() + "/backup_vehicles.ini";
    if (!std::filesystem::exists(apoioV))
    {
        std::ofstream out(apoioV);
        if (out.is_open())
        {
            out << "; Veiculos de apoio (comboio) - adicione quantos [VEICULO] quiser\n";
            out << "; name = nome no menu\n";
            out << "; vehicle_id = ID do modelo do veiculo (padrao do jogo)\n";
            out << "; skin_id = ID da farda do policial\n";
            out << "; occupants = quantidade de ocupantes (1-4)\n";
            out << "; NAO use IDs altos (19000+) aqui a menos que voce tenha o modelo instalado.\n\n";
            out << "[VEICULO]\nname = \"Police LS\"\nvehicle_id = 596\nskin_id = 280\noccupants = 2\n\n";
            out << "[VEICULO]\nname = \"Police SF\"\nvehicle_id = 597\nskin_id = 281\noccupants = 2\n\n";
            out << "[VEICULO]\nname = \"Police LV\"\nvehicle_id = 598\nskin_id = 282\noccupants = 2\n";
            out.close();
        }
    }
}

// Orientacao do Heli Orbit (igual ao mod antigo que funcionava):
// - nariz (forward) tangencial a orbita
// - porta esquerda virada para o CENTRO
// - roll (bank) inclina a porta interna para o chao (0..60 do menu)
// IMPORTANTE: PUT_CAR_AT primeiro, matriz DEPOIS.
// NUNCA chamar SET_CAR_Z_ANGLE depois — ele zera pitch/roll e mata a inclinacao.
static void SetHeliWorldTransform(Vehicle* vehicle, float x, float y, float z,
                                  float orbitAngleRad, float bankDeg, bool clockwise)
{
    if (!vehicle) return;
    if (vehicle->ref <= 0 || !CAR_DEFINED(vehicle->ref)) return;
    // Ponteiro pode ficar velho (pool reaproveitada) -> sempre renova antes de escrever na matriz
    {
        void* fresh = GetVehicleFromRef(vehicle->ref);
        if (fresh) vehicle->ptr = fresh;
    }
    if (!vehicle->ptr) return;

    CVehicle* pVeh = (CVehicle*)vehicle->ptr;

    // 1) Posicao primeiro (PUT_CAR_AT pode resetar orientacao)
    FREEZE_CAR_POSITION(vehicle->ref, true);
    PUT_CAR_AT(vehicle->ref, x, y, z);

    // 2) Orientacao na matriz DEPOIS (igual ApplyHeliOrbitOrientation do mod antigo)
    CMatrix* mat = SZK_GetMatrix(pVeh);
    if (!mat) return;

    float c = cosf(orbitAngleRad);
    float s = sinf(orbitAngleRad);

    float fx, fy, fz;
    float rx, ry, rz;
    if (!clockwise)
    {
        // Anti-horario: tangente (-sin, cos), direita = radial FORA
        // porta esquerda para o centro
        fx = -s; fy =  c; fz = 0.0f;
        rx =  c; ry =  s; rz = 0.0f;
    }
    else
    {
        // Horario: tangente oposta. right=(-c,-s) evita ficar de ponta-cabeca
        fx =  s; fy = -c; fz = 0.0f;
        rx = -c; ry = -s; rz = 0.0f;
    }

    float ux = 0.0f, uy = 0.0f, uz = 1.0f;

    // Bank: porta interna desce (para o centro/chao).
    // No horario o lado interno troca com o flip do right, entao inverte o sinal.
    float bank = clockwise ? -bankDeg : bankDeg;
    if (bank != 0.0f)
    {
        float b = bank * (float)M_PI / 180.0f;
        float cb = cosf(b);
        float sb = sinf(b);

        float nrx = rx * cb + ux * sb;
        float nry = ry * cb + uy * sb;
        float nrz = rz * cb + uz * sb;

        float nux = ux * cb - rx * sb;
        float nuy = uy * cb - ry * sb;
        float nuz = uz * cb - rz * sb;

        rx = nrx; ry = nry; rz = nrz;
        ux = nux; uy = nuy; uz = nuz;
    }

    mat->right.x = rx;  mat->right.y = ry;  mat->right.z = rz;
    mat->up.x = fx;     mat->up.y = fy;     mat->up.z = fz;   // nariz
    mat->at.x = ux;     mat->at.y = uy;     mat->at.z = uz;   // cima

    // Atualiza posicao na matriz tambem (sem mexer em heading via opcode)
    mat->pos.x = x; mat->pos.y = y; mat->pos.z = z;

    CSimpleTransform* place = SZK_GetPlacement(pVeh);
    if (place)
    {
        SZK_PLACE_POS(place).x = x;
        SZK_PLACE_POS(place).y = y;
        SZK_PLACE_POS(place).z = z;
        // NAO setar place->heading — a orientacao completa ja esta na CMatrix.
    }
}

void DualPatrol::LoadSettings()
{
    EnsureFolder();

    std::string path = GetDualPatrolFolder() + "/settings.ini";
    bool loadedLocal = false;

    if (std::filesystem::exists(path))
    {
        IniReaderWriter ini;
        if (ini.LoadFromFile(path))
        {
            loadedLocal = true;
            selectedVehicleIndex = ini.GetInt("comboio", "vehicle_index", selectedVehicleIndex);
            selectedHeliIndex = ini.GetInt("heli", "heli_index", selectedHeliIndex);
            followDistance = (float)ini.GetDouble("comboio", "follow_distance", followDistance);
            showBlips = ini.GetBool("comboio", "show_blips", showBlips);
            followOnFoot = ini.GetBool("comboio", "follow_on_foot", followOnFoot);
            autoPosition = ini.GetBool("comboio", "auto_position", autoPosition);
            selectedOccupants = ini.GetInt("comboio", "occupants", selectedOccupants);
            selectedSkinIndex = ini.GetInt("comboio", "skin_index", selectedSkinIndex);
            selectedHeliMode = ini.GetInt("heli", "mode", selectedHeliMode);
            selectedHeliHeight = ini.GetInt("heli", "height", selectedHeliHeight);
            selectedHeliRadius = ini.GetInt("heli", "radius", selectedHeliRadius);
            selectedHeliSpeed = ini.GetInt("heli", "speed", selectedHeliSpeed);
            selectedHeliAngle = ini.GetInt("heli", "angle", selectedHeliAngle);
            selectedHeliDirection = ini.GetInt("heli", "direction", selectedHeliDirection);
            autoHeliEnabled = ini.GetBool("heli", "auto_heli", autoHeliEnabled);
            autoHeliOrbitSeconds = ini.GetInt("heli", "auto_heli_orbit_seconds", autoHeliOrbitSeconds);
        }
    }

    // Migracao unica: se so existia no settings.ini principal, le e salva no dualpatrol/
    if (!loadedLocal)
    {
        std::string mainPath = modData->GetFile("settings.ini");
        if (std::filesystem::exists(mainPath))
        {
            IniReaderWriter mainIni;
            if (mainIni.LoadFromFile(mainPath))
            {
                followDistance = (float)mainIni.GetDouble("dualpatrol", "follow_distance", followDistance);
                showBlips = mainIni.GetBool("dualpatrol", "show_blips", showBlips);
                selectedVehicleIndex = mainIni.GetInt("dualpatrol", "vehicle_index", selectedVehicleIndex);
                selectedHeliIndex = mainIni.GetInt("dualpatrol", "heli_index", selectedHeliIndex);
                selectedHeliMode = mainIni.GetInt("dualpatrol", "heli_mode", selectedHeliMode);
                selectedHeliHeight = mainIni.GetInt("dualpatrol", "heli_height", selectedHeliHeight);
                selectedHeliRadius = mainIni.GetInt("dualpatrol", "heli_radius", selectedHeliRadius);
                selectedHeliSpeed = mainIni.GetInt("dualpatrol", "heli_speed", selectedHeliSpeed);
                selectedHeliAngle = mainIni.GetInt("dualpatrol", "heli_angle", selectedHeliAngle);
                selectedHeliDirection = mainIni.GetInt("dualpatrol", "heli_direction", selectedHeliDirection);
            }
        }
    }

    if (selectedOccupants < 1) selectedOccupants = 1;
    if (selectedOccupants > 4) selectedOccupants = 4;
    if (selectedHeliRadius < 10) selectedHeliRadius = 10;
    // 1001/1002/1003 = modos de velocidade variavel
    auto isVar = [](int v) { return v == 1001 || v == 1002 || v == 1003 || v == 1004 || v == 999; };
    if (!isVar(selectedHeliSpeed))
    {
        if (selectedHeliSpeed < 10) selectedHeliSpeed = 10;
        if (selectedHeliSpeed > 200) selectedHeliSpeed = 200;
    }
    if (!isVar(selectedHeliHeight) && selectedHeliHeight < 50) selectedHeliHeight = 50;
    if (!isVar(selectedHeliRadius) && selectedHeliRadius < 10) selectedHeliRadius = 10;

    // Sempre garante o settings do dualpatrol atualizado (sem tocar no principal)
    SaveSettings();
}


void DualPatrol::SaveSettings()
{
    EnsureFolder();
    // Apenas data/dual_patrol/settings.ini — NAO grava no settings.ini principal
    std::string path = GetDualPatrolFolder() + "/settings.ini";
    IniReaderWriter ini;

    ini.SetInt("comboio", "vehicle_index", selectedVehicleIndex);
    ini.SetInt("heli", "heli_index", selectedHeliIndex);
    ini.SetDouble("comboio", "follow_distance", followDistance);
    ini.SetBool("comboio", "show_blips", showBlips);
    ini.SetBool("comboio", "follow_on_foot", followOnFoot);
    ini.SetBool("comboio", "auto_position", autoPosition);
    ini.SetInt("comboio", "occupants", selectedOccupants);
    ini.SetInt("comboio", "skin_index", selectedSkinIndex);
    ini.SetInt("heli", "mode", selectedHeliMode);
    ini.SetInt("heli", "height", selectedHeliHeight);
    ini.SetInt("heli", "radius", selectedHeliRadius);
    ini.SetInt("heli", "speed", selectedHeliSpeed);
    ini.SetInt("heli", "angle", selectedHeliAngle);
    ini.SetInt("heli", "direction", selectedHeliDirection);
    ini.SetBool("heli", "auto_heli", autoHeliEnabled);
    ini.SetInt("heli", "auto_heli_orbit_seconds", autoHeliOrbitSeconds);
    ini.SaveToFile(path);
}


void DualPatrol::Initialize()
{
    EnsureFolder();
    ReloadPoliceSkinsFromApoioP();

    EnsureFolder();
    LoadSettings();
}

bool DualPatrol::HasActiveSupportHeli()
{
    // Helicopteros do comboio/apoio (inclui Aguia de ocorrencia / orbit lock)
    for (auto v : escortVehicles)
    {
        if (!v || !Vehicles::IsValid(v) || !CAR_DEFINED(v->ref)) continue;
        if (IsModelAPoliceHelicopter(v->GetModelId()) || g_heliStates.find(v->ref) != g_heliStates.end())
            return true;
    }
    // Helicoptero chamado pelo radio (Aguia = AIHelicopterCop)
    for (auto v : BackupUnits::backupVehicles)
    {
        if (!v || !Vehicles::IsValid(v) || !CAR_DEFINED(v->ref)) continue;
        if (IsModelAPoliceHelicopter(v->GetModelId()))
            return true;
    }
    return false;
}

bool DualPatrol::HasAnyUnit()
{
    return !escortVehicles.empty();
}

void DualPatrol::CheckIfVehiclesAreValid()
{
    for (int i = (int)escortVehicles.size() - 1; i >= 0; i--)
    {
        auto vehicle = escortVehicles[i];
        if (!Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
        {
            if (vehicle)
                g_heliStates.erase(vehicle->ref);
            escortVehicles.erase(escortVehicles.begin() + i);
        }
    }
}

// ---- lista de handles para o LightsFuncs (so leitura barata do outro lado) ----
static constexpr int kSnapMax = 32;
static std::atomic<int> s_snapHandles[kSnapMax];
static std::atomic<int> s_snapCount{0};

void DualPatrol::RefreshHandleSnapshot()
{
    // 250 ms basta: o LightsFuncs valida cada handle no pool do jogo antes de usar.
    static unsigned long long s_lastMs = 0;
    if (!SZKThrottle(s_lastMs, 250ULL)) return;

    // escortVehicles acabou de passar por CheckIfVehiclesAreValid (mesmo Update), entao so le o ref.
    int n = 0;
    for (auto* v : escortVehicles)
    {
        if (n >= kSnapMax) break;
        if (!v || v->ref <= 0) continue;
        if (IsEscortHeliUnit(v)) continue; // helicoptero NAO entra na integracao (sirene/luzes): so viaturas
        s_snapHandles[n++].store(v->ref, std::memory_order_relaxed);
    }
    s_snapCount.store(n, std::memory_order_release);
}

int DualPatrol::GetHandleSnapshot(int* out, int maxCount)
{
    if (!out || maxCount <= 0) return 0;
    int n = s_snapCount.load(std::memory_order_acquire);
    if (n > kSnapMax) n = kSnapMax;
    if (n > maxCount) n = maxCount;
    for (int i = 0; i < n; i++)
        out[i] = s_snapHandles[i].load(std::memory_order_relaxed);
    return n;
}

void DualPatrol::RemoveAll()
{
    for (auto vehicle : escortVehicles)
    {
        if (!Vehicles::IsValid(vehicle)) continue;

        vehicle->HideBlip();
        if (CAR_DEFINED(vehicle->ref)) FREEZE_CAR_POSITION(vehicle->ref, false);
        g_heliStates.erase(vehicle->ref);
        g_escortOnFoot.erase(vehicle->ref);
        g_escortStandingStill.erase(vehicle->ref);

        for (auto owner : vehicle->GetOwners())
        {
            auto ped = Peds::GetPed(owner);
            if (ped) ped->QueueDestroy();
        }
        vehicle->QueueDestroy(false);
    }
    escortVehicles.clear();
    g_heliStates.clear();
    BottomMessage::SetMessage(GetTranslatedText("t_backup_removed"), 2000);
}

void DualPatrol::RemoveVehiclesOnly()
{
    int removed = 0;
    for (int i = (int)escortVehicles.size() - 1; i >= 0; i--)
    {
        auto vehicle = escortVehicles[i];
        if (!Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
        {
            escortVehicles.erase(escortVehicles.begin() + i);
            continue;
        }

        bool isHeli = IsModelAPoliceHelicopter(vehicle->GetModelId()) ||
                      (g_heliStates.find(vehicle->ref) != g_heliStates.end());
        if (isHeli) continue;

        vehicle->HideBlip();
        FREEZE_CAR_POSITION(vehicle->ref, false);
        g_escortOnFoot.erase(vehicle->ref);
        g_escortStandingStill.erase(vehicle->ref);

        for (auto owner : vehicle->GetOwners())
        {
            auto ped = Peds::GetPed(owner);
            if (ped) ped->QueueDestroy();
        }
        vehicle->QueueDestroy(false);
        escortVehicles.erase(escortVehicles.begin() + i);
        removed++;
    }

    if (removed > 0)
        BottomMessage::SetMessage(GetTranslatedText("t_police_cars_removed"), 2000);
    else
        BottomMessage::SetMessage(GetTranslatedText("t_no_active_police_car"), 2000);
}

void DualPatrol::RemoveHelisOnly()
{
    int removed = 0;
    for (int i = (int)escortVehicles.size() - 1; i >= 0; i--)
    {
        auto vehicle = escortVehicles[i];
        if (!Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
        {
            escortVehicles.erase(escortVehicles.begin() + i);
            continue;
        }

        bool isHeli = IsModelAPoliceHelicopter(vehicle->GetModelId()) ||
                      (g_heliStates.find(vehicle->ref) != g_heliStates.end());
        if (!isHeli) continue;

        vehicle->HideBlip();
        FREEZE_CAR_POSITION(vehicle->ref, false);
        g_heliStates.erase(vehicle->ref);
        g_escortOnFoot.erase(vehicle->ref);
        g_escortStandingStill.erase(vehicle->ref);

        for (auto owner : vehicle->GetOwners())
        {
            auto ped = Peds::GetPed(owner);
            if (ped) ped->QueueDestroy();
        }
        vehicle->QueueDestroy(false);
        escortVehicles.erase(escortVehicles.begin() + i);
        removed++;
    }

    if (HELI_MESSAGES_ENABLED != 1) return; // V225

    if (removed > 0)
        BottomMessage::SetMessage(GetTranslatedText("t_helicopters_removed"), 2000);
    else
        BottomMessage::SetMessage(GetTranslatedText("t_no_active_helicopter"), 2000);
}

void DualPatrol::SpawnEscortUnit(PoliceVehicleData* unit, bool forceHelicopter)
{
    if (!unit) return;

    fileLog->Log("DualPatrol: SpawnEscortUnit " + unit->name);

    // forceHelicopter = true quando vem do menu de Heli (backup_helicopters.ini).
    // IsModelAPoliceHelicopter só olha data/police_vehicles/helicopters —
    // se o model_id do backup_helicopters.ini não estiver cadastrado lá, o heli nascia no chão.
    bool isHelicopter = forceHelicopter || IsModelAPoliceHelicopter(unit->vehicleModelId);

    // viaturas nascem atras da viatura do jogador (atras do jogador so se ele nao tiver viatura)
    const int anchorCar = isHelicopter ? -1 : GetPlayerCarAnchor();
    auto closePosition = anchorCar > 0
        ? GetCarPositionWithOffset(anchorCar, CVector(0, -12.0f, 0))
        : GetPedPositionWithOffset(GetPlayerActor(), CVector(0, isHelicopter ? 40.0f : -12.0f, 0));
    auto spawnPosition = isHelicopter ? closePosition : GET_CLOSEST_CAR_NODE(closePosition.x, closePosition.y, closePosition.z);

    // Posicionamento automatico: posicao calculada na hora real do spawn (dentro do callback)
    bool useAutoPos = (!isHelicopter && autoPosition);
    float autoHeading = 0.0f;
    if (!isHelicopter) g_pendingGroundSpawns++;

    if (isHelicopter)
        spawnPosition.z += 35.0f;

    int vehicleModelId = unit->vehicleModelId;
    int skinModelId = unit->skinModelId;
    if (skinModelId <= 0 || ModelLoader::IsSpecialModel(skinModelId))
        skinModelId = 280; // ped policial padrao seguro
    if (vehicleModelId <= 0)
        vehicleModelId = isHelicopter ? 497 : 596;
    // Proteção: IDs de ped comuns (1-399) quase nunca são veículos válidos → evita crash em CColModel
    if (vehicleModelId > 0 && vehicleModelId < 400 && !isHelicopter)
    {
        fileLog->Error("DualPatrol: vehicleModelId " + std::to_string(vehicleModelId) + " parece ped/objeto, usando fallback");
        vehicleModelId = 596;
    }
    int occupants = unit->occupants;
    std::string unitName = unit->name;

    // Captura config do menu no momento do spawn
    int heliMode = selectedHeliMode;
    int heliHeight = selectedHeliHeight;
    int heliRadius = selectedHeliRadius;
    int heliSpeed = selectedHeliSpeed;
    int heliAngle = selectedHeliAngle;
    int heliDir = selectedHeliDirection;
    bool blips = showBlips;

    // Resolve remap escolhido no menu (0=Padrao, 1=Aleatorio, 2+=nome MultiRemap)
    std::string remapName = "";
    std::string skinRemapName = "";
    int remapIdx = forceHelicopter ? selectedHeliRemapIndex : selectedRemapIndex;
    if (multiRemap)
    {
        if (remapIdx == 1)
            remapName = "random";
        else if (remapIdx >= 2)
        {
            auto remaps = multiRemap->GetModelInfoRemaps(vehicleModelId);
            int ri = remapIdx - 2;
            if (ri >= 0 && ri < (int)remaps.size())
                remapName = remaps[ri];
        }
        // V230: remap da SKIN (farda) dos policiais do comboio: sempre ALEATORIO quando a farda tem remaps (cada policial sorteia o seu);
        // sem remaps na farda (ou sem MultiRemap) nao faz nada e nao da erro.
        auto skinRemaps = multiRemap->GetModelInfoRemaps(skinModelId);
        if (!skinRemaps.empty())
            skinRemapName = "random";
    }

    ModelLoader::AddModelToLoad(vehicleModelId);
    ModelLoader::AddModelToLoad(skinModelId, true); // farda apoioP pode ser 288 etc.
    const bool countedPending = !isHelicopter;
    ModelLoader::LoadAll([vehicleModelId, skinModelId, occupants, spawnPosition, isHelicopter, unitName,
                          heliMode, heliHeight, heliRadius, heliSpeed, heliAngle, heliDir, blips, remapName, skinRemapName,
                          useAutoPos, autoHeading, countedPending]() {
        if (countedPending && g_pendingGroundSpawns > 0) g_pendingGroundSpawns--;
        // Garante que o modelo ainda está carregado (evita CColModel null em customs)
        if (!HAS_MODEL_LOADED(vehicleModelId))
        {
            REQUEST_MODEL(vehicleModelId);
            LOAD_REQUESTED_MODELS();
        }
        if (!HAS_MODEL_LOADED(vehicleModelId))
        {
            fileLog->Error("DualPatrol: modelo " + std::to_string(vehicleModelId) + " nao carregou (CColModel crash evitado)");
            BottomMessage::SetMessage(GetTranslatedText("t_car_model_not_loaded_prefix") +  std::to_string(vehicleModelId), 3000);
            return;
        }

        CVector finalPos = spawnPosition;
        float spawnHeading = autoHeading;
        if (useAutoPos)
        {
            // Nasce atras da ULTIMA viatura de solo do comboio (ou do jogador se nao ha nenhuma),
            // a distancia exata de seguir configurada (followDistance), na posicao ATUAL.
            float gapDist = followDistance < 3.0f ? 3.0f : followDistance;
            int pActor = GetPlayerActor();
            CVector base = GetPlayerPosition();
            float baseHeading = 0.0f;
            bool found = false;
            for (int k = (int)DualPatrol::escortVehicles.size() - 1; k >= 0; k--)
            {
                auto v = DualPatrol::escortVehicles[k];
                if (!Vehicles::IsValid(v) || !CAR_DEFINED(v->ref)) continue;
                if (IsModelAPoliceHelicopter(v->GetModelId()) || g_heliStates.find(v->ref) != g_heliStates.end()) continue;
                base = GetCarPositionWithOffset(v->ref, CVector(0, 0, 0));
                baseHeading = GET_CAR_Z_ANGLE(v->ref);
                found = true;
                break;
            }
            if (!found)
            {
                int pCar = GetPlayerCarAnchor();
                if (pCar > 0)
                {
                    base = GetCarPositionWithOffset(pCar, CVector(0, 0, 0));
                    baseHeading = GET_CAR_Z_ANGLE(pCar);
                }
                else
                    baseHeading = GET_CHAR_HEADING(pActor);
            }
            // Offset para tras ao longo da direcao (heading GTA: frente = (-sin, cos))
            float rad = baseHeading * 3.14159265f / 180.0f;
            finalPos.x = base.x + sinf(rad) * gapDist;
            finalPos.y = base.y - cosf(rad) * gapDist;
            finalPos.z = base.z;
            auto node = GET_CLOSEST_CAR_NODE(finalPos.x, finalPos.y, finalPos.z);
            float dxn = node.x - finalPos.x, dyn = node.y - finalPos.y;
            if (sqrtf(dxn * dxn + dyn * dyn) < 10.0f) finalPos.z = node.z;
            spawnHeading = baseHeading;
        }

        auto carRef = CREATE_CAR_AT(vehicleModelId, finalPos.x, finalPos.y, finalPos.z);
        if (!CAR_DEFINED(carRef))
        {
            fileLog->Error("DualPatrol: CREATE_CAR_AT falhou para model " + std::to_string(vehicleModelId));
            BottomMessage::SetMessage(GetTranslatedText("t_failed_to_create_car_model_prefix") +  std::to_string(vehicleModelId) + ")", 2500);
            return;
        }

        if (useAutoPos) SET_CAR_Z_ANGLE(carRef, spawnHeading);

        // Aplica remap do MultiRemap se escolhido (opcional)
        if (multiRemap && !remapName.empty())
            multiRemap->SetVehicleRemap(carRef, remapName);

        auto car = Vehicles::RegisterVehicle(carRef);
        if (!car) car = Vehicles::GetVehicle(carRef); // handle reaproveitado: usa o registro existente
        if (!car) return;

        auto driverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(carRef, PedType::Special, skinModelId);
        Peds::RegisterPed(driverRef);
        CLEAR_ACTOR_TASK(driverRef);
        if (multiRemap && !skinRemapName.empty())
            multiRemap->SetPedRemap(driverRef, skinRemapName);

        int numOfPassengers = occupants - 1;
        if (numOfPassengers > 0)
        {
            for (int i = 0; i < numOfPassengers; i++)
            {
                auto passengerRef = CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT(carRef, PedType::Special, skinModelId, i);
                Peds::RegisterPed(passengerRef);
                CLEAR_ACTOR_TASK(passengerRef);
                if (multiRemap && !skinRemapName.empty())
                    multiRemap->SetPedRemap(passengerRef, skinRemapName);
            }
        }

        if (isHelicopter)
        {
            SET_HELICOPTER_INSTANT_ROTOR_START(carRef);
            SET_CAR_ENGINE_OPERATION(carRef, true);

            HeliOrbitState st;
            st.mode = heliMode;
            if (st.mode < 0) st.mode = 0;
            if (st.mode > 2) st.mode = 2;

            // Altura
            if (IsVariableCode(heliHeight))
            {
                st.variableHeight = true;
                int code = (heliHeight == 999) ? 1004 : heliHeight;
                ApplyVariableMode(code, st.varHeightMin, st.varHeightMax, st.varHeight);
                st.varHeightDir = 1.0f;
                st.varHeightTimer = 0.0f;
                st.heightScale = st.varHeight / 100.0f;
            }
            else
            {
                st.variableHeight = false;
                st.heightScale = (float)heliHeight / 100.0f;
            }
            // Raio
            if (IsVariableCode(heliRadius))
            {
                st.variableRadius = true;
                int code = (heliRadius == 999) ? 1004 : heliRadius;
                ApplyVariableMode(code, st.varRadiusMin, st.varRadiusMax, st.varRadius);
                st.varRadiusDir = 1.0f;
                st.varRadiusTimer = 0.0f;
                st.radiusScale = st.varRadius / 100.0f;
            }
            else
            {
                st.variableRadius = false;
                st.radiusScale = (float)heliRadius / 100.0f;
            }
            // Velocidade
            if (IsVariableCode(heliSpeed))
            {
                st.variableSpeed = true;
                int code = (heliSpeed == 999) ? 1004 : heliSpeed;
                ApplyVariableMode(code, st.varSpeedMin, st.varSpeedMax, st.varSpeed);
                st.varSpeedDir = 1.0f;
                st.varSpeedTimer = 0.0f;
                st.speedScale = st.varSpeed / 100.0f;
            }
            else
            {
                st.variableSpeed = false;
                st.speedScale = (float)heliSpeed / 100.0f;
            }
            st.bankDeg = (float)heliAngle;
            st.clockwise = (heliDir == 1);
            st.fixedCenter = (st.mode == 2); // orbit lock
            st.variableRadius = (heliRadius == 999) && (st.mode != 0);
            st.variableHeight = (heliHeight == 999) && (st.mode != 0);
            st.varRadius = 115.0f;
            st.varHeight = 100.0f;
            st.varRadiusDir = 1.0f;
            st.varHeightDir = 1.0f;
            st.orbitAngle = 0.0f;
            st.followInit = false;

            auto playerPos = GetPlayerPosition();
            st.orbitCenter = playerPos;

            // Spawn um pouco afastado na orbita
            if (st.mode != 0)
            {
                float r = 75.0f * (st.variableRadius ? (st.varRadius / 100.0f) : st.radiusScale);
                float h = 42.0f * (st.variableHeight ? (st.varHeight / 100.0f) : st.heightScale);
                float x = playerPos.x + cosf(st.orbitAngle) * r;
                float y = playerPos.y + sinf(st.orbitAngle) * r;
                float z = playerPos.z + h;
                PUT_CAR_AT(carRef, x, y, z);
            }

            if (!ACTOR_DEFINED(driverRef))
            {
                fileLog->Error("DualPatrol: heli sem piloto, usando movimento manual");
                st.manual = true;
            }
            g_heliStates[carRef] = st;
        }

        car->SetOwners();
        if (blips)
            car->ShowBlip(COLOR_POLICE);

        for (auto pedRef : car->GetCurrentOccupants())
        {
            ModelLoader::AddModelToLoad(346);
            ModelLoader::LoadAll([pedRef]() {
                if (ACTOR_DEFINED(pedRef))
                    GIVE_ACTOR_WEAPON(pedRef, 22, 100);
            });
        }

        car->flags.isDualPatrol = true;
        DualPatrol::escortVehicles.push_back(car);

        // V225: helicoptero nao escreve "Apoio: <nome>" com "Mensagens do helicoptero" desligado (viaturas continuam)
        if (HELI_MESSAGES_ENABLED == 1 || !IsEscortHeliUnit(car))
            BottomMessage::SetMessage(GetTranslatedText("t_backup_prefix") +  unitName, 2500);
    });
}

void DualPatrol::SpawnEscortHeli(PoliceVehicleData* unit)
{
    if (!unit) return;
    // Sempre força tratamento de helicóptero (independente da lista police_vehicles)
    SpawnEscortUnit(unit, true);
}


void DualPatrol::SetUnitsPaused(bool paused)
{
    unitsPaused = paused;
    for (auto* vehicle : escortVehicles)
    {
        if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
            continue;
        const int carRef = vehicle->ref;

        auto eit = g_heliStates.find(carRef);
        const bool isHeliState = (eit != g_heliStates.end());
        const bool isOrbitHeli = isHeliState && (eit->second.mode != 0);
        const bool isFollowHeli = isHeliState && (eit->second.mode == 0);
        const bool isHeliModel = IsModelAPoliceHelicopter(vehicle->GetModelId()) || isHeliState;

        // Orbit (apoio ou ocorrencia): NUNCA aplica "parar parceiros"
        if (isOrbitHeli)
            continue;

        if (isFollowHeli || (isHeliModel && !isHeliState))
        {
            FREEZE_CAR_POSITION(carRef, false);
            SET_CAR_ENGINE_OPERATION(carRef, true);
            SET_HELICOPTER_INSTANT_ROTOR_START(carRef);
            if (isHeliState)
            {
                if (paused)
                {
                    eit->second.followHoldActive = true;
                    eit->second.followHoldInit = false;
                    eit->second.followInit = false;
                }
                else
                {
                    eit->second.followHoldActive = false;
                    eit->second.followHoldInit = false;
                    eit->second.followInit = false;
                    eit->second.manual = false;
                    eit->second.stuckSeconds = 0;
                    eit->second.stuckStage = 0;
                }
            }
            continue;
        }

        if (paused)
        {
            FREEZE_CAR_POSITION(carRef, true);
            SET_CAR_MAX_SPEED(carRef, 0.0f);
            auto owners = vehicle->GetOwners();
            for (int pedRef : owners)
            {
                if (!ACTOR_DEFINED(pedRef)) continue;
                if (IS_CHAR_IN_ANY_CAR(pedRef)) continue;
                CLEAR_ACTOR_TASK(pedRef);
            }
            g_escortStandingStill[carRef] = true;
        }
        else
        {
            FREEZE_CAR_POSITION(carRef, false);
            g_escortStandingStill[carRef] = false;
        }
    }
}

bool DualPatrol::IsHeliUnit(Vehicle* v)
{
    return IsEscortHeliUnit(v);
}

void DualPatrol::UpdateSirenSync()
{
    if (escortVehicles.empty())
        return;

    int playerActor = GET_PLAYER_ACTOR(0);
    if (!ACTOR_DEFINED(playerActor))
        return;

    static bool lastSirenOn = false;
    static bool hasLast = false;

    bool sirenOn = false;
    if (IS_CHAR_IN_ANY_CAR(playerActor))
    {
        int playerCar = ACTOR_USED_CAR(playerActor);
        if (CAR_DEFINED(playerCar))
        {
            auto* playerVeh = Vehicles::GetVehicle(playerCar);
            if (playerVeh && playerVeh->ptr)
                sirenOn = ((*(uint8_t*)((uintptr_t)playerVeh->ptr + 0x42D + 4)) >> 7) != 0;
        }
    }

    if (hasLast && sirenOn == lastSirenOn)
        return;
    hasLast = true;
    lastSirenOn = sirenOn;

    for (auto* vehicle : escortVehicles)
    {
        if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
            continue;
        if (IsEscortHeliUnit(vehicle))
            continue; // helicoptero (inclui o da favela/ocorrencia) nunca recebe a sirene
        if (!vehicle->flags.isDualPatrol)
            continue; // so viatura do DualPatrol
        ENABLE_CAR_SIREN(vehicle->ref, sirenOn);
    }
}



void DualPatrol::Update(int dt)
{
    {
        int actor = GetPlayerActor();
        if (actor > 0 && ACTOR_DEFINED(actor) && IS_CHAR_IN_ANY_CAR(actor)) s_playerCarRef = ACTOR_USED_CAR(actor);
    }
    CheckIfVehiclesAreValid();
    RefreshHandleSnapshot();

    // Aguia da ocorrencia nunca congela com o widget 'parar parceiros' (senao fica parada e nao vai embora)
    auto isCalloutEagle = [](int ref) {
        auto it = g_heliStates.find(ref);
        return it != g_heliStates.end() && it->second.isCalloutEagle;
    };

    // Widget parceiros: congela so VIATURAS. Orbit continua; Follow segura alvo.
    if (unitsPaused)
    {
        for (auto* vehicle : escortVehicles)
        {
            if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
                continue;
            auto eit = g_heliStates.find(vehicle->ref);
            if (eit != g_heliStates.end())
                continue;
            if (IsModelAPoliceHelicopter(vehicle->GetModelId()))
                continue;
            FREEZE_CAR_POSITION(vehicle->ref, true);
            SET_CAR_MAX_SPEED(vehicle->ref, 0.0f);
            auto owners = vehicle->GetOwners();
            for (int pedRef : owners)
            {
                if (!ACTOR_DEFINED(pedRef)) continue;
                if (IS_CHAR_IN_ANY_CAR(pedRef)) continue;
            }
        }
        UpdateSirenSync();
    }


    // ---- Auto Heli pos-ocorrencia: orbit -> subir/expandir -> sumir ----
    if (g_autoHeli.phase == 1 || g_autoHeli.phase == 2)
    {
        // Descobre o carRef do auto heli se ainda nao sabe
        if (g_autoHeli.carRef <= 0)
        {
            for (auto v : escortVehicles)
            {
                if (!Vehicles::IsValid(v) || !CAR_DEFINED(v->ref)) continue;
                if (g_heliStates.find(v->ref) != g_heliStates.end())
                {
                    g_autoHeli.carRef = v->ref;
                    break;
                }
            }
        }

        if (g_autoHeli.carRef > 0 && CAR_DEFINED(g_autoHeli.carRef))
        {
            auto it = g_heliStates.find(g_autoHeli.carRef);
            if (it != g_heliStates.end())
            {
                g_autoHeli.timer += (float)dt;

                if (g_autoHeli.phase == 1)
                {
                    // Orbitando pelo tempo configurado
                    if (g_autoHeli.timer >= (float)autoHeliOrbitSeconds * 1000.0f)
                    {
                        g_autoHeli.phase = 2;
                        g_autoHeli.timer = 0.0f;
                        g_autoHeli.leaveRadiusBoost = 0.0f;
                        g_autoHeli.leaveHeightBoost = 0.0f;
                    }
                }
                else if (g_autoHeli.phase == 2)
                {
                    // Sobe e abre o raio ~5m/s ate sumir
                    float sec = (float)dt / 1000.0f;
                    g_autoHeli.leaveRadiusBoost += 5.0f * sec;
                    g_autoHeli.leaveHeightBoost += 5.0f * sec;

                    // Aplica boost no estado de orbita (altura/raio efetivos no SetHeliWorldTransform via scales)
                    // Aumenta radiusScale e heightScale progressivamente
                    it->second.radiusScale = (it->second.radiusScale <= 0.01f ? 1.0f : it->second.radiusScale) + (5.0f * sec) / 75.0f;
                    it->second.heightScale = (it->second.heightScale <= 0.01f ? 1.0f : it->second.heightScale) + (5.0f * sec) / 42.0f;

                    // Depois de ~12s saindo ou muito longe, remove
                    auto veh = Vehicles::GetVehicle(g_autoHeli.carRef);
                    float dist = veh ? distanceBetweenPoints(veh->GetPosition(), GetPlayerPosition()) : 999.0f;
                    if (g_autoHeli.timer > 12000.0f || dist > 280.0f)
                    {
                        if (veh)
                        {
                            for (auto owner : veh->GetOwners())
                            {
                                auto ped = Peds::GetPed(owner);
                                if (ped) ped->QueueDestroy();
                            }
                            g_heliStates.erase(g_autoHeli.carRef);
                            veh->QueueDestroy(false);
                        }
                        g_autoHeli = AutoHeliState();
                    }
                }
            }
        }
        else if (g_autoHeli.phase != 0 && g_autoHeli.timer > 2000.0f)
        {
            // Heli nao encontrado / ja sumiu
            g_autoHeli = AutoHeliState();
        }
        else
        {
            g_autoHeli.timer += (float)dt;
        }
    }

    // Failsafe: aguia de ocorrencia que ficou orbitando depois da ocorrencia terminar -> manda embora
    {
        extern bool g_onACallout;
        static float orphanTimer = 0.0f;
        int orphanRef = -1;
        if (!g_onACallout && g_autoHeli.phase == 0)
        {
            for (auto& kv : g_heliStates)
                if (kv.second.isCalloutEagle && CAR_DEFINED(kv.first)) { orphanRef = kv.first; break; }
        }
        if (orphanRef > 0)
        {
            orphanTimer += (float)dt;
            if (orphanTimer >= 6000.0f)
            {
                orphanTimer = 0.0f;
                g_bankRobberyHeliCarRef = orphanRef;
                StartBankHeliLeave();
            }
        }
        else
            orphanTimer = 0.0f;
    }

    if (escortVehicles.empty()) return;

    UpdateSirenSync();

    int playerActor = GET_PLAYER_ACTOR(0);
    if (!ACTOR_DEFINED(playerActor)) return;

    bool playerInCar = IS_CHAR_IN_ANY_CAR(playerActor);
    int playerCar = playerInCar ? ACTOR_USED_CAR(playerActor) : -1;

    static int reissueTimer = 0;
    reissueTimer += dt;
    // Reissue a cada 1s (antes 2s) para a IA não “esquecer” a task
    bool shouldReissue = reissueTimer >= 1000;
    if (shouldReissue)
        reissueTimer = 0;

    for (size_t i = 0; i < escortVehicles.size(); i++)
    {
        auto vehicle = escortVehicles[i];
        if (!Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
            continue;

        int carRef = vehicle->ref;
        // Pausado: viaturas ja tratadas. Heli orbit/follow CONTINUAM.
        if (unitsPaused)
        {
            auto hit = g_heliStates.find(carRef);
            const bool heliOk = (hit != g_heliStates.end()) || IsModelAPoliceHelicopter(vehicle->GetModelId());
            if (!heliOk)
                continue;
        }
        // Considera heli se estiver na lista police_vehicles OU se tiver estado de órbita
        // (permite models só configurados em dualpatrol/backup_helicopters.ini)
        bool isHeli = IsModelAPoliceHelicopter(vehicle->GetModelId()) ||
                      (g_heliStates.find(carRef) != g_heliStates.end());

        float distPlayer = distanceBetweenPoints(vehicle->GetPosition(), GetPlayerPosition());
        if (distPlayer > 350.0f)
        {
            for (auto owner : vehicle->GetOwners())
            {
                auto ped = Peds::GetPed(owner);
                if (ped) ped->QueueDestroy();
            }
            g_heliStates.erase(carRef);
            g_escortOnFoot.erase(carRef);
            g_escortStandingStill.erase(carRef);
            vehicle->QueueDestroy(false);
            continue;
        }

        if (isHeli)
        {
            SET_CAR_ENGINE_OPERATION(carRef, true);
            SET_HELICOPTER_INSTANT_ROTOR_START(carRef);

            // Sem limpar a task do piloto, a AI sobrescreve PUT_CAR_AT
            // (heli gira no eixo e desce — sintoma classico no mobile)
            int driverRef = GET_DRIVER_OF_CAR(carRef);
            if (ACTOR_DEFINED(driverRef))
                CLEAR_ACTOR_TASK(driverRef);

            auto it = g_heliStates.find(carRef);
            if (it == g_heliStates.end())
            {
                if (shouldReissue)
                {
                    int followCar = playerInCar ? playerCar : -1;
                    HELI_FOLLOW(carRef, playerActor, followCar, 22.0f);
                }
                continue;
            }

            HeliOrbitState& st = it->second;
            CVector playerPos = GetPedPosition(playerActor);

            if (st.mode == 0)
            {
                CVector hp = vehicle->GetPosition();

                // Parar parceiros: nao congela o heli; congela o ALVO (ultima pos do jogador)
                if (st.followHoldActive || (unitsPaused && st.mode == 0))
                {
                    st.followHoldActive = true;
                    FREEZE_CAR_POSITION(carRef, false);
                    SET_CAR_ENGINE_OPERATION(carRef, true);
                    SET_HELICOPTER_INSTANT_ROTOR_START(carRef);
                    if (!st.followHoldInit)
                    {
                        st.followHoldPos = CVector(playerPos.x, playerPos.y, playerPos.z + 28.0f);
                        st.followHoldInit = true;
                        int drv = GET_DRIVER_OF_CAR(carRef);
                        if (ACTOR_DEFINED(drv)) CLEAR_ACTOR_TASK(drv);
                    }
                    // Paira perto do ponto congelado (sem FREEZE_CAR — continua "voando")
                    CVector target = st.followHoldPos;
                    float dx = target.x - hp.x;
                    float dy = target.y - hp.y;
                    float dz = target.z - hp.z;
                    float dist = sqrtf(dx*dx + dy*dy + dz*dz);
                    if (dist > 8.0f)
                    {
                        float step = 0.35f;
                        if (dist > 40.0f) step = 0.8f;
                        float inv = step / dist;
                        PUT_CAR_AT(carRef, hp.x + dx*inv, hp.y + dy*inv, hp.z + dz*inv);
                    }
                    // nao reissue HELI_FOLLOW pro jogador enquanto pausado
                    continue;
                }

                if (!st.manual)
                {
                    // FOLLOW: usa HELI_FOLLOW
                    if (shouldReissue || !st.followInit)
                    {
                        int followCar = playerInCar ? playerCar : -1;
                        if (!st.followInit) FREEZE_CAR_POSITION(carRef, false);
                        HELI_FOLLOW(carRef, playerActor, followCar, 22.0f);
                        st.followInit = true;
                    }

                    // Anti-travamento: longe do jogador e sem sair do lugar por varios segundos
                    if (shouldReissue)
                    {
                        float away = distanceBetweenPoints(hp, playerPos);
                        float moved = distanceBetweenPoints(hp, st.lastPos);
                        st.lastPos = hp;
                        if (away > 35.0f && moved < 2.0f) st.stuckSeconds++;
                        else { st.stuckSeconds = 0; st.stuckStage = 0; }

                        if (st.stuckSeconds >= 3 && st.stuckStage == 0)
                        {
                            // Estagio 1: destrava e reinicia a task
                            st.stuckStage = 1;
                            FREEZE_CAR_POSITION(carRef, false);
                            SET_CAR_ENGINE_OPERATION(carRef, true);
                            int drv = GET_DRIVER_OF_CAR(carRef);
                            if (ACTOR_DEFINED(drv)) CLEAR_ACTOR_TASK(drv);
                            HELI_FOLLOW(carRef, playerActor, playerInCar ? playerCar : -1, 22.0f);
                            fileLog->Log("DualPatrol: heli parado, reiniciando follow");
                        }
                        else if (st.stuckSeconds >= 6 && st.stuckStage == 1)
                        {
                            // Estagio 2: a AI do jogo nao move -> assume o movimento manualmente
                            st.manual = true;
                            st.manualInit = false;
                            fileLog->Log("DualPatrol: heli continua parado, movimento manual");
                        }
                    }
                }

                if (st.manual)
                {
                    if (!st.manualInit) { st.manualPos = hp; st.manualInit = true; }
                    CVector target = CVector(playerPos.x, playerPos.y, playerPos.z + 28.0f);
                    float dx = target.x - st.manualPos.x;
                    float dy = target.y - st.manualPos.y;
                    float dz = target.z - st.manualPos.z;
                    float horiz = sqrtf(dx * dx + dy * dy);
                    float sec = (float)dt / 1000.0f;
                    float maxStep = (horiz > 80.0f ? 45.0f : 25.0f) * sec;
                    float heading = st.orbitAngle;
                    if (horiz > 18.0f)
                    {
                        float step = horiz - 18.0f;
                        if (step > maxStep) step = maxStep;
                        st.manualPos.x += dx / horiz * step;
                        st.manualPos.y += dy / horiz * step;
                        heading = atan2f(-(dx / horiz), dy / horiz);
                    }
                    float zStep = dz * 1.5f * sec;
                    if (zStep > 15.0f * sec) zStep = 15.0f * sec;
                    if (zStep < -15.0f * sec) zStep = -15.0f * sec;
                    st.manualPos.z += zStep;
                    st.orbitAngle = heading;
                    SetHeliWorldTransform(vehicle, st.manualPos.x, st.manualPos.y, st.manualPos.z, heading, 0.0f, false);
                }
            }
            else
            {
                // ORBIT / ORBIT LOCK — matrix direta (unica forma estavel no mobile)
                float dirSign = st.clockwise ? -1.0f : 1.0f;
                st.orbitAngle += dirSign * 0.00045f * st.speedScale * (float)dt;
                if (st.orbitAngle > 6.2831853f) st.orbitAngle -= 6.2831853f;
                if (st.orbitAngle < 0.0f) st.orbitAngle += 6.2831853f;

                // Raio/Altura/Velocidade variavel: +10/-10 a cada 5s
                auto stepVar = [&](float& timer, float& val, float& dir, float vmin, float vmax, float& scaleOut) {
                    timer += (float)dt;
                    if (timer >= 5000.0f)
                    {
                        timer = 0.0f;
                        val += dir * 10.0f;
                        if (val >= vmax) { val = vmax; dir = -1.0f; }
                        if (val <= vmin) { val = vmin; dir = 1.0f; }
                        scaleOut = val / 100.0f;
                    }
                };
                if (st.variableRadius)
                    stepVar(st.varRadiusTimer, st.varRadius, st.varRadiusDir, st.varRadiusMin, st.varRadiusMax, st.radiusScale);
                if (st.variableHeight)
                    stepVar(st.varHeightTimer, st.varHeight, st.varHeightDir, st.varHeightMin, st.varHeightMax, st.heightScale);
                if (st.variableSpeed)
                    stepVar(st.varSpeedTimer, st.varSpeed, st.varSpeedDir, st.varSpeedMin, st.varSpeedMax, st.speedScale);

                CVector center = st.fixedCenter ? st.orbitCenter : playerPos;

                float radiusPct = st.variableRadius ? st.varRadius : (st.radiusScale * 100.0f);
                float heightPct = st.variableHeight ? st.varHeight : (st.heightScale * 100.0f);
                float radius = 75.0f * (radiusPct / 100.0f);
                float height = 42.0f * (heightPct / 100.0f);
                if (radius < 15.0f) radius = 15.0f;
                // Orbit lock / ocorrencia: nunca deixa colar no chao
                float minH = st.fixedCenter ? 30.0f : 15.0f;
                if (height < minH) height = minH;

                float x = center.x + cosf(st.orbitAngle) * radius;
                float y = center.y + sinf(st.orbitAngle) * radius;
                float z = center.z + height;

                SetHeliWorldTransform(vehicle, x, y, z, st.orbitAngle, st.bankDeg, st.clockwise);
            }
        }
        else
        {
            // Viatura terrestre
            bool onFoot = g_escortOnFoot[carRef];

            if (playerInCar && CAR_DEFINED(playerCar))
            {
                // Jogador voltou pro carro: se estavam a pe, mandar entrar de novo
                if (onFoot)
                {
                    auto owners = vehicle->GetOwners();
                    int seat = 0;
                    for (size_t oi = 0; oi < owners.size(); oi++)
                    {
                        int pedRef = owners[oi];
                        if (!ACTOR_DEFINED(pedRef)) continue;
                        if (IS_CHAR_IN_ANY_CAR(pedRef)) continue;
                        CLEAR_ACTOR_TASK(pedRef);
                        if (oi == 0)
                            ENTER_CAR_AS_DRIVER_AS_ACTOR(pedRef, carRef, 10000);
                        else
                            ACTOR_ENTER_CAR_PASSENGER_SEAT(pedRef, carRef, 10000, seat++);
                    }
                    g_escortOnFoot[carRef] = false;
                    g_escortStandingStill[carRef] = false;
                    onFoot = false;
                }

                if (!onFoot && shouldReissue)
                {
                    // Cada viatura segue a da frente (ou o jogador se for a 1ª)
                    // com a MESMA distância configurada — sem acumular +i*2
                    int targetCar = playerCar;
                    // Segue a viatura de solo anterior (pula helis e quem esta a pe)
                    for (int j = (int)i - 1; j >= 0; j--)
                    {
                        auto prev = escortVehicles[j];
                        if (!Vehicles::IsValid(prev) || !CAR_DEFINED(prev->ref)) continue;
                        if (IsModelAPoliceHelicopter(prev->GetModelId()) || g_heliStates.find(prev->ref) != g_heliStates.end()) continue;
                        if (g_escortOnFoot[prev->ref]) continue;
                        targetCar = prev->ref;
                        break;
                    }

                    float baseDist = followDistance;
                    if (baseDist < 5.0f) baseDist = 5.0f;

                    float gap = distanceBetweenPoints(vehicle->GetPosition(), GetCarPosition(playerCar));
                    float playerSpeed = CAR_SPEED(playerCar);

                    // Se esta muito longe do jogador E a da frente tambem esta longe/perdida,
                    // segue o jogador direto (nao fica desnorteada), mantendo a ordem da fila
                    // pela distancia (posicao na fila * followDistance).
                    if (targetCar != playerCar && gap > 100.0f)
                    {
                        float gapTarget = distanceBetweenPoints(vehicle->GetPosition(), GetCarPosition(targetCar));
                        if (gapTarget > 60.0f)
                        {
                            int rank = 0;
                            for (int j = 0; j < (int)i; j++)
                            {
                                auto pv = escortVehicles[j];
                                if (!Vehicles::IsValid(pv) || !CAR_DEFINED(pv->ref)) continue;
                                if (IsModelAPoliceHelicopter(pv->GetModelId()) || g_heliStates.find(pv->ref) != g_heliStates.end()) continue;
                                if (g_escortOnFoot[pv->ref]) continue;
                                rank++;
                            }
                            targetCar = playerCar;
                            baseDist = baseDist * (float)(rank + 1);
                        }
                    }

                    if (gap > 40.0f)
                    {
                        // Longe: ignora trânsito e acompanha/supera a velocidade do jogador
                        // para conseguir alcançar (sem teleporte, sem max fixo do chase)
                        SET_CAR_TRAFFIC_BEHAVIOUR(carRef, DrivingMode::PloughThrough);
                        float targetMax = playerSpeed + 15.0f;
                        if (gap > 80.0f)
                            targetMax = playerSpeed + 25.0f;
                        if (targetMax < 20.0f) targetMax = 20.0f;
                        SET_CAR_MAX_SPEED(carRef, targetMax);
                        // Distância um pouco menor ajuda a native a priorizar fechar o gap
                        if (targetCar != playerCar)
                        {
                            baseDist = followDistance * 0.6f;
                            if (baseDist < 5.0f) baseDist = 5.0f;
                        }
                    }
                    else
                    {
                        // Perto: formação normal, velocidade alinhada à do jogador
                        SET_CAR_TRAFFIC_BEHAVIOUR(carRef, DrivingMode::AvoidCars);
                        float targetMax = playerSpeed + 5.0f;
                        if (targetMax < 15.0f) targetMax = 15.0f;
                        SET_CAR_MAX_SPEED(carRef, targetMax);
                    }

                    CAR_FOLLOW_CAR(carRef, targetCar, baseDist);
                }
            }
            else
            {
                // Jogador a pe
                if (!onFoot)
                {
                    // Desce da viatura uma vez
                    vehicle->MakeOccupantsLeave();
                    g_escortOnFoot[carRef] = true;
                    g_escortStandingStill[carRef] = false;
                    onFoot = true;
                }

                if (onFoot)
                {
                    auto owners = vehicle->GetOwners();
                    if (followOnFoot)
                    {
                        // Seguir o jogador a pe (config follow_on_foot do menu/ini)
                        if (shouldReissue)
                        {
                            for (auto pedRef : owners)
                            {
                                if (!ACTOR_DEFINED(pedRef)) continue;
                                if (IS_CHAR_IN_ANY_CAR(pedRef)) continue;
                                CLEAR_ACTOR_TASK(pedRef);
                                TASK_FOLLOW_FOOTSTEPS(pedRef, playerActor);
                            }
                        }
                        g_escortStandingStill[carRef] = false;
                    }
                    else
                    {
                        // Ficar parado ao lado da propria viatura (so uma vez)
                        if (!g_escortStandingStill[carRef])
                        {
                            for (auto pedRef : owners)
                            {
                                if (!ACTOR_DEFINED(pedRef)) continue;
                                if (IS_CHAR_IN_ANY_CAR(pedRef)) continue;
                                CLEAR_ACTOR_TASK(pedRef);
                            }
                            g_escortStandingStill[carRef] = true;
                        }
                    }
                }
            }
        }
    }
}

void DualPatrol::CreateMenu()
{
    EnsureFolder();
    ReloadPoliceSkinsFromApoioP(); // sempre recarrega backup_peds.ini (novos peds no menu)
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_convoy"), "");

    auto list = LoadApoioVehiclesFromIni("backup_vehicles.ini", false);
    auto skinList = LoadApoioVehiclesFromIni("backup_peds.ini", false);

    // Fallback skins from apoioP if empty - generate default file
    if (skinList.empty())
    {
        // Will use built-in defaults below
    }

    if (list.empty())
    {
        window->AddItem(GetTranslatedText("t_no_backup_vehicle"));
        window->AddItem(GetTranslatedText("t_create_vehicle_sections_with_name_and_id"));
    }
    else
    {
        if (selectedVehicleIndex < 0 || selectedVehicleIndex >= (int)list.size())
            selectedVehicleIndex = 0;

        {
            // V230: viatura do comboio (backup_vehicles.ini): botao clicavel que abre a lista com todas (em vez da setinha de lado)
            std::vector<std::string> names;
            for (size_t i = 0; i < list.size(); i++)
                names.push_back(list[i].name);
            window->AddButton(GetTranslatedText("t_police_car") + ": " + names[selectedVehicleIndex], [window, names]() {
                auto nm = names;
                DualPatrol::SaveSettings();
                window->Close();
                OpenListPicker(GetTranslatedText("t_police_car"), nm, selectedVehicleIndex,
                    [](int idx) {
                        selectedVehicleIndex = idx;
                        selectedRemapIndex = 0; // lista de remap muda com o modelo
                        DualPatrol::SaveSettings();
                        DualPatrol::CreateMenu();
                    },
                    []() { DualPatrol::CreateMenu(); });
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_map_blip"));
            options->AddOption(0, GetTranslatedText("t_off"));
            options->AddOption(1, GetTranslatedText("t_on"));
            options->SetOptionIndex(showBlips ? 1 : 0);
            options->onValueChange->Add([options]() {
                showBlips = (options->GetCurrentOptionValue() == 1);
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_follow_on_foot"));
            options->AddOption(0, GetTranslatedText("t_off"));
            options->AddOption(1, GetTranslatedText("t_on"));
            options->SetOptionIndex(followOnFoot ? 1 : 0);
            options->onValueChange->Add([options]() {
                followOnFoot = (options->GetCurrentOptionValue() == 1);
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_auto_positioning"));
            options->AddOption(0, GetTranslatedText("t_off"));
            options->AddOption(1, GetTranslatedText("t_on"));
            options->SetOptionIndex(autoPosition ? 1 : 0);
            options->onValueChange->Add([options]() {
                autoPosition = (options->GetCurrentOptionValue() == 1);
                SaveSettings();
            });
        }

        {
            // Distancia: 2,4,6,8,10 depois 15,20,25,30
            auto options = window->AddOptions(GetTranslatedText("t_distance"));
            std::vector<int> dists = {2,4,6,8,10,15,20,25,30};
            int selectedIdx = 0;
            for (size_t i = 0; i < dists.size(); i++)
            {
                options->AddOption(dists[i], std::to_string(dists[i]) + " m");
                if ((int)followDistance == dists[i])
                    selectedIdx = (int)i;
            }
            options->SetOptionIndex(selectedIdx);
            options->onValueChange->Add([options]() {
                followDistance = (float)options->GetCurrentOptionValue();
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_officers_in_police_car"));
            for (int n = 1; n <= 4; n++)
                options->AddOption(n, std::to_string(n));
            int idx = selectedOccupants - 1;
            if (idx < 0) idx = 0;
            if (idx > 3) idx = 3;
            options->SetOptionIndex(idx);
            options->onValueChange->Add([options]() {
                selectedOccupants = options->GetCurrentOptionValue();
                if (selectedOccupants < 1) selectedOccupants = 1;
                if (selectedOccupants > 4) selectedOccupants = 4;
            });
        }

        {
            // V230: farda/policial do comboio (backup_peds.ini): botao clicavel que abre a lista com todos (em vez da setinha de lado)
            // Lista = g_policeSkins (carregada de data/dual_patrol/backup_peds.ini)
            if (selectedSkinIndex < 0 || selectedSkinIndex >= (int)g_policeSkins.size())
                selectedSkinIndex = 0;
            std::vector<std::string> names;
            for (size_t i = 0; i < g_policeSkins.size(); i++)
            {
                auto& sk = g_policeSkins[i];
                names.push_back(sk.name + " (" + std::to_string(sk.id) + ")");
            }
            std::string curName = names.empty() ? std::string("-") : names[selectedSkinIndex];
            window->AddButton(GetTranslatedText("t_uniform") + ": " + curName, [window, names]() {
                auto nm = names;
                DualPatrol::SaveSettings();
                window->Close();
                if (nm.empty()) { DualPatrol::CreateMenu(); return; }
                OpenListPicker(GetTranslatedText("t_uniform"), nm, selectedSkinIndex,
                    [](int idx) {
                        selectedSkinIndex = idx;
                        DualPatrol::SaveSettings();
                        DualPatrol::CreateMenu();
                    },
                    []() { DualPatrol::CreateMenu(); });
            });
        }

                // Remap do MultiRemap para a viatura selecionada (menu nao fecha)
        {
            auto options = window->AddOptions(GetTranslatedText("t_remap"));
            options->AddOption(0, GetTranslatedText("t_default"));
            options->AddOption(1, GetTranslatedText("t_random"));
            if (multiRemap && !list.empty())
            {
                int mid = list[selectedVehicleIndex].vehicleModelId;
                auto remaps = multiRemap->GetModelInfoRemaps(mid);
                for (size_t i = 0; i < remaps.size(); i++)
                    options->AddOption((int)i + 2, remaps[i]);
            }
            if (selectedRemapIndex < 0)
                selectedRemapIndex = 0;
            options->SetOptionIndex(selectedRemapIndex);
            options->onValueChange->Add([options]() {
                selectedRemapIndex = options->GetCurrentOptionValue();
            });
            // Ao trocar viatura, reseta remap para Padrao (lista pode ser de outro model)
            // A lista de nomes e da viatura atual no momento da abertura do menu;
            // no spawn o indice e resolvido de novo para o model escolhido.
        }

        {
            window->AddButton(GetTranslatedText("t_spawn_unit"), [window, list, skinList]() {
                DualPatrol::SaveSettings();
                // Mantém o menu aberto após spawn
                if (selectedVehicleIndex < 0 || selectedVehicleIndex >= (int)list.size())
                {
                    BottomMessage::SetMessage(GetTranslatedText("t_invalid_vehicle"), 2000);
                    return;
                }
                static PoliceVehicleData tmp;
                tmp.name = list[selectedVehicleIndex].name;
                tmp.vehicleModelId = list[selectedVehicleIndex].vehicleModelId;

                // Skin from backup_peds.ini (g_policeSkins)
                ReloadPoliceSkinsFromApoioP();
                int skinId = 280;
                if (!g_policeSkins.empty())
                {
                    int idx = selectedSkinIndex;
                    if (idx < 0) idx = 0;
                    if (idx >= (int)g_policeSkins.size()) idx = 0;
                    skinId = g_policeSkins[idx].id;
                }
                tmp.skinModelId = skinId;
                tmp.occupants = selectedOccupants;
                DualPatrol::SpawnEscortUnit(&tmp);
            });
        }
    }

    {
        window->AddButton(GetTranslatedText("t_delete_all"), [window]() {
            DualPatrol::SaveSettings();
            DualPatrol::RemoveVehiclesOnly();
        });
    }

    {
        window->AddButton(GetTranslatedText("t_back"), [window]() {
            DualPatrol::SaveSettings();
            window->Close();
            OptionsWindow::OpenWindow();
        });
    }
}

void DualPatrol::CreateHeliMenu()
{
    EnsureFolder();
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_helicopter_backup"), "");

    auto list = LoadApoioVehiclesFromIni("backup_helicopters.ini", true);
    if (list.empty())
    {
        window->AddItem(GetTranslatedText("t_no_backup_heli"));
    }
    else
    {
        if (selectedHeliIndex < 0 || selectedHeliIndex >= (int)list.size())
            selectedHeliIndex = 0;

        {
            // V230: helicoptero (backup_helicopters.ini): botao clicavel que abre a lista com todos (em vez da setinha de lado)
            std::vector<std::string> names;
            for (size_t i = 0; i < list.size(); i++)
                names.push_back(list[i].name);
            window->AddButton(GetTranslatedText("t_helicopter") + ": " + names[selectedHeliIndex], [window, names]() {
                auto nm = names;
                DualPatrol::SaveSettings();
                window->Close();
                OpenListPicker(GetTranslatedText("t_helicopter"), nm, selectedHeliIndex,
                    [](int idx) {
                        selectedHeliIndex = idx;
                        selectedHeliRemapIndex = 0;
                        DualPatrol::SaveSettings();
                        DualPatrol::CreateHeliMenu();
                    },
                    []() { DualPatrol::CreateHeliMenu(); });
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_mode"));
            options->AddOption(0, GetTranslatedText("t_follow"));
            options->AddOption(1, GetTranslatedText("t_orbit"));
            options->AddOption(2, GetTranslatedText("t_orbit_lock"));
            options->SetOptionIndex(selectedHeliMode);
            options->onValueChange->Add([options]() {
                selectedHeliMode = options->GetCurrentOptionValue();
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_height"));
            int idx = 0;
            int sel = 0;
            for (int h = 50; h <= 150; h += 10, idx++)
            {
                options->AddOption(h, std::to_string(h));
                if (selectedHeliHeight == h) sel = idx;
            }
            options->AddOption(1001, GetTranslatedText("t_variable_1_10_50"));
            if (selectedHeliHeight == 1001) sel = idx; idx++;
            options->AddOption(1002, GetTranslatedText("t_variable_2_50_100"));
            if (selectedHeliHeight == 1002) sel = idx; idx++;
            options->AddOption(1003, GetTranslatedText("t_variable_3_100_160"));
            if (selectedHeliHeight == 1003) sel = idx; idx++;
            options->AddOption(1004, GetTranslatedText("t_variable_4_10_150"));
            if (selectedHeliHeight == 1004) sel = idx;
            options->SetOptionIndex(sel);
            options->onValueChange->Add([options]() {
                selectedHeliHeight = options->GetCurrentOptionValue();
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_orbit_radius"));
            int idx = 0;
            int sel = 0;
            for (int r = 10; r <= 150; r += 10, idx++)
            {
                options->AddOption(r, std::to_string(r));
                if (selectedHeliRadius == r) sel = idx;
            }
            options->AddOption(1001, GetTranslatedText("t_variable_1_10_50"));
            if (selectedHeliRadius == 1001) sel = idx; idx++;
            options->AddOption(1002, GetTranslatedText("t_variable_2_50_100"));
            if (selectedHeliRadius == 1002) sel = idx; idx++;
            options->AddOption(1003, GetTranslatedText("t_variable_3_100_160"));
            if (selectedHeliRadius == 1003) sel = idx; idx++;
            options->AddOption(1004, GetTranslatedText("t_variable_4_10_150"));
            if (selectedHeliRadius == 1004) sel = idx;
            options->SetOptionIndex(sel);
            options->onValueChange->Add([options]() {
                selectedHeliRadius = options->GetCurrentOptionValue();
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_speed"));
            int idx = 0;
            int sel = 0;
            for (int s = 10; s <= 200; s += 10, idx++)
            {
                options->AddOption(s, std::to_string(s));
                if (selectedHeliSpeed == s) sel = idx;
            }
            options->AddOption(1001, GetTranslatedText("t_variable_1_10_50"));
            if (selectedHeliSpeed == 1001) sel = idx; idx++;
            options->AddOption(1002, GetTranslatedText("t_variable_2_50_100"));
            if (selectedHeliSpeed == 1002) sel = idx; idx++;
            options->AddOption(1003, GetTranslatedText("t_variable_3_100_160"));
            if (selectedHeliSpeed == 1003) sel = idx; idx++;
            options->AddOption(1004, GetTranslatedText("t_variable_4_10_150"));
            if (selectedHeliSpeed == 1004) sel = idx;
            options->SetOptionIndex(sel);
            options->onValueChange->Add([options]() {
                selectedHeliSpeed = options->GetCurrentOptionValue();
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_bank_angle"));
            int idx = 0;
            int sel = 0;
            for (int a = 0; a <= 60; a += 5, idx++)
            {
                options->AddOption(a, std::to_string(a));
                if (selectedHeliAngle == a) sel = idx;
            }
            options->SetOptionIndex(sel);
            options->onValueChange->Add([options]() {
                selectedHeliAngle = options->GetCurrentOptionValue();
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_direction"));
            options->AddOption(0, GetTranslatedText("t_counterclockwise"));
            options->AddOption(1, GetTranslatedText("t_clockwise"));
            options->SetOptionIndex(selectedHeliDirection);
            options->onValueChange->Add([options]() {
                selectedHeliDirection = options->GetCurrentOptionValue();
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_map_blip"));
            options->AddOption(0, GetTranslatedText("t_off"));
            options->AddOption(1, GetTranslatedText("t_on"));
            options->SetOptionIndex(showBlips ? 1 : 0);
            options->onValueChange->Add([options]() {
                showBlips = (options->GetCurrentOptionValue() == 1);
            });
        }

        {
        {
            auto options = window->AddOptions(GetTranslatedText("t_auto_heli_after_callout"));
            options->AddOption(0, GetTranslatedText("t_off"));
            options->AddOption(1, GetTranslatedText("t_on"));
            options->SetOptionIndex(autoHeliEnabled ? 1 : 0);
            options->onValueChange->Add([options]() {
                autoHeliEnabled = (options->GetCurrentOptionValue() == 1);
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_auto_orbit_time_seconds"));
            int idx = 0;
            int sel = 0;
            for (int t = 5; t <= 20; t += 5, idx++)
            {
                options->AddOption(t, std::to_string(t) + " s");
                if (autoHeliOrbitSeconds == t) sel = idx;
            }
            options->SetOptionIndex(sel);
            options->onValueChange->Add([options]() {
                autoHeliOrbitSeconds = options->GetCurrentOptionValue();
            });
        }

        {
            auto options = window->AddOptions(GetTranslatedText("t_remap"));
            options->AddOption(0, GetTranslatedText("t_default"));
            options->AddOption(1, GetTranslatedText("t_random"));
            if (multiRemap && !list.empty())
            {
                int mid = list[selectedHeliIndex].vehicleModelId;
                auto remaps = multiRemap->GetModelInfoRemaps(mid);
                for (size_t i = 0; i < remaps.size(); i++)
                    options->AddOption((int)i + 2, remaps[i]);
            }
            if (selectedHeliRemapIndex < 0)
                selectedHeliRemapIndex = 0;
            options->SetOptionIndex(selectedHeliRemapIndex);
            options->onValueChange->Add([options]() {
                selectedHeliRemapIndex = options->GetCurrentOptionValue();
            });
        }

            window->AddButton(GetTranslatedText("t_spawn_helicopter"), [window, list]() {
                DualPatrol::SaveSettings();
                // Mantém o menu aberto após spawn
                if (selectedHeliIndex < 0 || selectedHeliIndex >= (int)list.size())
                    return;
                static PoliceVehicleData tmp;
                tmp.name = list[selectedHeliIndex].name;
                tmp.vehicleModelId = list[selectedHeliIndex].vehicleModelId;
                tmp.skinModelId = list[selectedHeliIndex].skinModelId;
                // Águia por padrão só 1 parceiro (piloto)
                tmp.occupants = 1;
                DualPatrol::SpawnEscortHeli(&tmp);
            });
        }
    }

    {
        window->AddButton(GetTranslatedText("t_delete_all"), [window]() {
            DualPatrol::SaveSettings();
            DualPatrol::RemoveHelisOnly();
        });
    }

    {
        window->AddButton(GetTranslatedText("t_back"), [window]() {
            DualPatrol::SaveSettings();
            window->Close();
            OptionsWindow::OpenWindow();
        });
    }
}


void DualPatrol::SpawnAutoHeliAfterCallout()
{
    if (!autoHeliEnabled) return;
    if (g_autoHeli.phase != 0) return; // ja tem um ativo

    auto list = LoadApoioVehiclesFromIni("backup_helicopters.ini", true);
    if (list.empty())
    {
        BottomMessage::SetMessage(GetTranslatedText("t_no_heli_in_ini_for_auto_heli"), 2500);
        return;
    }

    int idx = selectedHeliIndex;
    if (idx < 0 || idx >= (int)list.size()) idx = 0;

    static PoliceVehicleData tmp;
    tmp.name = list[idx].name;
    tmp.vehicleModelId = list[idx].vehicleModelId;
    tmp.skinModelId = list[idx].skinModelId > 0 ? list[idx].skinModelId : 280;
    tmp.occupants = 1;

    // Forca modo orbit com as configs do menu
    int prevMode = selectedHeliMode;
    selectedHeliMode = 1; // orbit
    SpawnEscortHeli(&tmp);
    selectedHeliMode = prevMode;

    g_autoHeli.phase = 1;
    g_autoHeli.timer = 0.0f;
    g_autoHeli.leaveRadiusBoost = 0.0f;
    g_autoHeli.leaveHeightBoost = 0.0f;
    g_autoHeli.carRef = -1; // sera preenchido no Update quando detectar

    // V222: mensagem "Aguia sobrevoando o local" removida (atrapalhava a tela)
}


// Heli orbit lock fixo (ex.: assalto a banco) — ignora menu, usa config passada
void DualPatrol::SpawnOrbitLockHeliAt(CVector center, int vehicleModelId, int heightMenu, int radiusMenu, int speedMenuOrVar, int angleDeg, bool clockwise)
{
    int skinModelId = 280;
    CVector spawnPosition = center;
    spawnPosition.z += 35.0f;

    ModelLoader::AddModelToLoad(vehicleModelId);
    ModelLoader::AddModelToLoad(skinModelId, true); // farda apoioP pode ser 288 etc.
    ModelLoader::LoadAll([vehicleModelId, skinModelId, spawnPosition, center, heightMenu, radiusMenu, speedMenuOrVar, angleDeg, clockwise]() {
        if (!HAS_MODEL_LOADED(vehicleModelId))
        {
            REQUEST_MODEL(vehicleModelId);
            LOAD_REQUESTED_MODELS();
        }
        if (!HAS_MODEL_LOADED(vehicleModelId))
        {
            fileLog->Error("DualPatrol: SpawnOrbitLockHeliAt modelo " + std::to_string(vehicleModelId) + " nao carregou");
            BottomMessage::SetMessage(GetTranslatedText("t_air_unit_model_not_loaded"), 3000);
            return;
        }
        auto carRef = CREATE_CAR_AT(vehicleModelId, spawnPosition.x, spawnPosition.y, spawnPosition.z);
        if (!CAR_DEFINED(carRef))
        {
            fileLog->Log("DualPatrol: SpawnOrbitLockHeliAt FALHOU criar carro model=" + std::to_string(vehicleModelId));
            BottomMessage::SetMessage(GetTranslatedText("t_failed_to_spawn_air_unit"), 3000);
            return;
        }

        auto car = Vehicles::RegisterVehicle(carRef);
        auto driverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(carRef, PedType::Special, skinModelId);
        if (!ACTOR_DEFINED(driverRef))
        {
            fileLog->Log("DualPatrol: SpawnOrbitLockHeliAt FALHOU piloto");
            BottomMessage::SetMessage(GetTranslatedText("t_air_unit_pilot_failed"), 3000);
            return;
        }
        Peds::RegisterPed(driverRef);
        CLEAR_ACTOR_TASK(driverRef);

        SET_CAR_ENGINE_OPERATION(carRef, true);
        SET_HELICOPTER_INSTANT_ROTOR_START(carRef);

        HeliOrbitState st;
        st.mode = 2; // orbit lock
        st.fixedCenter = true;
        st.isCalloutEagle = true;
        st.orbitCenter = center;
        st.heightScale = (float)heightMenu / 100.0f;
        st.radiusScale = (float)radiusMenu / 100.0f;
        st.bankDeg = (float)angleDeg;
        st.clockwise = clockwise;
        st.orbitAngle = 0.0f;

        if (IsVariableCode(speedMenuOrVar))
        {
            st.variableSpeed = true;
            int code = (speedMenuOrVar == 999) ? 1004 : speedMenuOrVar;
            ApplyVariableMode(code, st.varSpeedMin, st.varSpeedMax, st.varSpeed);
            st.varSpeedDir = 1.0f;
            st.varSpeedTimer = 0.0f;
            st.speedScale = st.varSpeed / 100.0f;
        }
        else
        {
            st.variableSpeed = false;
            st.speedScale = (float)speedMenuOrVar / 100.0f;
        }

        g_heliStates[carRef] = st;
        car->flags.isDualPatrol = true;
        escortVehicles.push_back(car);
        car->SetOwners();

        // Posiciona JA no ar (evita cair no chao ate o primeiro Update)
        {
            float radius = 75.0f * st.radiusScale;
            float height = 42.0f * st.heightScale;
            if (radius < 30.0f) radius = 30.0f;
            if (height < 35.0f) height = 35.0f; // minimo seguro acima do solo
            float x = center.x + radius;
            float y = center.y;
            float z = center.z + height;
            SetHeliWorldTransform(car, x, y, z, 0.0f, st.bankDeg, clockwise);
            // Reforca altura no state para o Update nao baixar demais
            st.heightScale = height / 42.0f;
            st.radiusScale = radius / 75.0f;
            g_heliStates[carRef] = st;
        }

        // Blip azul policial (flags; renderer do mod usa COLOR_POLICE)
        car->ShowBlip(COLOR_POLICE);

        g_bankRobberyHeliActive = true;
        g_bankRobberyHeliCarRef = carRef;

        fileLog->Log("DualPatrol: SpawnOrbitLockHeliAt OK");
        // V222: mensagem "Aguia sobrevoando o local" removida (atrapalhava a tela)
    });
}

void DualPatrol::SetBankHeliOrbitCenter(CVector center)
{
    if (!g_bankRobberyHeliActive || g_bankRobberyHeliCarRef <= 0) return;
    auto it = g_heliStates.find(g_bankRobberyHeliCarRef);
    if (it == g_heliStates.end()) return;
    if (!it->second.fixedCenter) return;
    it->second.orbitCenter = center;
}

void DualPatrol::StartBankHeliLeave()
{
    // Mesmo comportamento do auto heli fase 2: aumenta raio e altura ate sumir
    int carRef = g_bankRobberyHeliCarRef;
    if (carRef <= 0)
    {
        // tenta achar qualquer heli em orbit lock
        for (auto& kv : g_heliStates)
        {
            if (kv.second.mode == 2 && kv.second.fixedCenter)
            {
                carRef = kv.first;
                break;
            }
        }
    }
    if (carRef <= 0 || !CAR_DEFINED(carRef))
    {
        g_bankRobberyHeliActive = false;
        g_bankRobberyHeliCarRef = -1;
        return;
    }

    g_autoHeli.carRef = carRef;
    g_autoHeli.phase = 2; // saindo: sobe e abre raio
    g_autoHeli.timer = 0.0f;
    g_autoHeli.leaveRadiusBoost = 0.0f;
    g_autoHeli.leaveHeightBoost = 0.0f;
    g_bankRobberyHeliActive = false;
    g_bankRobberyHeliCarRef = -1;
}
