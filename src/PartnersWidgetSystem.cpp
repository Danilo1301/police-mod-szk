#include "PartnersWidgetSystem.h"
#include "Partners.h"
#include "Peds.h"
#include "Ped.h"
#include "DualPatrol.h"
#include "WidgetUIGlobals.h"
#include "IniReaderWriter.hpp"
#include "ModData.h"
#include "TestWindow.h"
#include "BottomMessage.h"
#include "Logger.h"
#include "CleoFunctions.h"
#include "pch.h"
#include <filesystem>
#include <chrono>
#include <vector>

extern bool g_partnersWaiting;

namespace
{
    bool s_widgetInvisible = false;
    bool s_showMessages = false; // padrao OFF
    float s_x = 1700.f, s_y = 90.f, s_size = 150.f;
    int s_menuStep = 10;
    IWidget* s_widget = nullptr;
    bool s_visible = false;
    float s_wheelX = -99999.f, s_wheelY = 90.f, s_wheelSize = 150.f;   // V138: -99999 = automatico (a esquerda do seguir)
    bool s_wheelInvisible = false;
    IWidget* s_wheelWidget = nullptr;           // V137: widget volante (a esquerda do parar/seguir)
    std::vector<long long> s_driverReleaseClicks; // V137: cliques no seguir (fora da viatura) para o motorista parado descer

    // Extras (menu de teste): parceiro sair da MINHA viatura por cliques no widget
    bool s_exitEnabled = false;        // chave "Parceiro sair da viatura"
    int  s_exitClicks = 2;             // 2 a 5
    int  s_exitWindowMs = 1000;        // 500 / 1000 / 1500 / 2000
    bool s_exitApproach = false;       // "Chegar perto do individuo" (padrao desativado)
    std::vector<long long> s_exitClickTimes;

    long long NowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    std::string ExtraIniPath() { return modData->GetFile("settingsextra.ini"); }

    bool HasPartners()
    {
        auto& v = Partners::GetPartners();
        for (auto* p : v)
        {
            if (p && Peds::IsValid(p) && ACTOR_DEFINED(p->ref))
                return true;
        }
        int player = GET_PLAYER_ACTOR(0);
        int group = GET_PLAYER_GROUP(0);
        if (group > 0)
        {
            for (int slot = 0; slot < 8; ++slot)
            {
                int member = GET_GROUP_MEMBER(group, slot);
                if (member > 0 && member != player && ACTOR_DEFINED(member))
                    return true;
            }
        }
        if (DualPatrol::HasAnyUnit())
            return true;
        return false;
    }

    void DestroyWidget()
    {
        if (s_widget) { s_widget->Close(); s_widget = nullptr; }
        if (s_wheelWidget) { s_wheelWidget->Close(); s_wheelWidget = nullptr; }
        s_visible = false;
    }

    // V137: o widget volante so aparece com "Atribuir motorista" ligado (P2/P3/P4)
    bool WantWheel()
    {
        return g_partnerWheelWidgetEnabled && g_partnerDriverRole >= 2 && g_partnerDriverRole <= 4;   // V161: opcao Widget volante
    }

    void Msg(const std::string& text)
    {
        if (s_showMessages)
            BottomMessage::SetMessage(text, 2000);
    }

    // V159: 2 cliques rapidos no seguir (eu a pe) com a opcao "motorista entra na viatura" ligada:
    //  - motorista a pe        -> ele vai para a viatura do radio (ou a mais perto, ate 10 m)
    //  - motorista ja na/indo para a viatura (esperando) -> V161: o MOTORISTA SAI da viatura e volta ao grupo (so ele; eu nao entro)
    // O 1o clique segue o comportamento normal (esperar/seguir); no 2o desfaz esse efeito e executa a acao.
    std::vector<long long> s_dcClicks;
    bool s_dcPrevWaiting = false;

