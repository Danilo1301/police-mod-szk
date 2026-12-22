#include "PoliceVehicles.h"
#include "IniReaderWriter.hpp"
#include "BackupUnits.h"
#include "ModData.h"
#include "IMultiRemap.h"
#include "CleoFunctions.h"
extern IMultiRemap* multiRemap;

#include <algorithm>
#include <filesystem>
#include <sstream>
#include <cctype>
#include <fstream>

std::vector<PoliceVehicleData> PoliceVehicles::vehicles;
std::vector<PoliceVehicleData> PoliceVehicles::helicopters;
std::vector<PoliceVehicleData> PoliceVehicles::transportVehicles;
std::vector<PoliceVehicleData> PoliceVehicles::imlVehicles;
std::map<int, PoliceVehicleData> PoliceVehicles::trunkByModelId;

std::string PoliceVehicles::GetTrunksFolder()
{
    return modData->GetFile("data/police_vehicles/trunks");
}

std::string PoliceVehicles::GetTrunkIniPath(int modelId)
{
    return GetTrunksFolder() + "/" + std::to_string(modelId) + ".ini";
}

std::string PoliceVehicles::GetTransportFolder()
{
    return modData->GetFile("data/police_vehicles/transport_vehicles");
}

std::string PoliceVehicles::GetIMLFolder()
{
    return modData->GetFile("data/police_vehicles/coroner");
}

static void ParseRemaps(IniReaderWriter& ini, const std::string& section, PoliceVehicleData& unit)
{
    unit.remaps.clear();
    std::string remapsStr = ini.Get(section, "remaps", "");
    if (!remapsStr.empty())
    {
        std::stringstream ss(remapsStr);
        std::string part;
        while (std::getline(ss, part, ','))
        {
            while (!part.empty() && (part.front() == ' ' || part.front() == '\t')) part.erase(part.begin());
            while (!part.empty() && (part.back() == ' ' || part.back() == '\t')) part.pop_back();
            if (!part.empty())
                unit.remaps.push_back(part);
        }
    }
    for (int ri = 1; ri <= 16; ri++)
    {
        std::string key = "remap" + std::to_string(ri);
        std::string val = ini.Get(section, key, "");
        if (val.empty() && ri == 1)
            val = ini.Get(section, "remap", "");
        if (val.empty()) continue;
        unit.remaps.push_back(val);
    }
}

// Cada .ini direto na pasta e um veiculo. Formato antigo (<pasta>/<nome>/<legacyIniName>) continua sendo lido,
// menos quando ja existe o <nome>.ini novo (evita viatura duplicada depois de atualizar o mod).
// Retorna pares {caminho sem ".ini", caminho do .ini}, em ordem de nome.
static std::vector<std::pair<std::string, std::string>> ListUnitInis(const std::string& folder, const std::string& legacyIniName)
{
    std::vector<std::pair<std::string, std::string>> units;
    if (!std::filesystem::exists(folder)) return units;

    for (auto& entry : std::filesystem::directory_iterator(folder))
    {
        const auto path = entry.path();
        if (entry.is_regular_file())
        {
            std::string ext = path.extension().string();
            for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
            if (ext == ".ini") units.emplace_back((path.parent_path() / path.stem()).string(), path.string());
        }
        else if (entry.is_directory())
        {
            const std::string legacy = path.string() + "/" + legacyIniName;
            if (std::filesystem::exists(legacy) && !std::filesystem::exists(path.string() + ".ini"))
                units.emplace_back(path.string(), legacy);
        }
    }

    std::sort(units.begin(), units.end());
    return units;
}

