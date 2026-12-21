#include "Hospital.h"
#include "IniReaderWriter.hpp"
#include "MapIcons.h"

std::vector<HospitalBase*> Hospital::Bases;
std::string Hospital::basesFolderPath;

void Hospital::Initialize()
{
    LoadBases();
}

static CVector ReadVec(IniReaderWriter& ini, const std::string& key)
{
    return CVector((float)ini.GetDouble("Hospital", key + "_x", 0),
                   (float)ini.GetDouble("Hospital", key + "_y", 0),
                   (float)ini.GetDouble("Hospital", key + "_z", 0));
}

void Hospital::LoadBases()
{
    Bases.clear();

    std::string basesFolder = modData->GetFile("data/hospitals");
    basesFolderPath = basesFolder;

    auto addFallback = []() {
        auto base = new HospitalBase();
        base->displayName = "Hospital";
        base->isFallback = true;
        base->basePosition = CVector(1161.61f, -1312.40f, 31.49f);
        base->leavePatientPosition = CVector(1161.61f, -1312.40f, 31.49f);
        base->SyncCheckpoints();
        Bases.push_back(base);
    };

    if (!std::filesystem::exists(basesFolder))
    {
        addFallback();
        return;
    }

    // Lista ordenada (hospital 1, 2, 3...) para a numeracao do menu ser estavel
    std::vector<std::filesystem::path> files;
    for (auto& entry : std::filesystem::directory_iterator(basesFolder))
    {
        if (!entry.is_regular_file())
            continue;
        if (entry.path().extension() != ".ini")
            continue;
        files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());

    for (auto& path : files)
    {
        IniReaderWriter ini;
        if (!ini.LoadFromFile(path.string()))
            continue;

        auto base = new HospitalBase();
        base->fileName = path.filename().string();
        base->displayName = ini.Get("Hospital", "name", ini.Get("Hospital", "nome", path.stem().string()));
        base->saved = true;
        base->iconFile = ini.Get("Hospital", "icon", "");
        if (!MapIcons::IsSafeName(base->iconFile)) base->iconFile.clear();

        base->basePosition = ReadVec(ini, "base_position");

        // "Deixar vitima" (leave_pacient / leave_patient)
        CVector leave = ReadVec(ini, "leave_pacient_position");
        if (HospitalBase::IsZero(leave))
            leave = ReadVec(ini, "leave_patient_position");
        base->leavePatientPosition = leave;

        // Circulo heli/teto (opcional) — leave_pacient_heli_* / leave_patient_heli_* / leave_pacient2_*
        CVector heli = ReadVec(ini, "leave_pacient_heli_position");
        if (HospitalBase::IsZero(heli))
            heli = ReadVec(ini, "leave_patient_heli_position");
        if (HospitalBase::IsZero(heli))
            heli = ReadVec(ini, "leave_pacient2_position");
        base->leavePatientHeliPosition = heli;

        // Se nada estiver configurado, o blip serve de circulo (resolvido em SyncCheckpoints)
        base->SyncCheckpoints();
        Bases.push_back(base);
    }

    if (Bases.empty())
        addFallback();
}

void Hospital::Update()
{
    for (auto base : Bases)
        base->Update();
}

void Hospital::OnPostDrawRadar()
{
    for (auto base : Bases)
        base->OnPostDrawRadar();
}

void Hospital::OnDraw()
{
    for (auto base : Bases)
        base->OnDraw();
}

// ---------------------------------------------------------------------
// Editor (menu de testes > Definir hospital)
// ---------------------------------------------------------------------

int Hospital::GetCount()
{
    return (int)Bases.size();
}

HospitalBase* Hospital::GetByIndex(int index)
{
    if (index < 0 || index >= (int)Bases.size()) return nullptr;
    return Bases[index];
}