    bool HandleDriverEnterDoubleClick()
    {
        // V170: sempre ativo (antes dependia da opcao do menu, que vinha OFF; o motorista so entra por 2 cliques no seguir ou pelo volante)
        const int pl = GET_PLAYER_ACTOR(0);
        if (pl <= 0 || !ACTOR_DEFINED(pl) || IS_CHAR_IN_ANY_CAR(pl)) { s_dcClicks.clear(); return false; }
        const bool parked = Partners::HasParkedDriver();
        const bool onFoot = Partners::HasDriverOnFoot();
        if (!parked && !onFoot) { s_dcClicks.clear(); return false; }

        const long long now = NowMs();
        if (s_dcClicks.empty() || now - s_dcClicks.back() > g_partnerDoubleClickMs)   // V213: tempo configuravel (padrao 500 ms)
        {
            s_dcClicks.clear();
            s_dcPrevWaiting = g_partnersWaiting;     // estado antes do 1o clique (para desfazer no 2o)
        }
        s_dcClicks.push_back(now);
        if (s_dcClicks.size() < 2) return false;     // 1o clique: comportamento normal
        s_dcClicks.clear();

        if (g_partnersWaiting != s_dcPrevWaiting)    // desfaz o esperar/seguir do 1o clique
        {
            if (s_dcPrevWaiting) Partners::MakePartnersWait();
            else Partners::MakePartnersFollow();
            g_partnersWaiting = s_dcPrevWaiting;
        }
        if (parked) Partners::ReleaseParkedDriver();   // V161: so o motorista sai (desce e volta ao grupo)
        else Partners::SendDriverToRadioVehicle();
        return true;
    }
}

void PartnersWidgetSystem::LoadSettings()
{
    IniReaderWriter ini;
    if (std::filesystem::exists(ExtraIniPath()) && ini.LoadFromFile(ExtraIniPath()))
    {
        s_widgetInvisible = ini.GetInt("partners_widget", "widget_invisible", 0) != 0;
        s_showMessages = ini.GetInt("partners_widget", "show_messages", 0) != 0;
        s_x = (float)ini.GetDouble("partners_widget", "widget_x", 1700.0);
        s_y = (float)ini.GetDouble("partners_widget", "widget_y", 90.0);
        s_size = (float)ini.GetDouble("partners_widget", "widget_size", 150.0);
        s_menuStep = ini.GetInt("partners_widget", "menu_step", 10);
        s_wheelX = (float)ini.GetDouble("partners_widget", "wheel_x", -99999.0);
        s_wheelY = (float)ini.GetDouble("partners_widget", "wheel_y", s_y);
        s_wheelSize = (float)ini.GetDouble("partners_widget", "wheel_size", s_size);
        s_wheelInvisible = ini.GetInt("partners_widget", "wheel_invisible", 0) != 0;
        if (s_wheelSize < 40.f) s_wheelSize = 40.f;
        if (s_wheelSize > 400.f) s_wheelSize = 400.f;
        s_exitEnabled = ini.GetInt("partners_widget", "exit_enabled", 0) != 0;
        s_exitClicks = ini.GetInt("partners_widget", "exit_clicks", 2);
        if (s_exitClicks < 2) s_exitClicks = 2;
        if (s_exitClicks > 5) s_exitClicks = 5;
        s_exitWindowMs = ini.GetInt("partners_widget", "exit_window_ms", 1000);
        if (s_exitWindowMs != 500 && s_exitWindowMs != 1000 && s_exitWindowMs != 1500 && s_exitWindowMs != 2000)
            s_exitWindowMs = 1000;
        s_exitApproach = ini.GetInt("partners_widget", "exit_approach", 0) != 0;
        PARTNER_APPROACH_DIST_CM = ini.GetInt("partners_widget", "approach_dist_cm", 100);
        if (PARTNER_APPROACH_DIST_CM < 50) PARTNER_APPROACH_DIST_CM = 50;
        if (PARTNER_APPROACH_DIST_CM > 300) PARTNER_APPROACH_DIST_CM = 300;
        PARTNER_APPROACH_DIST_CM = (PARTNER_APPROACH_DIST_CM / 50) * 50;
        PARTNER_APPROACH_AIM_MODE = ini.GetInt("partners_widget", "approach_aim_mode", 0);
        if (PARTNER_APPROACH_AIM_MODE < 0 || PARTNER_APPROACH_AIM_MODE > 1) PARTNER_APPROACH_AIM_MODE = 0;
        if (s_menuStep < 1) s_menuStep = 1;
        if (s_size < 40.f) s_size = 40.f;
        if (s_size > 400.f) s_size = 400.f;
    }
}

