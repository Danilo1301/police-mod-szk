#include "Names.h"

std::vector<std::string> g_maleNames;
std::vector<std::string> g_femaleNames;
static std::map<std::string, std::string> g_nameToCode;
static std::vector<std::string> g_allAudioCodes;
static std::string g_lastAudioCode;

void Names::Initialize()
{
    g_maleNames = LoadNamesFromFile(modData->GetFile("/data/names/male.txt"));
    g_femaleNames = LoadNamesFromFile(modData->GetFile("/data/names/female.txt"));
    g_nameToCode.clear();
    g_allAudioCodes.clear();
    g_lastAudioCode.clear();

    for (size_t i = 0; i < g_maleNames.size(); ++i)
    {
        char buf[16];
        snprintf(buf, sizeof(buf), "N%02d", (int)i);
        g_nameToCode[g_maleNames[i]] = buf;
        g_allAudioCodes.push_back(buf);
    }
    int off = (int)g_maleNames.size();
    for (size_t i = 0; i < g_femaleNames.size(); ++i)
    {
        char buf[16];
        snprintf(buf, sizeof(buf), "N%02d", off + (int)i);
        g_nameToCode[g_femaleNames[i]] = buf;
        g_allAudioCodes.push_back(buf);
    }
    // Garante codigos N00..N101 mesmo se txt vazio (para carregar wavs)
    if (g_allAudioCodes.empty())
    {
        for (int i = 0; i <= 101; ++i)
        {
            char buf[16];
            snprintf(buf, sizeof(buf), "N%02d", i);
            g_allAudioCodes.push_back(buf);
        }
    }
}

std::vector<std::string> Names::LoadNamesFromFile(const std::string path)
{
    std::vector<std::string> result;
    std::ifstream file(path);
    if (!file.is_open()) return result;
    std::string line;
    while (std::getline(file, line))
    {
        line.erase(std::remove_if(line.begin(), line.end(),
            [](char c){ return c == '\r' || c == '\n'; }), line.end());
        if (!line.empty()) result.push_back(line);
    }
    return result;
}

std::string Names::GetName(bool male)
{
    g_lastAudioCode.clear();
    if (male)
    {
        if (!g_maleNames.empty())
        {
            int index = rand() % (int)g_maleNames.size();
            char buf[16];
            snprintf(buf, sizeof(buf), "N%02d", index);
            g_lastAudioCode = buf;
            return g_maleNames[index];
        }
        return "Nome Masculino";
    }
    if (!g_femaleNames.empty())
    {
        int index = rand() % (int)g_femaleNames.size();
        int off = (int)g_maleNames.size();
        char buf[16];
        snprintf(buf, sizeof(buf), "N%02d", off + index);
        g_lastAudioCode = buf;
        return g_femaleNames[index];
    }
    return "Nome Feminino";
}

std::string Names::GetLastAudioCode() { return g_lastAudioCode; }

std::string Names::GetAudioCode(const std::string& name)
{
    auto it = g_nameToCode.find(name);
    if (it != g_nameToCode.end()) return it->second;
    std::string t = name;
    while (!t.empty() && (unsigned char)t.back() <= 32) t.pop_back();
    while (!t.empty() && (unsigned char)t.front() <= 32) t.erase(t.begin());
    it = g_nameToCode.find(t);
    if (it != g_nameToCode.end()) return it->second;
    return "";
}

int Names::GetNameAudioCount()
{
    // Sempre pelo menos 102 slots para o loader
    int n = (int)g_allAudioCodes.size();
    return n > 0 ? n : 102;
}

std::string Names::GetAudioCodeByIndex(int index)
{
    if (!g_allAudioCodes.empty())
    {
        if (index < 0 || index >= (int)g_allAudioCodes.size()) return "";
        return g_allAudioCodes[index];
    }
    if (index < 0 || index > 101) return "";
    char buf[16];
    snprintf(buf, sizeof(buf), "N%02d", index);
    return std::string(buf);
}
