#include "PanelBackgroundSystem.h"
#include "FileCache.h"
#include "WidgetUIGlobals.h"

#include "TestWindow.h"
#include "ModData.h"
#include "IniReaderWriter.hpp"
#include "CleoFunctions.h"

#include <filesystem>
#include <string>
#include <algorithm>

namespace
{
    bool  s_enabled = false;
    float s_x = 900.0f;
    float s_y = 40.0f;
    float s_size = 200.0f;
    float s_scaleX = 1.0f;
    float s_scaleY = 1.0f;

    IContainer* s_cont = nullptr;

    std::string SettingsPath()
    {
        return modData->GetFile("settingsextra.ini");
    }

    void Destroy()
    {
        if (s_cont && menuSZK)
        {
            auto* root = menuSZK->GetRootContainer();
            if (root) root->RemoveChild(s_cont, true);
        }
        s_cont = nullptr;
    }

    // Coloca o fundo no inicio da lista de filhos (z mais baixo / por baixo dos widgets)
    void EnsureDrawnBehind(IContainer* root)
    {
        if (!s_cont || !root) return;
        auto& kids = root->children;
        if (kids.empty()) return;
        if (kids.front() == s_cont) return;
        auto it = std::find(kids.begin(), kids.end(), s_cont);
        if (it == kids.end()) return;
        kids.erase(it);
        kids.insert(kids.begin(), s_cont);
    }

    void CreateIfNeeded()
    {
        if (!menuSZK || !s_enabled)
        {
            Destroy();
            return;
        }
        if (s_cont) return;

        auto* root = menuSZK->GetRootContainer();
        if (!root) return;

        const std::string img = modData->GetFileFromAssets("extras/fundo_painel.png");

        s_cont = menuSZK->CreateContainer("panel_bg_fundo");
        s_cont->localOffset = CVector2D(s_x, s_y);
        // Escala X e Y SEPARADAS (igual gasolina): width = size*scaleX, height = size*scaleY
        s_cont->size = CVector2D(s_size * s_scaleX, s_size * s_scaleY);
        s_cont->horizontalAlign = HorizontalAlign::Left;
        s_cont->verticalAlign = VerticalAlign::Top;
        s_cont->drawBackground = true;
        s_cont->backgroundColor = CRGBA(255, 255, 255, 255);
        s_cont->clickThroughMode = ClickThroughMode::ClickThroughThisAndChildren;
        s_cont->canBeDragged = WidgetUIGlobals::dragMode;
        // Igual gasolina: some no mapa/radar e nao aceita toque
        s_cont->hideWhenPauseGame = true;
        if (SZKFileExists(img))
            s_cont->SetBackgroundImage(img);
        else
            s_cont->backgroundColor = CRGBA(40, 40, 50, 180);
        root->AddChild(s_cont);
        // Sempre o primeiro filho do root = desenhado por baixo de todos os icones
        EnsureDrawnBehind(root);
    }

    void ApplyLayout()
    {
        if (!s_cont) return;
        // Durante o arraste o menuSZK controla localOffset — nao sobrescrever
        if (!WidgetUIGlobals::dragMode)
        {
            s_cont->localOffset = CVector2D(s_x, s_y);
            s_cont->size = CVector2D(s_size * s_scaleX, s_size * s_scaleY);
        }
        else
        {
            s_cont->size = CVector2D(s_size * s_scaleX, s_size * s_scaleY);
        }
        s_cont->canBeDragged = WidgetUIGlobals::dragMode;
    }
}

// Expostos para mover em conjunto
namespace PanelBgPos
{
    float* X() { return &s_x; }
    float* Y() { return &s_y; }
    float* Size() { return &s_size; }
}