void PartnersWidgetSystem::SaveSettings()
{
    IniReaderWriter ini;
    if (std::filesystem::exists(ExtraIniPath()))
        ini.LoadFromFile(ExtraIniPath());
    ini.SetInt("partners_widget", "widget_invisible", s_widgetInvisible ? 1 : 0);
    ini.SetInt("partners_widget", "show_messages", s_showMessages ? 1 : 0);
    ini.Set("partners_widget", "widget_x", std::to_string((int)s_x));
    ini.Set("partners_widget", "widget_y", std::to_string((int)s_y));
    ini.Set("partners_widget", "widget_size", std::to_string((int)s_size));
    ini.SetInt("partners_widget", "menu_step", s_menuStep);
    ini.Set("partners_widget", "wheel_x", std::to_string((int)s_wheelX));
    ini.Set("partners_widget", "wheel_y", std::to_string((int)s_wheelY));
    ini.Set("partners_widget", "wheel_size", std::to_string((int)s_wheelSize));
    ini.SetInt("partners_widget", "wheel_invisible", s_wheelInvisible ? 1 : 0);
    ini.SetInt("partners_widget", "exit_enabled", s_exitEnabled ? 1 : 0);
    ini.SetInt("partners_widget", "exit_clicks", s_exitClicks);
    ini.SetInt("partners_widget", "exit_window_ms", s_exitWindowMs);
    ini.SetInt("partners_widget", "exit_approach", s_exitApproach ? 1 : 0);
    ini.SetInt("partners_widget", "approach_dist_cm", PARTNER_APPROACH_DIST_CM);
    ini.SetInt("partners_widget", "approach_aim_mode", PARTNER_APPROACH_AIM_MODE);
    ini.SaveToFile(ExtraIniPath());
}

void PartnersWidgetSystem::Initialize()
{
    LoadSettings();
    SaveSettings();
}

void PartnersWidgetSystem::OnPlayerReady()
{
    LoadSettings();
    RecreateWidget();
}