HospitalBase* Hospital::GetOrCreatePending()
{
    // Reaproveita o ultimo se ainda nao foi salvo (nao cria hospital vazio repetido)
    if (!Bases.empty() && !Bases.back()->saved && !Bases.back()->isFallback)
        return Bases.back();

    if (basesFolderPath.empty())
        basesFolderPath = modData->GetFile("data/hospitals");

    int n = 1;
    for (auto b : Bases) if (b->saved) n++;
    std::string name;
    while (true)
    {
        name = "hospital_" + std::to_string(n) + ".ini";
        if (!std::filesystem::exists(basesFolderPath + "/" + name)) break;
        n++;
    }

    auto base = new HospitalBase();
    base->fileName = name;
    base->displayName = GetTranslatedText("t_hospital") + " " + std::to_string(n);
    base->saved = false;
    Bases.push_back(base);
    return base;
}

void Hospital::ApplyPositions(HospitalBase* base)
{
    if (!base) return;
    base->SyncCheckpoints();
}

HospitalBase* Hospital::FindNearest(CVector from, float radius)
{
    HospitalBase* best = nullptr;
    float bestDist = radius;
    for (auto b : Bases)
    {
        if (!b || !b->saved) continue;
        if (HospitalBase::IsZero(b->basePosition)) continue;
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

void Hospital::DeleteBase(HospitalBase* base)
{
    if (!base) return;

    auto it = std::find(Bases.begin(), Bases.end(), base);
    if (it != Bases.end()) Bases.erase(it);

    if (base->saved)
    {
        if (basesFolderPath.empty())
            basesFolderPath = modData->GetFile("data/hospitals");
        std::error_code ec;
        std::filesystem::remove(basesFolderPath + "/" + base->fileName, ec);
    }

    Checkpoints::DestroyCheckpoint(base->leavePatientCheckpoint);
    Checkpoints::DestroyCheckpoint(base->leavePatientHeliCheckpoint);
    base->leavePatientCheckpoint = nullptr;
    base->leavePatientHeliCheckpoint = nullptr;
    delete base;
}

void Hospital::SaveBase(HospitalBase* base)
{
    if (!base) return;

    // Hospital novo sem nenhuma posicao: nao gera arquivo vazio
    if (!base->saved &&
        HospitalBase::IsZero(base->basePosition) &&
        HospitalBase::IsZero(base->leavePatientPosition))
        return;

    if (basesFolderPath.empty())
        basesFolderPath = modData->GetFile("data/hospitals");

    // data/ e data/hospitals/ (mkdir nao e recursivo)
    std::string parent = basesFolderPath;
    while (!parent.empty() && (parent.back() == '/' || parent.back() == '\\')) parent.pop_back();
    auto slash = parent.find_last_of('/');
    if (slash != std::string::npos) ModData::CreateFolder(parent.substr(0, slash));
    ModData::CreateFolder(parent);

    std::string path = parent + "/" + base->fileName;

    IniReaderWriter ini;
    ini.LoadFromFile(path); // mantem chaves extras (heli etc.)
    if (ini.Get("Hospital", "name", "").empty() && ini.Get("Hospital", "nome", "").empty())
        ini.Set("Hospital", "name", base->displayName);
    ini.SetCVector("Hospital", "base_position", base->basePosition);
    ini.SetCVector("Hospital", "leave_pacient_position", base->leavePatientPosition);
    // grafia alternativa, se o arquivo ja usava (senao "limpar" nao teria efeito)
    if (!ini.Get("Hospital", "leave_patient_position_x", "").empty())
        ini.SetCVector("Hospital", "leave_patient_position", base->leavePatientPosition);
    ini.Set("Hospital", "icon", base->iconFile); // vazio = icone padrao

    if (ini.SaveToFile(path))
    {
        bool wasSaved = base->saved;
        base->saved = true;

        // Existe hospital de verdade agora: tira o hospital padrao embutido
        if (!wasSaved)
        {
            for (size_t i = 0; i < Bases.size();)
            {
                if (Bases[i]->isFallback)
                {
                    auto fb = Bases[i];
                    Bases.erase(Bases.begin() + i);
                    Checkpoints::DestroyCheckpoint(fb->leavePatientCheckpoint);
                    Checkpoints::DestroyCheckpoint(fb->leavePatientHeliCheckpoint);
                    fb->leavePatientCheckpoint = nullptr;
                    fb->leavePatientHeliCheckpoint = nullptr;
                    delete fb;
                }
                else i++;
            }
        }
    }
}