void PoliceVehicles::Initialize()
{
    ModData::CreateFolder(modData->GetFile("data"));
    ModData::CreateFolder(modData->GetFile("data/police_vehicles"));
    ModData::CreateFolder(GetTrunksFolder());
    ModData::CreateFolder(GetTransportFolder());
    ModData::CreateFolder(GetIMLFolder());

    LoadVehiclesFromFolder(modData->GetFile("data/police_vehicles/vehicles"), vehicles);
    LoadVehiclesFromFolder(modData->GetFile("data/police_vehicles/helicopters"), helicopters);

    LoadTransportUnits(GetTransportFolder(), transportVehicles);
    EnsureDefaultTransportUnits();

    LoadUnitsFromFolder(GetIMLFolder(), "coroner.ini", "iml", imlVehicles);
    // section can also be "Iml" — LoadUnits tries both via lowercase in reader; write defaults with [iml]
    if (imlVehicles.empty())
        LoadUnitsFromFolder(GetIMLFolder(), "coroner.ini", "Iml", imlVehicles);
    EnsureDefaultIMLUnits();

    LoadTrunksFromFolder(GetTrunksFolder());
    ApplyTrunkDataToUnits();
}

void PoliceVehicles::LoadVehiclesFromFolder(const std::string& folder, std::vector<PoliceVehicleData>& outVector)
{
    outVector.clear();
    for (auto& [unitPath, iniPath] : ListUnitInis(folder, "backup.ini"))
    {
        PoliceVehicleData unit;
        unit.folderPath = unitPath;
        unit.iniPath = iniPath;

        IniReaderWriter ini;
        ini.LoadFromFile(iniPath);

        unit.name = ini.Get("backup", "name", std::filesystem::path(unitPath).filename().string());
        unit.vehicleModelId = ini.GetInt("backup", "vehicle_model_id", -1);
        unit.skinModelId = ini.GetInt("backup", "ped_skin_id", -1);
        unit.occupants = ini.GetInt("backup", "occupants", 1);
        unit.chance = (float)ini.GetDouble("backup", "chance", 1.00);
        if (unit.occupants < 1) unit.occupants = 1;
        if (unit.occupants > 4) unit.occupants = 4;
        ParseRemaps(ini, "backup", unit);

        if (unit.vehicleModelId == -1 || unit.skinModelId == -1)
            continue;

        outVector.push_back(unit);
    }
}

void PoliceVehicles::LoadUnitsFromFolder(const std::string& folder, const std::string& iniFileName,
                                        const std::string& sectionName, std::vector<PoliceVehicleData>& outVector)
{
    outVector.clear();
    for (auto& [unitPath, iniPath] : ListUnitInis(folder, iniFileName))
    {
        PoliceVehicleData unit;
        unit.folderPath = unitPath;
        unit.iniPath = iniPath;

        IniReaderWriter ini;
        ini.LoadFromFile(iniPath);

        unit.name = ini.Get(sectionName, "name", std::filesystem::path(unitPath).filename().string());
        unit.vehicleModelId = ini.GetInt(sectionName, "vehicle_model_id", -1);
        unit.skinModelId = ini.GetInt(sectionName, "ped_skin_id", -1);
        unit.occupants = ini.GetInt(sectionName, "occupants", 2);
        unit.chance = (float)ini.GetDouble(sectionName, "chance", 1.00);
        if (unit.occupants < 1) unit.occupants = 1;
        if (unit.occupants > 4) unit.occupants = 4;
        ParseRemaps(ini, sectionName, unit);

        if (unit.vehicleModelId == -1 || unit.skinModelId == -1)
            continue;

        outVector.push_back(unit);
    }
}