void PartnersWidgetSystem::RecreateWidget()
{
    DestroyWidget();
    if (!menuSZK) return;
    if (!HasPartners()) return;

    std::string bg = modData->GetFileFromMenuSZK("assets/widget_background1.png");
    std::string icon = modData->GetFile("assets/widgets/widget_pullover.png");

    // Invisivel mas clicavel (textura transparente se existir)
    if (s_widgetInvisible)
    {
        std::string inv = modData->GetFile("assets/widgets/widget_invisible.png");
        if (std::filesystem::exists(inv))
        {
            bg = inv;
            icon = inv;
        }
    }

    s_widget = menuSZK->CreateWidget((int)s_x, (int)s_y, (int)s_size, bg, icon);
    if (!s_widget) return;

    s_widget->onClick->Add([]() {
        if (WidgetUIGlobals::dragMode) return;
        if (!HasPartners()) return;

        // V159: 2 cliques = motorista entra na viatura / eu entro de passageiro (so com a opcao ligada)
        if (HandleDriverEnterDoubleClick()) return;

        // V137 (experimental "ficar na viatura"): com o motorista parado/esperando na viatura e eu FORA dela, 2 cliques rapidos
        // no widget de seguir = ele desce e passa a me seguir (e os outros parceiros tambem seguem)
        {
            const int plc = GET_PLAYER_ACTOR(0);
            if (plc > 0 && ACTOR_DEFINED(plc) && !IS_CHAR_IN_ANY_CAR(plc) && Partners::HasParkedDriver())
            {
                const long long nowC = NowMs();
                s_driverReleaseClicks.push_back(nowC);
                while (!s_driverReleaseClicks.empty() && nowC - s_driverReleaseClicks.front() > g_partnerDoubleClickMs)   // V213
                    s_driverReleaseClicks.erase(s_driverReleaseClicks.begin());
                if (s_driverReleaseClicks.size() >= 2)
                {
                    s_driverReleaseClicks.clear();
                    Partners::MakePartnersFollow();      // antes: o motorista ainda conta como "dirigindo" e nao e mexido por aqui
                    g_partnersWaiting = false;
                    Partners::ReleaseParkedDriver();     // ele desce pela porta e volta ao grupo
                    Msg(GetTranslatedText("t_partners_following"));
                    return;
                }
            }
            else
                s_driverReleaseClicks.clear();
        }

        // Parceiro sair da viatura: N cliques dentro do tempo (so com o jogador DENTRO da viatura, com parceiro nela)
        if (s_exitEnabled)
        {
            int pl0 = GET_PLAYER_ACTOR(0);
            if (pl0 > 0 && ACTOR_DEFINED(pl0) && IS_CHAR_IN_ANY_CAR(pl0))
            {
                long long now = NowMs();
                s_exitClickTimes.push_back(now);
                while (!s_exitClickTimes.empty() && now - s_exitClickTimes.front() > s_exitWindowMs)
                    s_exitClickTimes.erase(s_exitClickTimes.begin());
                if ((int)s_exitClickTimes.size() >= s_exitClicks)
                {
                    s_exitClickTimes.clear();
                    if (Partners::ExitPlayerVehicle(s_exitApproach))
                    {
                        Msg(GetTranslatedText("t_partners_waiting"));
                        return;
                    }
                }
            }
            else
                s_exitClickTimes.clear();
        }

        // Jogador dentro do veiculo: a maozinha so serve para o DualPatrol (motorista da viatura de apoio) e para
        // parceiro a pe. Parceiros dentro da viatura nao fazem nada. Sem ninguem a pe e sem DualPatrol: nao faz nada.
        {
            int pl = GET_PLAYER_ACTOR(0);
            if (pl > 0 && ACTOR_DEFINED(pl) && IS_CHAR_IN_ANY_CAR(pl))
            {
                bool anyOnFoot = false;
                for (auto* p : Partners::GetPartners())
                {
                    if (p && Peds::IsValid(p) && ACTOR_DEFINED(p->ref) && !IS_CHAR_IN_ANY_CAR(p->ref)) { anyOnFoot = true; break; }
                }
                if (!anyOnFoot && !DualPatrol::HasAnyUnit()) return;
            }
        }
        if (!g_partnersWaiting)
        {
            Partners::MakePartnersWait();
            g_partnersWaiting = true;
            Msg(GetTranslatedText("t_partners_waiting"));
        }
        else
        {
            Partners::MakePartnersFollow();
            g_partnersWaiting = false;
            Msg(GetTranslatedText("t_partners_following"));
        }
    });
    s_visible = true;

    // V137: widget VOLANTE, do lado esquerdo do parar/seguir. Chama o motorista para a minha ultima viatura (ou a mais perto)
    if (WantWheel())
    {
        std::string wbg = bg;
        std::string wicon = modData->GetFile("assets/widgets/widget_wheel.png");
        if (!std::filesystem::exists(wicon)) wicon = icon;   // sem o PNG: usa o mesmo icone (nao quebra)
        if (s_wheelInvisible)
        {
            std::string inv = modData->GetFile("assets/widgets/widget_invisible.png");
            if (std::filesystem::exists(inv)) { wbg = inv; wicon = inv; }
        }
        const float wx = (s_wheelX < -90000.f) ? (s_x - s_wheelSize - 12.f) : s_wheelX;
        s_wheelWidget = menuSZK->CreateWidget((int)wx, (int)s_wheelY, (int)s_wheelSize, wbg, wicon);
        if (s_wheelWidget)
        {
            {
                const int plW = GET_PLAYER_ACTOR(0);
                if (plW > 0 && ACTOR_DEFINED(plW) && IS_CHAR_IN_ANY_CAR(plW)) s_wheelWidget->visible = false;   // V159
            }
            s_wheelWidget->onClick->Add([]() {
                if (WidgetUIGlobals::dragMode) return;
                if (!g_partnerWheelWidgetEnabled) return;   // V161: desativado
                Partners::SendDriverToVehicle();
            });
        }
    }
}

