#pragma once

#include "pch.h"

struct RadioScreen
{
    mszk::ITexture* texture = nullptr;
};

struct RadioScreenGroup
{
    std::vector<std::pair<std::string, RadioScreen>> screens;
    std::string backToGroupId; // grupo para o qual deve voltar
};

class RadioWindow {
public:
    static ui::Box* MainContainer;
    static ui::Box* ScreenContainer;

    static bool m_cancelServices;

    // Todos os grupos de telas
    static std::map<std::string, RadioScreenGroup> groups;

     // Grupo atualmente ativo
    static std::string currentGroupId;

    static int currentScreenIndex;

    static void Initialize();
    static void Toggle();
    static void UpdateAcceptButton();

    // Adiciona um grupo (opcionalmente com link de "voltar")
    static void AddGroup(const std::string& groupId, const std::string& backTo = "")
    {
        RadioScreenGroup group;
        group.backToGroupId = backTo;
        groups[groupId] = group;
    }

    // Adiciona uma tela dentro de um grupo
    static void AddScreen(const std::string& groupId, const std::string& screenId, const std::string& textureName)
    {
        std::string textureSrc = modData->GetFileFromAssets("radio/screens/" + textureName);
        mszk::ITexture* texture = nullptr;
        // Evita LoadTexture de arquivo inexistente (crash CSprite2d)
        FILE* f = fopen(textureSrc.c_str(), "rb");
        if (f)
        {
            fclose(f);
            texture = ui::LoadTexture(textureSrc);
        }
        auto& group = groups[groupId];
        group.screens.emplace_back(screenId, RadioScreen{ texture });
    }

    // Troca para outro grupo
    static void SwitchToGroup(const std::string& groupId)
    {
        if (groups.find(groupId) == groups.end())
            return;

        currentGroupId = groupId;
        currentScreenIndex = 0;

        // Aqui você poderia atualizar o conteúdo da UI (ex: mudar telas exibidas)

        UpdateScreenContainer();
    }

    // Volta para o grupo anterior
    static void Back()
    {
        if (currentGroupId.empty()) return;

        auto it = groups.find(currentGroupId);
        if (it == groups.end()) return;

        const std::string& backTo = it->second.backToGroupId;
        if (!backTo.empty())
        {
            SwitchToGroup(backTo);
        } else {
            Toggle();
        }
    }

    static void Select()
    {
        auto itGroup = groups.find(currentGroupId);
        if (itGroup == groups.end()) return;

        auto& screens = itGroup->second.screens;
        if (screens.empty()) return;

        if (currentScreenIndex < 0 || currentScreenIndex >= (int)screens.size()) return;

        // Obtém a tela atual
        auto& screenPair = screens[currentScreenIndex];
        const std::string& screenId = screenPair.first;
        //RadioScreen& screen = screenPair.second;

        // Chama callback genérico pra notificar que foi selecionada
        OnSelect(screenId);
    }

    static void OnSelect(std::string id);

    // Acoes de apoio do radio, reaproveitadas pelo computador de bordo (aba APOIO).
    // id: send_qth | call_helicopter | call_backup | call_medic | call_iml | call_firemen
    // Faz so a acao (nao mexe na janela do radio). Devolve false se nada foi pedido (ex.: QTH sem suspeitos).
    static bool RequestSupport(const std::string& id);

     // 👉 Vai para a próxima tela (Right)
    static void NextScreen()
    {
        auto it = groups.find(currentGroupId);
        if (it == groups.end()) return;

        auto& screens = it->second.screens;
        if (screens.empty()) return;

        int n = (int)screens.size();
        int start = currentScreenIndex;
        for (int i = 0; i < n; ++i)
        {
            currentScreenIndex = (currentScreenIndex + 1) % n;
            if (screens[currentScreenIndex].second.texture)
                break;
            // se nenhuma textura valida, volta ao inicio
            if (currentScreenIndex == start)
                break;
        }

        UpdateScreenContainer();
    }

    // 👉 Vai para a tela anterior (Left)
    static void PrevScreen()
    {
        auto it = groups.find(currentGroupId);
        if (it == groups.end()) return;

        auto& screens = it->second.screens;
        if (screens.empty()) return;

        int n = (int)screens.size();
        int start = currentScreenIndex;
        for (int i = 0; i < n; ++i)
        {
            currentScreenIndex = (currentScreenIndex - 1 + n) % n;
            if (screens[currentScreenIndex].second.texture)
                break;
            if (currentScreenIndex == start)
                break;
        }

        UpdateScreenContainer();
    }

    static RadioScreen* GetCurrentScreen()
    {
        auto it = groups.find(currentGroupId);
        if (it == groups.end()) return nullptr;

        auto& screens = it->second.screens;
        if (screens.empty()) return nullptr;

        if (currentScreenIndex < 0 || currentScreenIndex >= (int)screens.size()) return nullptr;

        return &screens[currentScreenIndex].second;
    }

    static void UpdateScreenContainer()
    {
        if(!ScreenContainer) return;

        auto* screen = RadioWindow::GetCurrentScreen();
        if (screen && screen->texture)
        {
            ScreenContainer->SetBackgroundImage(screen->texture);
            ScreenContainer->drawBackground = true;
        }
        else
        {
            // Textura ausente: evita crash / estado invalido no MenuSZK
            ScreenContainer->drawBackground = false;
        }
    }

    static void ToggleRadioAnim(bool state);
    static void ToggleRadioAnimOff(int timeMs);

    // Radio na mao so durante o audio de SOLICITACAO (guincho, viatura pra conduzir, consulta de placa).
    // Begin: sobe o radio (so a pe e com o radio fechado). End: guarda o radio logo apos o audio acabar.
    // Tem trava de seguranca de 15 s caso o audio nunca avise que terminou.
    static void RadioAnimBegin();
    static void RadioAnimEnd();
};