// Viatura pra conduzir: cada .ini direto na pasta transport_vehicles; o nome do botao no menu vem da chave "name" do
// [conduzir] (se faltar, usa o nome do arquivo). Secao do ini: [conduzir]. Compatibilidade: subpastas antigas com transport.ini
// dentro continuam sendo lidas (nome = nome da subpasta).
void PoliceVehicles::LoadTransportUnits(const std::string& folder, std::vector<PoliceVehicleData>& outVector)
{
    outVector.clear();
    if (!std::filesystem::exists(folder))
        return;

    auto loadOne = [&](const std::string& iniPath, const std::string& displayName)
    {
        IniReaderWriter ini;
        ini.LoadFromFile(iniPath);

        PoliceVehicleData unit;
        unit.folderPath = folder;
        // Nome do botao no menu = chave "name" do .ini ([conduzir] name = ...). Sem a chave (ou vazia), usa o nome do arquivo.
        std::string iniName = ini.Get("conduzir", "name", "");
        while (!iniName.empty() && (iniName.front() == ' ' || iniName.front() == '\t')) iniName.erase(iniName.begin());
        while (!iniName.empty() && (iniName.back() == ' ' || iniName.back() == '\t' || iniName.back() == '\r')) iniName.pop_back();
        if (iniName.size() >= 2 && iniName.front() == '"' && iniName.back() == '"') iniName = iniName.substr(1, iniName.size() - 2);
        unit.name = iniName.empty() ? displayName : iniName;
        unit.vehicleModelId = ini.GetInt("conduzir", "vehicle_model_id", -1);
        unit.skinModelId = ini.GetInt("conduzir", "ped_skin_id", -1);
        unit.occupants = ini.GetInt("conduzir", "occupants", 2);
        unit.chance = (float)ini.GetDouble("conduzir", "chance", 1.00);
        if (unit.occupants < 1) unit.occupants = 1;
        if (unit.occupants > 4) unit.occupants = 4;
        ParseRemaps(ini, "conduzir", unit);

        if (unit.vehicleModelId == -1 || unit.skinModelId == -1)
            return;
        outVector.push_back(unit);
    };

    std::vector<std::pair<std::string, std::string>> files; // nome, caminho
    for (auto& entry : std::filesystem::directory_iterator(folder))
    {
        if (entry.is_regular_file())
        {
            auto path = entry.path();
            std::string ext = path.extension().string();
            for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
            if (ext != ".ini") continue;
            files.emplace_back(path.stem().string(), path.string());
        }
        else if (entry.is_directory())
        {
            // formato antigo: pasta/<nome>/transport.ini
            std::string legacy = entry.path().string() + "/transport.ini";
            if (std::filesystem::exists(legacy))
                files.emplace_back(entry.path().filename().string(), legacy);
        }
    }

    // ordem estavel no menu (alfabetica, ignorando maiusculas)
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) {
        std::string x = a.first, y = b.first;
        for (auto& c : x) c = (char)std::tolower((unsigned char)c);
        for (auto& c : y) c = (char)std::tolower((unsigned char)c);
        return x < y;
    });

    for (auto& f : files)
        loadOne(f.second, f.first);

    // ordem do menu: alfabetica pelo nome exibido (name do .ini), ignorando maiusculas
    std::stable_sort(outVector.begin(), outVector.end(), [](const PoliceVehicleData& a, const PoliceVehicleData& b) {
        std::string x = a.name, y = b.name;
        for (auto& c : x) c = (char)std::tolower((unsigned char)c);
        for (auto& c : y) c = (char)std::tolower((unsigned char)c);
        return x < y;
    });
}

void PoliceVehicles::EnsureDefaultTransportUnits()
{
    if (!transportVehicles.empty())
        return;

    // Padrao: 596, 597, 598 — 2 ocupantes skin 280
    struct Def { const char* folder; int model; };
    Def defs[] = { {"Police", 596}, {"PoliceFS", 597}, {"PoliceLS", 598} };

    std::string base = GetTransportFolder();
    for (auto& d : defs)
    {
        std::string iniPath = base + "/" + d.folder + ".ini";
        if (!std::filesystem::exists(iniPath))
        {
            std::ofstream f(iniPath);
            if (f.is_open())
            {
                f << "[conduzir]\n";
                f << "name = " << d.folder << "\n";
                f << "vehicle_model_id = " << d.model << "\n";
                f << "ped_skin_id = 280\n";
                f << "occupants = 2\n";
                f << "remaps =\n";
                f.close();
            }
        }
    }

    LoadTransportUnits(base, transportVehicles);
}