void PanelBackgroundSystem::LoadSettings()
{
    IniReaderWriter ini;
    auto path = SettingsPath();
    if (std::filesystem::exists(path) && ini.LoadFromFile(path))
    {
        s_enabled = ini.GetInt("panel_bg", "enabled", 0) != 0;
        s_x = (float)ini.GetDouble("panel_bg", "x", s_x);
        s_y = (float)ini.GetDouble("panel_bg", "y", s_y);
        s_size = (float)ini.GetDouble("panel_bg", "size", s_size);
        s_scaleX = (float)ini.GetDouble("panel_bg", "scale_x", s_scaleX);
        s_scaleY = (float)ini.GetDouble("panel_bg", "scale_y", s_scaleY);
        WidgetUIGlobals::menuStep = WidgetUIGlobals::ClampStep(ini.GetInt("panel_bg", "menu_step", WidgetUIGlobals::menuStep));
        WidgetUIGlobals::dragMode = ini.GetInt("widget_ui", "drag_mode", WidgetUIGlobals::dragMode ? 1 : 0) != 0;
    }
    if (s_size < 20.f) s_size = 20.f;
    if (s_size > 800.f) s_size = 800.f;
    if (s_scaleX < 0.1f) s_scaleX = 0.1f;
    if (s_scaleY < 0.1f) s_scaleY = 0.1f;
}

void PanelBackgroundSystem::SaveSettings()
{
    IniReaderWriter ini;
    auto path = SettingsPath();
    if (std::filesystem::exists(path))
        ini.LoadFromFile(path);
    ini.SetInt("panel_bg", "enabled", s_enabled ? 1 : 0);
    ini.Set("panel_bg", "x", std::to_string((int)s_x));
    ini.Set("panel_bg", "y", std::to_string((int)s_y));
    ini.Set("panel_bg", "size", std::to_string((int)s_size));
    ini.Set("panel_bg", "scale_x", std::to_string(s_scaleX));
    ini.Set("panel_bg", "scale_y", std::to_string(s_scaleY));
    ini.SetInt("panel_bg", "menu_step", WidgetUIGlobals::menuStep);
    ini.SetInt("widget_ui", "drag_mode", WidgetUIGlobals::dragMode ? 1 : 0);
    ini.SaveToFile(path);
}

void PanelBackgroundSystem::Recreate()
{
    Destroy();
    CreateIfNeeded();
}

void PanelBackgroundSystem::Initialize() { LoadSettings(); }

void PanelBackgroundSystem::OnPlayerReady()
{
    LoadSettings();
    SaveSettings();
    Recreate();
}

void PanelBackgroundSystem::Update(float)
{
    if (!menuSZK) return;
    if (!s_enabled) { Destroy(); return; }
    CreateIfNeeded();
    if (s_cont)
    {
        // Garante que continua por baixo de qualquer icone criado depois
        if (auto* root = menuSZK->GetRootContainer())
            EnsureDrawnBehind(root);

        // Arraste: le posicao de volta (sem sobrescrever localOffset)
        if (WidgetUIGlobals::dragMode)
        {
            float nx = s_cont->localOffset.x;
            float ny = s_cont->localOffset.y;
            if ((int)nx != (int)s_x || (int)ny != (int)s_y)
            {
                s_x = nx;
                s_y = ny;
                SaveSettings();
            }
            // Em modo arraste mantem visivel para posicionar
            s_cont->isVisible = true;
        }
        else
        {
            // So aparece dentro do veiculo
            int player = GetPlayerActor();
            const bool inVehicle = ACTOR_DEFINED(player) && IS_CHAR_IN_ANY_CAR(player);
            s_cont->isVisible = inVehicle;
        }
        ApplyLayout();
    }
}

