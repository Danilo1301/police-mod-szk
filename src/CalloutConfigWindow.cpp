#include "CalloutConfigWindow.h"
#include "NearbyStolenSystem.h"
#include "CleoFunctions.h"
#include "BottomMessage.h"
#include "Callouts.h"
#include "ModData.h"
#include "RadioSounds.h"
#include "ModelLoader.h"

void CalloutConfigWindow::OpenWindow()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_callouts"));

    // Filtro de nivel: 0 = Todas | 1..5 = so aquele nivel
    // Cores: Todas ciano, 1 verde, 2 e 3 amarelo, 4 vermelho, 5 preto
    {
        auto options = window->AddOptions(GetTranslatedText("t_select_callouts"));
        options->AddOption(GetTranslatedText("t_all"), 0);
        options->AddOption(GetTranslatedText("t_level_1"), 1);
        options->AddOption(GetTranslatedText("t_level_2"), 2);
        options->AddOption(GetTranslatedText("t_level_3"), 3); // amarelo (nao roxo)
        options->AddOption(GetTranslatedText("t_level_4"), 4);
        options->AddOption(GetTranslatedText("t_level_5"), 5);

        int idx = CALLOUT_LEVEL_FILTER;
        if (idx < 0) idx = 0;
        if (idx > 5) idx = 5;
        options->SetOptionIndex(idx);

        // So aplica em memoria; grava ao Fechar
        options->onOptionChange->Add([options]() {
            int v = options->GetCurrentOptionValue();
            if (v < 0) v = 0;
            if (v > 5) v = 5;
            CALLOUT_LEVEL_FILTER = v;
        });
    }

    // Intervalo entre ocorrencias — usa o tempo do modo de trabalho atual
    {
        int* intervalPtr = &g_secondsBetweenCallouts;
        std::string intervalLabel = GetTranslatedText("interval_callouts");
        if (g_workMode == 1)
        {
            intervalPtr = &RESCUE_SECONDS_BETWEEN_CALLOUTS;
            intervalLabel = GetTranslatedText("interval_rescue");
        }
        else if (g_workMode == 2)
        {
            intervalPtr = &SCIENCE_SECONDS_BETWEEN_CALLOUTS;
            intervalLabel = GetTranslatedText("interval_scientific");
        }
        else if (g_workMode == 3)
        {
            intervalPtr = &FIRE_SECONDS_BETWEEN_CALLOUTS;
            intervalLabel = GetTranslatedText("interval_fire");
        }

        auto options = window->AddOptions(intervalLabel);
        int selectedIdx = 0;
        int i = 0;
        int currentVal = *intervalPtr;
        // 5 .. 300 de 5 em 5
        for (int v = 5; v <= 300; v += 5)
        {
            options->AddOption(std::to_string(v), v);
            if (v == currentVal) selectedIdx = i;
            i++;
        }
        // Se valor atual nao for multiplo de 5, aproxima e seleciona o mais proximo
        if (currentVal < 5)
        {
            *intervalPtr = 5;
            selectedIdx = 0;
        }
        else if (currentVal > 300)
        {
            *intervalPtr = 300;
            selectedIdx = (300 - 5) / 5;
        }
        else if ((currentVal % 5) != 0)
        {
            int rounded = ((currentVal + 2) / 5) * 5;
            if (rounded < 5) rounded = 5;
            if (rounded > 300) rounded = 300;
            *intervalPtr = rounded;
            selectedIdx = (rounded - 5) / 5;
        }
        options->SetOptionIndex(selectedIdx);

        options->onOptionChange->Add([options, intervalPtr]() {
            int v = options->GetCurrentOptionValue();
            if (v < 5) v = 5;
            if (v > 300) v = 300;
            *intervalPtr = v;
        });
    }

    // Trabalho: botao abre submenu (Policial / Resgate / Cientifica / Bombeiros)
    {
        auto button = window->AddButton(GetTranslatedText("t_choose_service"));
        button->onClick->Add([window]() {
            WAIT(0, [window]() {
                if (window) window->Close();

                auto sub = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_choose_service"));

                auto addMode = [sub](const char* labelKey, int mode, const char* color) {
                    auto b = sub->AddButton(std::string(color) + GetTranslatedText(labelKey));
                    b->onClick->Add([sub, mode]() {
                        g_workMode = mode;
                        g_receiveCalloutTimer = 0;

                        if (mode == 1 || mode == 2 || mode == 3)
                        {
                            RadioSounds::StopCurrent();
                            if (NearbyStolenSystem::IsActive() || NearbyStolenSystem::IsBlockingOtherCallouts())
                                NearbyStolenSystem::ClearActive(true);

                            int player = GetPlayerActor();
                            if (ACTOR_DEFINED(player))
                            {
                                const int stripIds[] = { 30, 31, 25, 26, 27, 29 };
                                for (int wid : stripIds)
                                {
                                    if (PedHasWeaponId(player, wid))
                                        REMOVE_WEAPON_FROM_CHAR(player, wid);
                                }
                                SET_CURRENT_ACTOR_WEAPON(player, 0);
                            }
                        }

                        const std::string msg = GetTranslatedText(
                            (mode == 1) ? "t_rescue" :
                            (mode == 2) ? "t_forensic_police" :
                            (mode == 3) ? "t_firefighters" : "t_officer");
                        BottomMessage::SetMessage(std::string(GetTranslatedText("t_service_label")) + msg, 2500);

                        WAIT(0, [sub]() {
                            if (sub) sub->Close();
                            CalloutConfigWindow::OpenWindow();
                        });
                    });
                };

                addMode("t_officer", 0, "~b~");
                addMode("t_rescue", 1, "~r~");
                addMode("t_forensic_police", 2, "~y~");
                addMode("t_firefighters", 3, "~r~");

                auto back = sub->AddButton("~y~" + GetTranslatedText("close"));
                back->onClick->Add([sub]() {
                    WAIT(0, [sub]() {
                        if (sub) sub->Close();
                        CalloutConfigWindow::OpenWindow();
                    });
                });
            });
        });
    }

    {
        auto button = window->AddButton("~y~" + GetTranslatedText("close"));
        button->onClick->Add([window]() {
            // Salva filtro + intervalo so ao fechar
            modData->SaveSettings();

            // Ao fechar: garante equipamento do modo atual
            int player = GetPlayerActor();
            if (ACTOR_DEFINED(player))
            {
                if (g_workMode == 1 || g_workMode == 2 || g_workMode == 3)
                    RadioSounds::StopCurrent();

                if (g_workMode == 3)
                {
                    const int stripIds[] = { 30, 31, 25, 26, 27, 29 };
                    for (int wid : stripIds)
                    {
                        if (PedHasWeaponId(player, wid))
                            REMOVE_WEAPON_FROM_CHAR(player, wid);
                    }
                    // Weapon 42 = fire extinguisher, model 366 — SEM carregar = BlendAnimation crash
                    ModelLoader::AddModelToLoad(366);
                    ModelLoader::LoadAll([player]() {
                        if (!ACTOR_DEFINED(player)) return;
                        if (!HAS_MODEL_LOADED(366)) return;
                        GIVE_ACTOR_WEAPON(player, 42, 200);
                        SET_CURRENT_ACTOR_WEAPON(player, 42);
                        BottomMessage::SetMessage(GetTranslatedText("t_firefighters_extinguisher_equipped"), 3000);
                    });
                }
                else if (g_workMode == 2)
                {
                    const int stripIds[] = { 30, 31, 25, 26, 27, 29 };
                    for (int wid : stripIds)
                    {
                        if (PedHasWeaponId(player, wid))
                            REMOVE_WEAPON_FROM_CHAR(player, wid);
                    }
                    ModelLoader::AddModelToLoad(367);
                    ModelLoader::LoadAll([player]() {
                        if (ACTOR_DEFINED(player) && HAS_MODEL_LOADED(367))
                        {
                            GIVE_ACTOR_WEAPON(player, 43, 200);
                            SET_CURRENT_ACTOR_WEAPON(player, 43);
                        }
                    });
                    BottomMessage::SetMessage(GetTranslatedText("science_camera_equipped"), 3000);
                }
            }

            const char* label = "Todas";
            switch (CALLOUT_LEVEL_FILTER)
            {
                case 1: label = "Nivel 1"; break;
                case 2: label = "Nivel 2"; break;
                case 3: label = "Nivel 3"; break;
                case 4: label = "Nivel 4"; break;
                case 5: label = "Nivel 5"; break;
                default: label = "Todas"; break;
            }
            const char* workLabel = (g_workMode == 1) ? "Resgate" : ((g_workMode == 2) ? "Policia Cientifica" : ((g_workMode == 3) ? "Bombeiros" : "Policial"));
            BottomMessage::SetMessage(
                std::string("~w~Ocorrencias: ~y~") + label +
                " ~w~| Intervalo: ~y~" + std::to_string(g_secondsBetweenCallouts) + "s" +
                " ~w~| Trabalho: ~y~" + workLabel,
                3000);
            window->Close();
        });
    }
}