void PoliceVehicles::EnsureDefaultIMLUnits()
{
    if (!imlVehicles.empty())
        return;

    std::string iniPath = GetIMLFolder() + "/S10.ini";
    if (!std::filesystem::exists(iniPath))
    {
        std::ofstream f(iniPath);
        if (f.is_open())
        {
            f << "[iml]\n";
            f << "name = S10 fechada\n";
            f << "vehicle_model_id = 442\n";
            f << "ped_skin_id = 70\n";
            f << "occupants = 2\n";
            f << "remaps =\n";
            f.close();
        }
    }

    LoadUnitsFromFolder(GetIMLFolder(), "coroner.ini", "iml", imlVehicles);
    if (imlVehicles.empty())
        LoadUnitsFromFolder(GetIMLFolder(), "coroner.ini", "Iml", imlVehicles);
}

void PoliceVehicles::LoadTrunksFromFolder(const std::string& folder)
{
    trunkByModelId.clear();
    if (!std::filesystem::exists(folder))
        return;

    for (auto& entry : std::filesystem::directory_iterator(folder))
    {
        if (!entry.is_regular_file())
            continue;
        auto path = entry.path();
        if (path.extension() != ".ini")
            continue;

        std::string stem = path.stem().string();
        bool allDigit = !stem.empty();
        for (char c : stem)
        {
            if (!std::isdigit(static_cast<unsigned char>(c)))
            {
                allDigit = false;
                break;
            }
        }
        if (!allDigit) continue;

        int modelId = 0;
        try { modelId = std::stoi(stem); } catch (...) { continue; }
        if (modelId <= 0) continue;

        IniReaderWriter ini;
        ini.LoadFromFile(path.string());

        PoliceVehicleData data;
        data.vehicleModelId = modelId;
        data.name = "Trunk " + stem;
        data.folderPath = folder;
        data.trunkDisabled = ini.GetBool("trunk", "disabled", false);
        data.trunkOffset = ini.GetCVector("trunk", "offset", CVector(0, -4.00f, 0));
        data.trunkSeatPosition = ini.GetCVector("seat", "position", CVector(0.30f, -2.60f, 0.90f));
        data.trunkSeatRotation = (float)ini.GetInt("seat", "rotation", 0);
        data.trunkInvert = ini.GetBool("seat", "invert", false);
        data.trunkAnim = ini.Get("seat", "anim", "algemadovtr");
        if (data.trunkAnim.empty()) data.trunkAnim = "algemadovtr";
        data.trunkSingleOccupant = ini.GetBool("seat", "single_occupant", false);
        // normaliza 0..360 passo 45
        {
            float r = data.trunkSeatRotation;
            while (r < 0.f) r += 360.f;
            while (r >= 360.f) r -= 360.f;
            int step = (int)((r + 22.5f) / 45.f) * 45;
            if (step >= 360) step = 0;
            data.trunkSeatRotation = (float)step;
        }
        trunkByModelId[modelId] = data;
    }
}

void PoliceVehicles::ApplyTrunkDataToUnits()
{
    auto apply = [](PoliceVehicleData& u) {
        auto it = trunkByModelId.find(u.vehicleModelId);
        if (it == trunkByModelId.end()) return;
        u.trunkDisabled = it->second.trunkDisabled;
        u.trunkOffset = it->second.trunkOffset;
        u.trunkSeatPosition = it->second.trunkSeatPosition;
        u.trunkSeatRotation = it->second.trunkSeatRotation;
        u.trunkInvert = it->second.trunkInvert;
        u.trunkAnim = it->second.trunkAnim;
        u.trunkSingleOccupant = it->second.trunkSingleOccupant;
    };
    for (auto& u : vehicles) apply(u);
    for (auto& u : helicopters) apply(u);
    for (auto& u : transportVehicles) apply(u);
    for (auto& u : imlVehicles) apply(u);
}

