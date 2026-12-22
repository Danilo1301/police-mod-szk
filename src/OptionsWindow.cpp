#include "OptionsWindow.h"

#include "DualPatrol.h"
#include "Partners.h"
#include "BottomMessage.h"

void OptionsWindow::OpenWindow()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_backups"), "");

    {
        window->AddButton(GetTranslatedText("t_convoy"), [window]() {
            window->Close();
            DualPatrol::CreateMenu();
        });
    }

    {
        window->AddButton(GetTranslatedText("t_helicopter_backup"), [window]() {
            window->Close();
            DualPatrol::CreateHeliMenu();
        });
    }

    {
        window->AddButton(GetTranslatedText("t_partner_label"), [window]() {
            window->Close();
            Partners::CreateSpawnPartnerMenu();
        });
    }

    {
        window->AddButton("~y~" + GetTranslatedText("close"), [window]() {
            window->Close();
        });
    }
}
