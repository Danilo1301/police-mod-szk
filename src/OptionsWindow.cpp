#include "OptionsWindow.h"

#include "DualPatrol.h"
#include "Partners.h"
#include "BottomMessage.h"

void OptionsWindow::OpenWindow()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_backups"));

    {
        auto button = window->AddButton(GetTranslatedText("t_convoy"));
        button->onClick->Add([window]() {
            window->Close();
            DualPatrol::CreateMenu();
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_helicopter_backup"));
        button->onClick->Add([window]() {
            window->Close();
            DualPatrol::CreateHeliMenu();
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_partner_label"));
        button->onClick->Add([window]() {
            window->Close();
            Partners::CreateSpawnPartnerMenu();
        });
    }

    {
        auto button = window->AddButton("~y~" + GetTranslatedText("close"));
        button->onClick->Add([window]() {
            window->Close();
        });
    }
}
