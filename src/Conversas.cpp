#include "Conversas.h"

#include "ModData.h"
#include "BottomMessage.h"
#include "CleoFunctions.h"
#include "Logger.h"
#include "Pullover.h"
#include "Peds.h"
#include "AudioCollection.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <cstdlib>

std::vector<Conversation> Conversas::s_conversations;
bool Conversas::s_loaded = false;

static void TrimInPlace(std::string& s)
{
    while (!s.empty() && (unsigned char)s.front() <= ' ') s.erase(s.begin());
    while (!s.empty() && (unsigned char)s.back() <= ' ') s.pop_back();
}

static bool StartsWithIgnoreCase(const std::string& s, const std::string& prefix)
{
    if (s.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); i++)
    {
        if (std::tolower((unsigned char)s[i]) != std::tolower((unsigned char)prefix[i]))
            return false;
    }
    return true;
}

static bool IsAllDigits(const std::string& s)
{
    if (s.empty()) return false;
    for (unsigned char c : s)
        if (!std::isdigit(c)) return false;
    return true;
}

std::string Conversas::GetConversasFolder()
{
    return modData->GetFile("data/conversations");
}

void Conversas::EnsureFolderAndDefaults()
{
    std::string path = GetConversasFolder();
    try {
        std::filesystem::create_directories(path);
    } catch (...) {}

    // Se ja existir qualquer .ini, nao cria defaults
    try {
        for (auto& e : std::filesystem::directory_iterator(path))
        {
            if (e.is_regular_file() && e.path().extension() == ".ini")
                return;
        }
    } catch (...) {}

    std::string defaultPath = path + "/where_were_you_going.ini";
    std::ofstream f(defaultPath);
    if (f.is_open())
    {
        f << "name = \"Estava indo onde?\"\n\n";
        f << "----\n";
        f << "P = Estava indo onde? = 5\n";
        f << "P = Ta indo para onde? = 5\n";
        f << "P = Vai onde? = 3\n\n";
        f << "----\n";
        f << "R = Estava indo pra casa = 4\n";
        f << "R = Ia no mercado = 3\n";
        f << "R = So passando = 3\n";
        f.close();
        if (fileLog)
            fileLog->Log("Conversas: criado default " + defaultPath);
    }
}

bool Conversas::ParseConversationFile(const std::string& path, Conversation& out)
{
    std::ifstream file(path);
    if (!file.is_open())
        return false;

    out = Conversation();
    out.filePath = path;

    auto fname = std::filesystem::path(path).stem().string();
    out.name = fname;

    std::string line;
    while (std::getline(file, line))
    {
        if (!line.empty() && (unsigned char)line[0] == 0xEF)
            continue;

        TrimInPlace(line);
        if (line.empty()) continue;
        if (line[0] == '#' || line[0] == ';') continue;
        if (line.find("-") == 0)
            continue;

        if (StartsWithIgnoreCase(line, "name"))
        {
            auto eq = line.find("=");
            if (eq != std::string::npos)
            {
                std::string val = line.substr(eq + 1);
                TrimInPlace(val);
                if (!val.empty() && val.front() == '"') val.erase(val.begin());
                if (!val.empty() && val.back() == '"') val.pop_back();
                TrimInPlace(val);
                if (!val.empty())
                    out.name = val;
            }
            continue;
        }

        bool isP = StartsWithIgnoreCase(line, "P");
        bool isR = StartsWithIgnoreCase(line, "R");
        if (!isP && !isR) continue;

        auto eq = line.find("=");
        if (eq == std::string::npos) continue;

        std::string rest = line.substr(eq + 1);
        TrimInPlace(rest);
        if (rest.empty()) continue;

        ConversationLine cl;
        cl.durationSec = 3;
        cl.audioName = "";

        // Formato novo (1.0.4): texto = segundos [= nome_audio]
        // partes separadas por '='
        std::vector<std::string> parts;
        {
            std::string part;
            std::stringstream ss(rest);
            while (std::getline(ss, part, '='))
            {
                TrimInPlace(part);
                if (!part.empty()) parts.push_back(part);
            }
        }

        if (parts.size() >= 2 && IsAllDigits(parts[1]))
        {
            cl.text = parts[0];
            cl.durationSec = std::atoi(parts[1].c_str());
            if (parts.size() >= 3)
                cl.audioName = parts[2];
        }
        else
        {
            // Formato antigo (P&G): "texto segundos" (ultimo token numerico)
            int duration = 3;
            std::string text = rest;
            size_t lastSpace = rest.find_last_of(" \t");
            if (lastSpace != std::string::npos)
            {
                std::string last = rest.substr(lastSpace + 1);
                TrimInPlace(last);
                if (IsAllDigits(last))
                {
                    try {
                        duration = std::stoi(last);
                        text = rest.substr(0, lastSpace);
                        TrimInPlace(text);
                    } catch (...) {}
                }
            }
            cl.text = text;
            cl.durationSec = duration;
        }

        if (cl.durationSec < 1) cl.durationSec = 1;
        if (cl.durationSec > 30) cl.durationSec = 30;
        if (cl.text.empty()) continue;

        if (isP)
        {
            if ((int)out.questions.size() < 20)
                out.questions.push_back(cl);
        }
        else
        {
            if ((int)out.responses.size() < 20)
                out.responses.push_back(cl);
        }
    }

    return !out.questions.empty() || !out.responses.empty();
}

