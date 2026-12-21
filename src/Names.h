#pragma once
#include "pch.h"
class Names {
public:
    static void Initialize();
    static std::vector<std::string> LoadNamesFromFile(std::string file);
    static std::string GetName(bool male);
    static std::string GetAudioCode(const std::string& name);
    static std::string GetLastAudioCode();
    static int GetNameAudioCount();
    static std::string GetAudioCodeByIndex(int index);
};
