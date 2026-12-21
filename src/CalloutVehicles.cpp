#include "CalloutVehicles.h"

#include "ModData.h"
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>

namespace
{
    std::vector<int> s_ids;
    // Fallback = lista antiga hardcoded (g_stolenVehicleIds)
    const int kDefaultIds[] = {405, 414, 440, 456, 461, 522, 482, 496, 499, 507};
    const int kDefaultCount = 10;

    std::string FolderPath()
    {
        return modData->GetFile("data/police_vehicles/vehicles_callout");
    }

    std::string IniPath()
    {
        return FolderPath() + "/vehiclescallouts.ini";
    }

    void EnsureDefaultIni()
    {
        ModData::CreateFolder(modData->GetFile("data"));
        ModData::CreateFolder(modData->GetFile("data/police_vehicles"));
        ModData::CreateFolder(FolderPath());

        const std::string path = IniPath();
        if (std::filesystem::exists(path))
            return;

        std::ofstream out(path);
        if (!out.is_open()) return;

        out << "; IDs de veiculos para ocorrencias (fuga / veiculo roubado localizado etc.)\n";
        out << "; Um ID por linha. Pode apagar, deixar so 1, ou adicionar mais.\n";
        out << "; O mod sorteia 1 aleatorio desta lista no spawn.\n";
        out << "; IDs altos (addons / 19001+) sao suportados se o modelo existir no jogo.\n";
        out << ";\n";
        for (int i = 0; i < kDefaultCount; i++)
            out << kDefaultIds[i] << "\n";
        out.close();
    }

    void LoadFromFile()
    {
        s_ids.clear();
        EnsureDefaultIni();

        std::ifstream in(IniPath());
        if (!in.is_open())
        {
            for (int i = 0; i < kDefaultCount; i++)
                s_ids.push_back(kDefaultIds[i]);
            return;
        }

        std::string line;
        while (std::getline(in, line))
        {
            // trim
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
                line.pop_back();
            size_t start = 0;
            while (start < line.size() && (line[start] == ' ' || line[start] == '\t'))
                start++;
            if (start > 0) line = line.substr(start);
            if (line.empty()) continue;
            if (line[0] == ';' || line[0] == '#') continue;

            try
            {
                int id = std::stoi(line);
                if (id > 0)
                    s_ids.push_back(id);
            }
            catch (...) {}
        }
        in.close();

        if (s_ids.empty())
        {
            for (int i = 0; i < kDefaultCount; i++)
                s_ids.push_back(kDefaultIds[i]);
        }
    }
}

void CalloutVehicles::Initialize()
{
    LoadFromFile();
}

void CalloutVehicles::Reload()
{
    LoadFromFile();
}

int CalloutVehicles::GetRandomVehicleModelId()
{
    if (s_ids.empty())
        LoadFromFile();
    if (s_ids.empty())
        return 405; // ultimo fallback
    if (s_ids.size() == 1)
        return s_ids[0];
    int idx = getRandomNumber(0, (int)s_ids.size() - 1);
    return s_ids[idx];
}

const std::vector<int>& CalloutVehicles::GetAllIds()
{
    if (s_ids.empty())
        LoadFromFile();
    return s_ids;
}
