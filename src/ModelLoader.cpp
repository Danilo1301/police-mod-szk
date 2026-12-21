#include "ModelLoader.h"

#include "CleoFunctions.h"

std::vector<int> ModelLoader::modelsToLoad;
std::vector<bool> ModelLoader::modelsAllowAny;
std::function<void()> ModelLoader::onLoadAllCallback;
std::vector<int> ModelLoader::requiredModels;
int ModelLoader::recheckRetries = 0;

bool ModelLoader::IsBusy()
{
    return !modelsToLoad.empty() || (bool)onLoadAllCallback;
}

bool ModelLoader::IsSpecialModel(int id)
{
    // Apenas informativo — com allowAnyPed esses ids SAO permitidos
    static const int specialModels[] = {
        265, 266, 267,
        274, 275, 276, 277, 278, 279,
        288, 289,
        290, 291, 292, 293, 294, 295, 296, 297, 298, 299
    };
    for (int s : specialModels)
    {
        if (s == id) return true;
    }
    return false;
}

bool ModelLoader::IsValidModelId(int modelId, bool allowAnyPed)
{
    // Unico bloqueio absoluto: id invalido
    if (modelId <= 0) return false;
    if (modelId > 999999) return false;
    if (allowAnyPed) return true;
    // Ocorrencias aleatorias: evita especiais perigosos sem intencao
    if (IsSpecialModel(modelId)) return false;
    return true;
}

void ModelLoader::AddModelToLoad(int modelId, bool allowAnyPed)
{
    if (modelId <= 0 || modelId > 999999)
    {
        fileLog->Error("ModelLoader: recusado modelId invalido " + std::to_string(modelId));
        return;
    }

    if (!allowAnyPed && IsSpecialModel(modelId))
    {
        fileLog->Error("ModelLoader: recusado model especial " + std::to_string(modelId) + " (sem allowAnyPed)");
        return;
    }

    if (allowAnyPed && IsSpecialModel(modelId))
        fileLog->Log("ModelLoader: ped/especial " + std::to_string(modelId) + " permitido (apoioP/parceiro/comboio)");

    // Guarda o modelo na lista de "necessarios": o streaming pode descarregar um modelo que ja estava
    // carregado antes do callback criar o ped/carro (ped criado com clump NULL = crash em CCivilianPed).
    {
        bool known = false;
        for (int id : requiredModels) { if (id == modelId) { known = true; break; } }
        if (!known) requiredModels.push_back(modelId);
    }

    if (!HAS_MODEL_LOADED(modelId))
    {
        for (int id : modelsToLoad)
        {
            if (id == modelId) return;
        }
        modelsToLoad.push_back(modelId);
        modelsAllowAny.push_back(allowAnyPed);
    }
}

void ModelLoader::LoadAll(std::function<void()> callback)
{
    onLoadAllCallback = callback;
    LoadNextModel();
}

void ModelLoader::LoadNextModel()
{
    while (!modelsToLoad.empty())
    {
        int front = modelsToLoad.front();
        bool allow = !modelsAllowAny.empty() && modelsAllowAny.front();
        if (IsValidModelId(front, allow))
            break;

        fileLog->Error("ModelLoader: removendo da fila modelId " + std::to_string(front));
        modelsToLoad.erase(modelsToLoad.begin());
        if (!modelsAllowAny.empty())
            modelsAllowAny.erase(modelsAllowAny.begin());
    }

    if (modelsToLoad.empty())
    {
        // Antes de chamar o callback, reconfere TODOS os modelos necessarios. Carregar o modelo B pode
        // ter expulsado o modelo A da memoria de streaming (pior com mods que enchem a memoria).
        if (recheckRetries < 8)
        {
            for (int id : requiredModels)
            {
                if (!HAS_MODEL_LOADED(id))
                {
                    modelsToLoad.push_back(id);
                    modelsAllowAny.push_back(true); // ja passou na validacao ao entrar em requiredModels
                }
            }
            if (!modelsToLoad.empty())
            {
                recheckRetries++;
                fileLog->Log("ModelLoader: modelo descarregado antes do callback, recarregando (tentativa "
                             + std::to_string(recheckRetries) + ")");
                LoadNextModel();
                return;
            }
        }
        else
        {
            fileLog->Error("ModelLoader: modelos continuam descarregados apos 8 tentativas; criacao sera recusada");
        }

        // Copia o lote: depois do callback (que cria os peds/carros) o mod nao precisa mais "segurar" estes
        // modelos. REQUEST_MODEL deixa o modelo marcado como necessario ate um RELEASE_MODEL; o mod nunca
        // chamava, entao os modelos se acumulavam na memoria de streaming (texturas pioram com o tempo).
        std::vector<int> batch = requiredModels;

        requiredModels.clear();
        recheckRetries = 0;
        modelsAllowAny.clear();
        if (onLoadAllCallback)
        {
            auto cb = onLoadAllCallback;
            onLoadAllCallback = nullptr;
            cb();
        }

        for (int id : batch)
        {
            if (id > 0 && !IsSpecialModel(id))
                RELEASE_MODEL(id); // so tira a marca de "necessario"; o jogo so descarrega se precisar de memoria
        }
        return;
    }

    int modelId = modelsToLoad.front();

    if (HAS_MODEL_LOADED(modelId))
    {
        ModelLoaded(modelId);
        return;
    }

    // REQUEST_MODEL e o streaming correto (evita col model incompleto em customs)
    REQUEST_MODEL(modelId);
    LOAD_REQUESTED_MODELS();

    if (HAS_MODEL_LOADED(modelId))
    {
        ModelLoaded(modelId);
        return;
    }

    CleoFunctions::AddWaitForFunction("modelloader_load",
        [modelId]() {
            if (!HAS_MODEL_LOADED(modelId))
            {
                REQUEST_MODEL(modelId);
                LOAD_REQUESTED_MODELS();
            }
            return HAS_MODEL_LOADED(modelId);
        },
        [modelId]() { ModelLoaded(modelId); }
    );
}

void ModelLoader::ModelLoaded(int modelId)
{
    if (!modelsToLoad.empty() && modelsToLoad.front() == modelId)
    {
        modelsToLoad.erase(modelsToLoad.begin());
        if (!modelsAllowAny.empty())
            modelsAllowAny.erase(modelsAllowAny.begin());
    }
    else
    {
        for (size_t i = 0; i < modelsToLoad.size(); )
        {
            if (modelsToLoad[i] == modelId)
            {
                modelsToLoad.erase(modelsToLoad.begin() + (int)i);
                if (i < modelsAllowAny.size())
                    modelsAllowAny.erase(modelsAllowAny.begin() + (int)i);
            }
            else
                ++i;
        }
    }

    LoadNextModel();
}