void PartnersWidgetSystem::Update(float)
{
    // V159: dentro de qualquer veiculo o widget volante (parceiro dirigindo) fica escondido; a pe volta a aparecer
    if (s_wheelWidget)
    {
        static long long s_lastVisCheck = 0;
        const long long nowV = NowMs();
        if (nowV - s_lastVisCheck >= 150)
        {
            s_lastVisCheck = nowV;
            const int plV = GET_PLAYER_ACTOR(0);
            const bool inCar = plV > 0 && ACTOR_DEFINED(plV) && IS_CHAR_IN_ANY_CAR(plV);
            s_wheelWidget->visible = !inCar;
        }
    }
    // Anti-pisca: o widget (icone de abordagem/"maozinha") era destruido e recriado toda vez que
    // HasPartners() oscilava (parceiro entrando/saindo da viatura, grupo do jogo, DualPatrol) e quando
    // o widget volante falhava ao criar (recriava tudo a cada 2 s). Agora:
    //  - so some depois de 1,5 s SEM parceiros (estavel);
    //  - recriar so no maximo a cada 2 s;
    //  - se o widget volante nao pode ser criado, desiste ate a opcao mudar.
    static long long s_noPartnersSince = 0;
    static long long s_lastCreateTry = 0;
    static bool s_lastWantWheel = false;
    static bool s_wheelGaveUp = false;
    const long long now = NowMs();

    const bool wantWheel = WantWheel();
    if (wantWheel != s_lastWantWheel) { s_lastWantWheel = wantWheel; s_wheelGaveUp = false; }

    const bool need = HasPartners();
    if (need) s_noPartnersSince = 0;

    if (need && !s_visible)
    {
        if (now - s_lastCreateTry >= 2000)
        {
            s_lastCreateTry = now;
            fileLog->Log("PartnersWidgetSystem: criando widget de parceiros");
            RecreateWidget();
        }
    }
    else if (!need && s_visible)
    {
        if (s_noPartnersSince == 0) s_noPartnersSince = now;
        if (now - s_noPartnersSince >= 1500)
        {
            s_noPartnersSince = 0;
            fileLog->Log("PartnersWidgetSystem: sem parceiros ha 1,5 s, removendo widget");
            DestroyWidget();
        }
    }
    else if (need && s_visible && !s_wheelGaveUp && (wantWheel != (s_wheelWidget != nullptr)))
    {
        // V137: mudei "Atribuir motorista" no menu: mostra/esconde o widget volante (no maximo a cada 2 s)
        if (now - s_lastCreateTry >= 2000)
        {
            s_lastCreateTry = now;
            RecreateWidget();
            if (wantWheel != (s_wheelWidget != nullptr))
            {
                s_wheelGaveUp = true;   // nao conseguiu criar: nao fica recriando (isso fazia o widget piscar)
                fileLog->Log("PartnersWidgetSystem: widget volante nao foi criado, nao vou recriar de novo");
            }
        }
    }
}