void Conversas::LoadConversations()
{
    s_conversations.clear();
    EnsureFolderAndDefaults();

    std::string path = GetConversasFolder();
    if (!std::filesystem::exists(path))
    {
        s_loaded = true;
        return;
    }

    try {
        for (auto& e : std::filesystem::directory_iterator(path))
        {
            if (!e.is_regular_file()) continue;
            if (e.path().extension() != ".ini") continue;

            Conversation conv;
            if (ParseConversationFile(e.path().string(), conv))
            {
                s_conversations.push_back(conv);
                if (fileLog)
                    fileLog->Log("Conversas: carregada " + conv.name +
                              " (P=" + std::to_string(conv.questions.size()) +
                              " R=" + std::to_string(conv.responses.size()) + ")");
            }
        }
    } catch (...) {}

    std::sort(s_conversations.begin(), s_conversations.end(),
              [](const Conversation& a, const Conversation& b) { return a.name < b.name; });

    s_loaded = true;
    if (fileLog)
        fileLog->Log("Conversas: total carregadas = " + std::to_string(s_conversations.size()));
}

void Conversas::Initialize()
{
    if (!s_loaded)
        LoadConversations();
}

void Conversas::StartConversation(const Conversation& conv, Ped* ped)
{
    if (!ped || !Peds::IsValid(ped))
        return;

    std::string policeMsg = "Ola.";
    int policeDur = 3;
    std::string policeAudio = "";

    if (!conv.questions.empty())
    {
        int idx = getRandomNumber(0, (int)conv.questions.size() - 1);
        policeMsg = conv.questions[idx].text;
        policeDur = conv.questions[idx].durationSec;
        policeAudio = conv.questions[idx].audioName;
    }

    std::string pedMsg = "...";
    int pedDur = 3;
    std::string pedAudio = "";

    if (!conv.responses.empty())
    {
        int idx = getRandomNumber(0, (int)conv.responses.size() - 1);
        pedMsg = conv.responses[idx].text;
        pedDur = conv.responses[idx].durationSec;
        pedAudio = conv.responses[idx].audioName;
    }

    std::string msg1 = "~b~Policial: " + policeMsg;
    std::string msg2 = "~r~Individuo: " + pedMsg;

    // Voz (1.0.4): se tiver nome de grupo de audio valido, toca em sequencia
    AudioVariationGroup* policeGroup = nullptr;
    AudioVariationGroup* pedGroup = nullptr;
    if (!policeAudio.empty())
        policeGroup = AudioCollection::GetGroup(policeAudio);
    if (!pedAudio.empty())
        pedGroup = AudioCollection::GetGroup(pedAudio);

    if (policeGroup != nullptr)
    {
        BottomMessage::ClearMessages();
        BottomMessage::AddMessage(msg1, policeDur * 1000);

        AudioCollection::PlayAsVoice(policeGroup, [pedGroup, msg2, pedDur]() {
            if (pedGroup != nullptr)
            {
                BottomMessage::ClearMessages();
                BottomMessage::AddMessage(msg2, pedDur * 1000);
                AudioCollection::PlayAsVoice(pedGroup);
            }
            else
            {
                BottomMessage::ClearMessages();
                BottomMessage::AddMessage(msg2, pedDur * 1000);
            }
        });
        return;
    }

    if (pedGroup != nullptr)
    {
        BottomMessage::ClearMessages();
        BottomMessage::AddMessage(msg1, policeDur * 1000);
        BottomMessage::AddMessage(msg2, pedDur * 1000);
        AudioCollection::PlayAsVoice(pedGroup);
        return;
    }

    // Sem audio: so texto (comportamento do 1.0.5)
    BottomMessage::ClearMessages();
    BottomMessage::AddMessage(msg1, policeDur * 1000);
    BottomMessage::AddMessage(msg2, pedDur * 1000);
}

void Conversas::OpenConversarMenu(Ped* ped)
{
    if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref))
        return;

    Initialize();

    const int pedRef = ped->ref;

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_talk"));

    if (s_conversations.empty())
    {
        window->AddText(GetTranslatedText("t_no_conversation_found"));
        window->AddText(GetTranslatedText("t_put_ini_files_in"));
        window->AddText("data/conversations/");
    }
    else
    {
        for (const auto& conv : s_conversations)
        {
            Conversation convCopy = conv;
            auto button = window->AddButton(conv.name);
            button->onClick->Add([pedRef, convCopy]() {
                // V98: NAO fecha o menu: toca a conversa e o menu continua aberto para escolher outra fala
                auto p = Peds::GetPed(pedRef);
                if (!p || !Peds::IsValid(p)) return;
                Conversas::StartConversation(convCopy, p);
            });
        }
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_back"));
        button->onClick->Add([window, pedRef]() {
            window->Close();
            auto p = Peds::GetPed(pedRef);
            if (p && Peds::IsValid(p))
                Pullover::OpenPedMenu(p);
        });
    }
}


// V98: usada pela "auto abordagem": escolhe uma conversa aleatoria e toca (sem abrir menu)
void Conversas::StartRandomConversation(Ped* ped)
{
    if (!ped || !Peds::IsValid(ped))
        return;
    Initialize();
    if (s_conversations.empty())
        return;
    int idx = getRandomNumber(0, (int)s_conversations.size() - 1);
    Conversation convCopy = s_conversations[idx];
    StartConversation(convCopy, ped);
}
