#pragma once

#include "pch.h"

class ModelLoader {
private:
    static std::vector<int> modelsToLoad;
    static std::vector<bool> modelsAllowAny;
    static std::function<void()> onLoadAllCallback;
    static std::vector<int> requiredModels; // todos os modelos pedidos desde o ultimo LoadAll (carregados ou nao)
    static int recheckRetries;
public:
    // allowAnyPed=true: carrega QUALQUER ped/modelo id > 0 (parceiros, comboio, backup_peds.ini)
    static void AddModelToLoad(int modelId, bool allowAnyPed = false);
    static void LoadAll(std::function<void()> callback);
    static bool IsSpecialModel(int id);
    static bool IsBusy();   // V228: ha carga de modelo / callback pendente (so um LoadAll pode estar ativo por vez)
    static bool IsValidModelId(int modelId, bool allowAnyPed = false);
private:
    static void LoadNextModel();
    static void ModelLoaded(int modelId);
};
