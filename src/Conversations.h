#pragma once

#include "pch.h"
#include "Ped.h"
#include <vector>
#include <string>

struct ConversationLine
{
    std::string text;
    int durationSec = 3;
    std::string audioName; // nome do grupo em AudioCollection (opcional)
};

struct Conversation
{
    std::string name;
    std::string filePath;
    std::vector<ConversationLine> questions; // P
    std::vector<ConversationLine> responses; // R
};

class Conversations
{
public:
    static void Initialize();
    static void StartRandomConversation(Ped* ped); // V98
    static void LoadConversations();
    static void OpenConversationMenu(Ped* ped);
    static void StartConversation(const Conversation& conv, Ped* ped);

    static std::vector<Conversation> s_conversations;

private:
    static bool s_loaded;

    static std::string GetConversationsFolder();
    static void EnsureFolderAndDefaults();
    static bool ParseConversationFile(const std::string& path, Conversation& out);
};