void PoliceVehicles::SaveTrunkConfig(int modelId, const PoliceVehicleData& data)
{
    if (modelId <= 0) return;
    std::string folder = GetTrunksFolder();
    ModData::CreateFolder(folder);
    std::string path = GetTrunkIniPath(modelId);

    IniReaderWriter ini;
    ini.SetBool("trunk", "disabled", data.trunkDisabled);
    ini.SetCVector("trunk", "offset", data.trunkOffset);
    ini.SetCVector("seat", "position", data.trunkSeatPosition);
    ini.SetInt("seat", "rotation", (int)data.trunkSeatRotation);
    ini.SetBool("seat", "invert", data.trunkInvert);
    ini.Set("seat", "anim", data.trunkAnim.empty() ? std::string("algemadovtr") : data.trunkAnim);
    ini.SetBool("seat", "single_occupant", data.trunkSingleOccupant);
    ini.SaveToFile(path);

    PoliceVehicleData stored = data;
    stored.vehicleModelId = modelId;
    stored.folderPath = folder;
    trunkByModelId[modelId] = stored;

    auto mirror = [&](std::vector<PoliceVehicleData>& list) {
        for (auto& u : list)
        {
            if (u.vehicleModelId == modelId)
            {
                u.trunkDisabled = data.trunkDisabled;
                u.trunkOffset = data.trunkOffset;
                u.trunkSeatPosition = data.trunkSeatPosition;
                u.trunkSeatRotation = data.trunkSeatRotation;
                u.trunkInvert = data.trunkInvert;
                u.trunkAnim = data.trunkAnim;
                u.trunkSingleOccupant = data.trunkSingleOccupant;
            }
        }
    };
    mirror(vehicles);
    mirror(helicopters);
    mirror(transportVehicles);
    mirror(imlVehicles);
}

bool PoliceVehicles::HasTrunkConfig(int modelId)
{
    if (modelId <= 0) return false;
    return trunkByModelId.find(modelId) != trunkByModelId.end();
}


// V228: remap da viatura (conduzir / reforco / IML). Antes cada spawn so aplicava se o .ini tinha "remaps"; sem isso o carro
// vinha sem remap. Agora: com lista no .ini sorteia um da lista; sem lista usa "random" (igual ao "Aleatorio" do DualPatrol).
void PoliceVehicles::ApplyUnitRemap(int carRef, const std::vector<std::string>& remaps)
{
    if (!multiRemap || carRef <= 0 || !CAR_DEFINED(carRef)) return;

    std::vector<std::string> valid;
    for (auto& r : remaps) if (!r.empty()) valid.push_back(r);

    std::string chosen = "random";
    if (!valid.empty())
        chosen = valid.size() > 1 ? valid[rand() % (int)valid.size()] : valid[0];

    multiRemap->SetVehicleRemap(carRef, chosen);

    // "random": descobre qual remap saiu para reaplicar o MESMO depois
    std::string resolved = chosen;
    if (chosen == "random")
    {
        resolved = multiRemap->GetVehicleRemap(carRef);
        if (resolved == "random") resolved.clear();
    }
    if (resolved.empty()) return;

    const int modelId = GET_CAR_MODEL(carRef);
    for (int delayMs : { 400, 1500 })
    {
        CleoFunctions::AddWaitFunction(delayMs, [carRef, modelId, resolved]() {
            if (!multiRemap || !CAR_DEFINED(carRef)) return;
            if (GET_CAR_MODEL(carRef) != modelId) return;   // handle reaproveitado por outro carro
            if (multiRemap->GetVehicleRemap(carRef) != resolved)
                multiRemap->SetVehicleRemap(carRef, resolved);
        });
    }
}
