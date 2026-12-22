#pragma once

#include "pch.h"
#include <map>
#include <vector>
#include <string>
#include <algorithm>
#include <filesystem>

// Icones de mapa escolhiveis (assets/map/*.png) para delegacia, hospital e posto.
namespace MapIcons
{
    inline bool IsSafeName(const std::string& n)
    {
        if (n.empty()) return false;
        if (n.find('/') != std::string::npos || n.find('\\') != std::string::npos) return false;
        if (n.find("..") != std::string::npos) return false;
        if (n.size() < 5) return false;
        std::string ext = n.substr(n.size() - 4);
        for (auto& c : ext) c = (char)tolower((unsigned char)c);
        return ext == ".png";
    }

    // Todos os .png de assets/map (ordenado)
    inline std::vector<std::string> List()
    {
        std::vector<std::string> out;
        std::error_code ec;
        std::string folder = modData->GetFileFromAssets("map");
        if (!std::filesystem::exists(folder, ec)) return out;
        for (auto& entry : std::filesystem::directory_iterator(folder, ec))
        {
            if (!entry.is_regular_file()) continue;
            std::string name = entry.path().filename().string();
            if (IsSafeName(name)) out.push_back(name);
        }
        std::sort(out.begin(), out.end());
        return out;
    }

    // Textura do icone escolhido; se vazio/invalido/nao carregar, devolve a padrao.
    inline mszk::ITexture* Get(const std::string& file, mszk::ITexture* defaultTex)
    {
        if (!IsSafeName(file)) return defaultTex;
        static std::map<std::string, mszk::ITexture*> cache;
        auto it = cache.find(file);
        if (it != cache.end()) return it->second ? it->second : defaultTex;

        mszk::ITexture* tex = nullptr;
        std::error_code ec;
        std::string path = modData->GetFileFromAssets("map/" + file);
        if (menuSZK && std::filesystem::exists(path, ec))
            tex = ui::LoadTexture(path);
        cache[file] = tex;
        return tex ? tex : defaultTex;
    }
}