void PartnersWidgetSystem::OpenTestPartnersMenu()
{
    LoadSettings();
    auto window = menuSZK->CreateWindow(
        g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_test_partners"));

    {
        auto b = window->AddButton(GetTranslatedText("t_test_partners_widget"));
        b->onClick->Add([window]() {
            window->Close();
            PartnersWidgetSystem::OpenConfigMenu();
        });
    }
    {
        auto b = window->AddButton(GetTranslatedText("t_test_partners_extras"));
        b->onClick->Add([window]() {
            window->Close();
            PartnersWidgetSystem::OpenExtrasMenu();
        });
    }
    {
        auto back = window->AddButton("~y~" + GetTranslatedText("close"));
        back->onClick->Add([window]() {
            SaveSettings();
            window->Close();
        });
    }
}

void PartnersWidgetSystem::OpenExtrasMenu()
{
    LoadSettings();
    auto window = menuSZK->CreateWindow(
        g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_partner_exit_title"));

    {
        static int on = 0;
        on = s_exitEnabled ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_partner_exit_toggle"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(on);
        opt->onOptionChange->Add([opt]() {
            s_exitEnabled = opt->GetCurrentOptionValue() == 1;
            s_exitClickTimes.clear();
            SaveSettings();
        });
    }
    {
        auto opt = window->AddOptions(GetTranslatedText("t_partner_exit_clicks"));
        for (int c = 2; c <= 5; c++) opt->AddOption(std::to_string(c), c);
        opt->SetOptionIndex(s_exitClicks - 2);
        opt->onOptionChange->Add([opt]() {
            int v = opt->GetCurrentOptionValue();
            if (v < 2) v = 2;
            if (v > 5) v = 5;
            s_exitClicks = v;
            s_exitClickTimes.clear();
            SaveSettings();
        });
    }
    {
        auto opt = window->AddOptions(GetTranslatedText("t_partner_exit_window"));
        opt->AddOption("500", 500);
        opt->AddOption("1000", 1000);
        opt->AddOption("1500", 1500);
        opt->AddOption("2000", 2000);
        int idx = (s_exitWindowMs - 500) / 500;
        if (idx < 0) idx = 0;
        if (idx > 3) idx = 3;
        opt->SetOptionIndex(idx);
        opt->onOptionChange->Add([opt]() {
            int v = opt->GetCurrentOptionValue();
            if (v == 500 || v == 1000 || v == 1500 || v == 2000) s_exitWindowMs = v;
            s_exitClickTimes.clear();
            SaveSettings();
        });
    }
    {
        auto opt = window->AddOptions(GetTranslatedText("t_partner_approach_dist"));
        for (int c = 50; c <= 300; c += 50) opt->AddOption(std::to_string(c) + " cm", c);
        opt->SetOptionIndex(PARTNER_APPROACH_DIST_CM / 50 - 1);
        opt->onOptionChange->Add([opt]() {
            int v = opt->GetCurrentOptionValue();
            if (v < 50) v = 50;
            if (v > 300) v = 300;
            PARTNER_APPROACH_DIST_CM = (v / 50) * 50;
            SaveSettings();
        });
    }
    {
        auto opt = window->AddOptions(GetTranslatedText("t_partner_aim_mode"));
        opt->AddOption(GetTranslatedText("t_partner_aim_off"), 0);
        opt->AddOption(GetTranslatedText("t_partner_aim_one"), 1);
        opt->SetOptionIndex(PARTNER_APPROACH_AIM_MODE);
        opt->onOptionChange->Add([opt]() {
            int v = opt->GetCurrentOptionValue();
            PARTNER_APPROACH_AIM_MODE = (v < 0 || v > 1) ? 0 : v;
            SaveSettings();
        });
    }
    {
        auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
        back->onClick->Add([window]() {
            SaveSettings();
            window->Close();
            PartnersWidgetSystem::OpenTestPartnersMenu();
        });
    }
}

void PartnersWidgetSystem::OpenConfigMenu()
{
    LoadSettings();
    auto window = menuSZK->CreateWindow(
        g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_partners_widget_title"));

    auto stepApply = [](int* value, int* last) {
        int step = s_menuStep;
        if (step < 1) step = 1;
        int cur = *value;
        if (cur == *last + 1) *value = *last + step;
        else if (cur == *last - 1) *value = *last - step;
        *last = *value;
    };

    {
        static int inv = 0;
        inv = s_widgetInvisible ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_partners_widget_invisible"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(inv);
        opt->onOptionChange->Add([opt]() {
            s_widgetInvisible = opt->GetCurrentOptionValue() == 1;
            SaveSettings();
            RecreateWidget();
        });
    }
    {
        static int msg = 0;
        msg = s_showMessages ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_partners_show_messages"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(msg);
        opt->onOptionChange->Add([opt]() {
            s_showMessages = opt->GetCurrentOptionValue() == 1;
            SaveSettings();
        });
    }
    {
        static int step = 10, lastStep = 10;
        step = s_menuStep; lastStep = step;
        auto is = window->AddIntRange(GetTranslatedText("t_partners_step"), &step, 1, 100);
        is->addBy = 1;
        is->onOptionChange->Add([stepApply]() {
            // passo do passo: 1,5,10...
            static int last = 10;
            int cur = step;
            if (cur != last)
            {
                if (cur > last) {
                    if (last < 5) step = 5;
                    else if (last < 10) step = 10;
                    else if (last < 20) step = 20;
                    else if (last < 50) step = 50;
                    else step = 100;
                } else {
                    if (last > 50) step = 50;
                    else if (last > 20) step = 20;
                    else if (last > 10) step = 10;
                    else if (last > 5) step = 5;
                    else step = 1;
                }
                last = step;
                s_menuStep = step;
                SaveSettings();
            }
        });
    }
    {
        static int x, y, sz, lx, ly, lsz;
        x = (int)s_x; y = (int)s_y; sz = (int)s_size;
        lx = x; ly = y; lsz = sz;
        auto ix = window->AddIntRange(GetTranslatedText("t_partners_widget_x"), &x, -2000, 4000);
        ix->addBy = 1;
        ix->onOptionChange->Add([stepApply]() {
            stepApply(&x, &lx);
            s_x = (float)x;
            SaveSettings();
            RecreateWidget();
        });
        auto iy = window->AddIntRange(GetTranslatedText("t_partners_widget_y"), &y, -2000, 4000);
        iy->addBy = 1;
        iy->onOptionChange->Add([stepApply]() {
            stepApply(&y, &ly);
            s_y = (float)y;
            SaveSettings();
            RecreateWidget();
        });
        auto isz = window->AddIntRange(GetTranslatedText("t_partners_widget_size"), &sz, 40, 400);
        isz->addBy = 1;
        isz->onOptionChange->Add([stepApply]() {
            stepApply(&sz, &lsz);
            s_size = (float)sz;
            SaveSettings();
            RecreateWidget();
        });
    }

    // V138: widget volante: invisivel, posicao e tamanho
    {
        static int winv = 0;
        winv = s_wheelInvisible ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_wheel_invisible"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(winv);
        opt->onOptionChange->Add([opt]() {
            s_wheelInvisible = opt->GetCurrentOptionValue() == 1;
            SaveSettings();
            RecreateWidget();
        });
    }
    {
        static int vx, vy, vsz, lvx, lvy, lvsz;
        vx = (int)((s_wheelX < -90000.f) ? (s_x - s_wheelSize - 12.f) : s_wheelX);
        vy = (int)s_wheelY; vsz = (int)s_wheelSize;
        lvx = vx; lvy = vy; lvsz = vsz;
        auto ix = window->AddIntRange(GetTranslatedText("t_wheel_x"), &vx, -2000, 4000);
        ix->addBy = 1;
        ix->onOptionChange->Add([stepApply]() { stepApply(&vx, &lvx); s_wheelX = (float)vx; SaveSettings(); RecreateWidget(); });
        auto iy = window->AddIntRange(GetTranslatedText("t_wheel_y"), &vy, -2000, 4000);
        iy->addBy = 1;
        iy->onOptionChange->Add([stepApply]() { stepApply(&vy, &lvy); s_wheelY = (float)vy; SaveSettings(); RecreateWidget(); });
        auto isz = window->AddIntRange(GetTranslatedText("t_wheel_size"), &vsz, 40, 400);
        isz->addBy = 1;
        isz->onOptionChange->Add([stepApply]() { stepApply(&vsz, &lvsz); s_wheelSize = (float)vsz; SaveSettings(); RecreateWidget(); });
    }

    auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
    back->onClick->Add([window]() {
        SaveSettings();
        RecreateWidget();
        window->Close();
        TestWindow::OpenWidgetsMenu();
    });
}

void PartnersWidgetSystem::GroupGetPos(float& x, float& y) { x = s_x; y = s_y; }
void PartnersWidgetSystem::GroupSetPos(float x, float y)
{
    s_x = x; s_y = y;
    SaveSettings();
    RecreateWidget();
}
void PartnersWidgetSystem::GroupSetSize(float s)
{
    s_size = s;
    if (s_size < 40.f) s_size = 40.f;
    if (s_size > 400.f) s_size = 400.f;
    SaveSettings();
    RecreateWidget();
}