void PanelBackgroundSystem::OpenConfigMenu()
{
    LoadSettings();
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800,
        GetTranslatedText("t_widget_panel_bg"));
    auto save = []() { PanelBackgroundSystem::SaveSettings(); };

    {
        static int en = 0; en = s_enabled ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_panel_bg_enable"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(en);
        opt->onOptionChange->Add([opt, save]() {
            s_enabled = opt->GetCurrentOptionValue() == 1;
            save(); Recreate();
        });
    }
    {
        static int drag = 0; drag = WidgetUIGlobals::dragMode ? 1 : 0;
        auto opt = window->AddOptions(GetTranslatedText("t_widget_drag_move"));
        opt->AddOption(GetTranslatedText("t_off"), 0);
        opt->AddOption(GetTranslatedText("t_on"), 1);
        opt->SetOptionIndex(drag);
        opt->onOptionChange->Add([opt, save]() {
            WidgetUIGlobals::dragMode = opt->GetCurrentOptionValue() == 1;
            save(); ApplyLayout();
        });
    }
    {
        static int wx, wy, wsz, lwx, lwy, lwsz;
        wx = (int)s_x; wy = (int)s_y; wsz = (int)s_size;
        lwx = wx; lwy = wy; lwsz = wsz;
        auto px = window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_x"), &wx, -2000, 4000);
        px->addBy = 1;
        px->onOptionChange->Add([save]() {
            WidgetUIGlobals::StepApply(&wx, &lwx);
            s_x = (float)wx; save(); ApplyLayout();
        });
        auto py = window->AddIntRange(GetTranslatedText("t_vehicle_widgets_widget_y"), &wy, -2000, 4000);
        py->addBy = 1;
        py->onOptionChange->Add([save]() {
            WidgetUIGlobals::StepApply(&wy, &lwy);
            s_y = (float)wy; save(); ApplyLayout();
        });
        auto psz = window->AddIntRange(GetTranslatedText("t_seatbelt_widget_size"), &wsz, 20, 800);
        psz->addBy = 1;
        psz->onOptionChange->Add([save]() {
            WidgetUIGlobals::StepApply(&wsz, &lwsz);
            if (wsz < 20) wsz = 20; if (wsz > 800) wsz = 800;
            s_size = (float)wsz; save(); ApplyLayout();
        });
    }
    {
        // Escala X e Y independentes (centésimos: 100 = 1.0)
        static int sx, sy, lsx, lsy;
        sx = (int)(s_scaleX * 100.f + 0.5f);
        sy = (int)(s_scaleY * 100.f + 0.5f);
        lsx = sx; lsy = sy;
        auto ix = window->AddIntRange(GetTranslatedText("t_panel_bg_scale_x"), &sx, 10, 300);
        ix->addBy = 1;
        ix->onOptionChange->Add([save]() {
            WidgetUIGlobals::StepApply(&sx, &lsx);
            if (sx < 10) sx = 10; if (sx > 300) sx = 300;
            s_scaleX = sx / 100.f; save(); ApplyLayout();
        });
        auto iy = window->AddIntRange(GetTranslatedText("t_panel_bg_scale_y"), &sy, 10, 300);
        iy->addBy = 1;
        iy->onOptionChange->Add([save]() {
            WidgetUIGlobals::StepApply(&sy, &lsy);
            if (sy < 10) sy = 10; if (sy > 300) sy = 300;
            s_scaleY = sy / 100.f; save(); ApplyLayout();
        });
    }
    {
        static int stepIdx = 0;
        int vals[6] = {1, 5, 10, 20, 50, 100};
        stepIdx = 0;
        for (int i = 0; i < 6; i++) if (vals[i] == WidgetUIGlobals::menuStep) stepIdx = i;
        auto opt = window->AddOptions(GetTranslatedText("t_seatbelt_step"));
        opt->AddOption("1", 0); opt->AddOption("5", 1); opt->AddOption("10", 2);
        opt->AddOption("20", 3); opt->AddOption("50", 4); opt->AddOption("100", 5);
        opt->SetOptionIndex(stepIdx);
        opt->onOptionChange->Add([opt, save]() {
            int v = opt->GetCurrentOptionValue();
            int vals2[6] = {1, 5, 10, 20, 50, 100};
            if (v >= 0 && v < 6) WidgetUIGlobals::menuStep = vals2[v];
            save();
        });
    }
    {
        auto back = window->AddButton("~y~" + GetTranslatedText("t_back"));
        back->onClick->Add([window]() {
            SaveSettings();
            window->Close();
            TestWindow::OpenWidgetsMenu();
        });
    }
}

void PanelBackgroundSystem::GroupGetPos(float& x, float& y) { x = s_x; y = s_y; }
void PanelBackgroundSystem::GroupSetPos(float x, float y) { s_x = x; s_y = y; ApplyLayout(); SaveSettings(); }
void PanelBackgroundSystem::GroupSetSize(float s) {
    s_size = s;
    if (s_size < 20.f) s_size = 20.f;
    if (s_size > 800.f) s_size = 800.f;
    ApplyLayout(); SaveSettings();
}
