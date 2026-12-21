#include "PoliceBases.h"
#include "IniReaderWriter.hpp"
#include "MapIcons.h"

std::vector<PoliceBase*> PoliceBases::Bases;
std::string PoliceBases::basesFolderPath;

void PoliceBases::Initialize()
{
    // auto base = new PoliceBase();
    // base->basePosition = CVector(1539.3256, -1688.3606, 13.5469);
    // base->leaveCriminalPosition = CVector(1539.3256, -1688.3606, 13.5469);

    // base->leaveCriminalCheckpoint->position = base->leaveCriminalPosition;

    // Bases.push_back(base);

    LoadBases();
}

void PoliceBases::LoadBases()
{
    std::string basesFolder = modData->GetFile("data/police_stations");
    basesFolderPath = basesFolder;

    // Se a pasta não existir, sair
    if (!std::filesystem::exists(basesFolder))
    {
        return;
    }

    // Lista ordenada (delegacia 1, 2, 3...) para a numeracao do menu ser estavel
    std::vector<std::filesystem::path> files;
    for (auto &entry : std::filesystem::directory_iterator(basesFolder))
    {
        // Aceitar apenas arquivos .ini
        if (!entry.is_regular_file())
            continue;

        auto path = entry.path();
        if (path.extension() != ".ini")
            continue;

        files.push_back(path);
    }
    std::sort(files.begin(), files.end());

    for (auto &path : files)
    {

        // Ler o INI
        IniReaderWriter ini;
        if (!ini.LoadFromFile(path.string()))
        {
            continue;
        }

        auto base = new PoliceBase();
        base->fileName = path.filename().string();
        base->displayName = ini.Get("base", "name", ini.Get("base", "nome", path.stem().string()));
        base->saved = true;
        base->iconFile = ini.Get("base", "icon", "");
        if (!MapIcons::IsSafeName(base->iconFile)) base->iconFile.clear();

        // Ler basePosition
        float px = ini.GetDouble("base", "base_position_x", 0);
        float py = ini.GetDouble("base", "base_position_y", 0);
        float pz = ini.GetDouble("base", "base_position_z", 0);

        base->basePosition = CVector(px, py, pz);

        // Ler leaveCriminalPosition
        float lx = ini.GetDouble("base", "leave_criminal_position_x", 0);
        float ly = ini.GetDouble("base", "leave_criminal_position_y", 0);
        float lz = ini.GetDouble("base", "leave_criminal_position_z", 0);

        base->leaveCriminalPosition = CVector(lx, ly, lz);

        if (base->leaveCriminalCheckpoint)
            base->leaveCriminalCheckpoint->position = base->leaveCriminalPosition;

        {
            float x = ini.GetDouble("base", "get_partner_position_x", 0);
            float y = ini.GetDouble("base", "get_partner_position_y", 0);
            float z = ini.GetDouble("base", "get_partner_position_z", 0);

            base->getPartnerPosition = CVector(x, y, z);

            if (base->getPartnerCheckpoint)
                base->getPartnerCheckpoint->position = base->getPartnerPosition;
        }

       

        Bases.push_back(base);
    }
}

int PoliceBases::GetCount()
{
    return (int)Bases.size();
}

PoliceBase* PoliceBases::GetByIndex(int index)
{
    if (index < 0 || index >= (int)Bases.size()) return nullptr;
    return Bases[index];
}

PoliceBase* PoliceBases::GetOrCreatePending()
{
    // Reaproveita a ultima se ainda nao foi salva (nao cria delegacia vazia repetida)
    if (!Bases.empty() && !Bases.back()->saved)
        return Bases.back();

    if (basesFolderPath.empty())
        basesFolderPath = modData->GetFile("data/police_stations");

    // Nome livre: police_station_N.ini
    int n = (int)Bases.size() + 1;
    std::string name;
    while (true)
    {
        name = "police_station_" + std::to_string(n) + ".ini";
        if (!std::filesystem::exists(basesFolderPath + "/" + name)) break;
        n++;
    }

    auto base = new PoliceBase();
    base->fileName = name;
    base->displayName = GetTranslatedText("t_police_station") + " " + std::to_string(n);
    base->saved = false;
    Bases.push_back(base);
    return base;
}

void PoliceBases::ApplyPositions(PoliceBase* base)
{
    if (!base) return;
    base->SyncCheckpoints();
}

PoliceBase* PoliceBases::FindNearest(CVector from, float radius)
{
    PoliceBase* best = nullptr;
    float bestDist = radius;
    for (auto b : Bases)
    {
        if (!b || !b->saved) continue;
        if (PoliceBase::IsZero(b->basePosition)) continue;
        float dx = b->basePosition.x - from.x;
        float dy = b->basePosition.y - from.y;
        float d = sqrtf(dx * dx + dy * dy);
        if (d <= bestDist)
        {
            bestDist = d;
            best = b;
        }
    }
    return best;
}

void PoliceBases::DeleteBase(PoliceBase* base)
{
    if (!base) return;

    auto it = std::find(Bases.begin(), Bases.end(), base);
    if (it != Bases.end()) Bases.erase(it);

    if (base->saved)
    {
        if (basesFolderPath.empty())
            basesFolderPath = modData->GetFile("data/police_stations");
        std::error_code ec;
        std::filesystem::remove(basesFolderPath + "/" + base->fileName, ec);
    }

    Checkpoints::DestroyCheckpoint(base->leaveCriminalCheckpoint);
    Checkpoints::DestroyCheckpoint(base->getPartnerCheckpoint);
    base->leaveCriminalCheckpoint = nullptr;
    base->getPartnerCheckpoint = nullptr;
    delete base;
}

void PoliceBases::SaveBase(PoliceBase* base)
{
    if (!base) return;

    // Delegacia nova sem nenhuma posicao: nao gera arquivo vazio
    if (!base->saved &&
        PoliceBase::IsZero(base->basePosition) &&
        PoliceBase::IsZero(base->leaveCriminalPosition) &&
        PoliceBase::IsZero(base->getPartnerPosition))
        return;

    if (basesFolderPath.empty())
        basesFolderPath = modData->GetFile("data/police_stations");

    // data/ e data/police_stations/ (mkdir nao e recursivo)
    std::string parent = basesFolderPath;
    while (!parent.empty() && (parent.back() == '/' || parent.back() == '\\')) parent.pop_back();
    auto slash = parent.find_last_of('/');
    if (slash != std::string::npos) ModData::CreateFolder(parent.substr(0, slash));
    ModData::CreateFolder(parent);

    std::string path = parent + "/" + base->fileName;

    IniReaderWriter ini;
    ini.LoadFromFile(path); // mantem chaves extras que ja existam
    if (ini.Get("base", "name", "").empty() && ini.Get("base", "nome", "").empty())
        ini.Set("base", "name", base->displayName); // nome editavel no .ini
    ini.SetCVector("base", "base_position", base->basePosition);
    ini.SetCVector("base", "leave_criminal_position", base->leaveCriminalPosition);
    ini.SetCVector("base", "get_partner_position", base->getPartnerPosition);
    ini.Set("base", "icon", base->iconFile); // vazio = icone padrao

    if (ini.SaveToFile(path))
        base->saved = true;
}

void PoliceBases::Update()
{
    for(auto base : Bases)
    {
        base->Update();
    }
}

void PoliceBases::OnPostDrawRadar()
{
    for(auto base : Bases)
    {
        base->OnPostDrawRadar();
    }
}

void PoliceBases::OnDraw()
{
    for(auto base : Bases)
    {
        base->OnDraw();
    }
}