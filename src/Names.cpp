#include "Names.h"

std::vector<std::string> g_maleNames;
std::vector<std::string> g_femaleNames;

void Names::Initialize()
{
    g_maleNames = LoadNamesFromFile(modData->GetFile("/data/names/male.txt"));
    g_femaleNames = LoadNamesFromFile(modData->GetFile("/data/names/female.txt"));
}

std::vector<std::string> Names::LoadNamesFromFile(const std::string path)
{
    std::vector<std::string> result;
    std::ifstream file(path);
    if (!file.is_open()) return result;
    std::string line;
    while (std::getline(file, line))
    {
        // Sem espacos/quebras nas pontas: o nome tambem e o nome do .wav
        while (!line.empty() && (unsigned char)line.back() <= 32) line.pop_back();
        while (!line.empty() && (unsigned char)line.front() <= 32) line.erase(line.begin());
        if (!line.empty()) result.push_back(line);
    }
    return result;
}

std::string Names::GetName(bool male)
{
    const std::vector<std::string>& names = male ? g_maleNames : g_femaleNames;
    if (!names.empty())
        return names[rand() % (int)names.size()];
    return male ? "Nome Masculino" : "Nome Feminino";
}

std::vector<std::string> Names::GetAllNames()
{
    std::vector<std::string> result = g_maleNames;
    result.insert(result.end(), g_femaleNames.begin(), g_femaleNames.end());
    return result;
}
