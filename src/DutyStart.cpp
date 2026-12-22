#include "pch.h"
#include "DutyStart.h"
#include "IniReaderWriter.hpp"
#include "CleoFunctions.h"
#include "ModelLoader.h"
#include "BottomMessage.h"
#include "Callouts.h"
#include "Partners.h"
#include "PoliceBases.h"
#include "PoliceVehicles.h"
#include "Skins.h"
#include "Weapons.h"
#include "TestWindow.h"
#include "PoliceMod.h"
#include "DualPatrol.h"
#include "IMultiRemap.h"

#include <algorithm>
#include <memory>

extern IMultiRemap* multiRemap;

namespace
{
    struct Config
    {
        int enabled = 1;
        int service = -1; // -1 = perguntar
        int skipBase = 0, skipSkin = 0, skipPartners = 0, skipCar = 0, skipWeapons = 0;
        int pistol = 22, longGun = 31, shotgun = 0; // ultima escolha (id da arma, 0 = nenhuma)
        int noText = 0;  // 1 = sem escrita embaixo ao selecionar
        int convoy = 0;  // 1 = pergunta a viatura de comboio no fim
        int srcBackupVehicles = 1, srcBackupHelis = 1, srcVehicles = 0, srcHelis = 0, srcCoroner = 0;
        float vestX = 790, vestY = 50, vestSize = 150;
    } cfg;

    int s_skin = -1, s_car = 0, s_carToken = 0, s_count = 0, s_weapon = 0;
    bool s_remember = false;
    int s_carModel = 0, s_remap = -1; // viatura escolhida no inicio e remap dela
    int s_convoyCars = 0, s_convoyCops = 2;
    mszk::IWidget* s_vest = nullptr;

    const char* kServiceKeys[] = { "t_officer", "t_rescue", "t_forensic_police", "t_firefighters" };

    std::string CfgPath() { return modData->GetFile("data/duty_start.ini"); }

    void Load()
    {
        IniReaderWriter ini;
        cfg.vestX = g_widgetsStartPosition.x + 340;
        cfg.vestY = g_widgetsStartPosition.y;
        if (!ini.LoadFromFile(CfgPath())) return;
        cfg.enabled           = ini.GetInt("start", "enabled", cfg.enabled);
        cfg.service           = ini.GetInt("start", "service", cfg.service);
        cfg.skipBase          = ini.GetInt("start", "skip_base", cfg.skipBase);
        cfg.skipSkin          = ini.GetInt("start", "skip_uniform", cfg.skipSkin);
        cfg.skipPartners      = ini.GetInt("start", "skip_partners", cfg.skipPartners);
        cfg.skipCar           = ini.GetInt("start", "skip_vehicle", cfg.skipCar);
        cfg.skipWeapons       = ini.GetInt("start", "skip_weapons", cfg.skipWeapons);
        cfg.noText            = ini.GetInt("start", "no_text", cfg.noText);
        cfg.convoy            = ini.GetInt("start", "convoy", cfg.convoy);
        cfg.pistol            = ini.GetInt("weapons", "pistol", cfg.pistol);
        cfg.longGun           = ini.GetInt("weapons", "long_gun", cfg.longGun);
        cfg.shotgun           = ini.GetInt("weapons", "shotgun", cfg.shotgun);
        cfg.srcBackupVehicles = ini.GetInt("vehicles", "backup_vehicles", cfg.srcBackupVehicles);
        cfg.srcBackupHelis    = ini.GetInt("vehicles", "backup_helicopters", cfg.srcBackupHelis);
        cfg.srcVehicles       = ini.GetInt("vehicles", "vehicles", cfg.srcVehicles);
        cfg.srcHelis          = ini.GetInt("vehicles", "helicopters", cfg.srcHelis);
        cfg.srcCoroner        = ini.GetInt("vehicles", "coroner", cfg.srcCoroner);
        cfg.vestX             = (float)ini.GetDouble("vest", "x", cfg.vestX);
        cfg.vestY             = (float)ini.GetDouble("vest", "y", cfg.vestY);
        cfg.vestSize          = (float)ini.GetDouble("vest", "size", cfg.vestSize);
    }

    void Save()
    {
        ModData::CreateFolder(modData->GetFile("data"));
        IniReaderWriter ini;
        ini.LoadFromFile(CfgPath());
        ini.SetInt("start", "enabled", cfg.enabled);
        ini.SetInt("start", "service", cfg.service);
        ini.SetInt("start", "skip_base", cfg.skipBase);
        ini.SetInt("start", "skip_uniform", cfg.skipSkin);
        ini.SetInt("start", "skip_partners", cfg.skipPartners);
        ini.SetInt("start", "skip_vehicle", cfg.skipCar);
        ini.SetInt("start", "skip_weapons", cfg.skipWeapons);
        ini.SetInt("start", "no_text", cfg.noText);
        ini.SetInt("start", "convoy", cfg.convoy);
        ini.SetInt("weapons", "pistol", cfg.pistol);
        ini.SetInt("weapons", "long_gun", cfg.longGun);
        ini.SetInt("weapons", "shotgun", cfg.shotgun);
        ini.SetInt("vehicles", "backup_vehicles", cfg.srcBackupVehicles);
        ini.SetInt("vehicles", "backup_helicopters", cfg.srcBackupHelis);
        ini.SetInt("vehicles", "vehicles", cfg.srcVehicles);
        ini.SetInt("vehicles", "helicopters", cfg.srcHelis);
        ini.SetInt("vehicles", "coroner", cfg.srcCoroner);
        ini.SetDouble("vest", "x", cfg.vestX);
        ini.SetDouble("vest", "y", cfg.vestY);
        ini.SetDouble("vest", "size", cfg.vestSize);
        ini.SaveToFile(CfgPath());
    }

    // Escrita embaixo ao selecionar (pode ser desligada no menu de testes)
    void Notify(const std::string& text)
    {
        if (!cfg.noText) BottomMessage::SetMessage(text, 2500);
    }

    // Uma janela do menu. "left" garante que ela so avanca uma vez (botao OU X).
    struct Page
    {
        mszk::IWindow* window;
        std::shared_ptr<bool> left;
    };

    Page NewPage(const char* titleKey)
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText(titleKey), "");
        return { window, std::make_shared<bool>(false) };
    }

    // Fecha a janela e so abre a proxima no tick seguinte
    void Button(const Page& page, const std::string& text, std::function<void()> next)
    {
        page.window->AddButton(text, [page, next]() {
            if (*page.left) return;
            *page.left = true;
            auto fn = next;
            page.window->Close();
            WAIT(0, fn);
        });
    }

    // onClose dispara no X e tambem no Close() do codigo; quem saiu por um botao ja marcou "left"
    void NextOnClose(const Page& page, std::function<void()> next)
    {
        auto left = page.left;
        page.window->onClose->Add([left, next]() {
            if (*left) return;
            *left = true;
            WAIT(0, next);
        });
    }

    // Troca o X por um botao verde de confirmar, no mesmo lugar
    void Confirm(const Page& page, std::function<void()> next)
    {
        page.window->SetCloseButtonVisible(false);
        mszk::IContainer* button = page.window->GetContainer()->AddChild_I("confirmBtn");
        button->style.right = "-80px";
        button->style.width = "80px";
        button->style.height = "80px";
        button->style.backgroundImage = modData->GetFileFromMenuSZK("assets/menu/button_confirm.png");
        button->canBlockTouchEvents = true;
        button->onClick->Add([page, next]() {
            if (*page.left) return;
            *page.left = true;
            auto fn = next;
            page.window->Close();
            WAIT(0, fn);
        });
    }

    void Toggle(const Page& page, const char* textKey, bool value, std::function<void(bool)> onChange)
    {
        auto opt = page.window->AddOptions(GetTranslatedText(textKey));
        opt->AddOption(0, GetTranslatedText("t_off"));
        opt->AddOption(1, GetTranslatedText("t_on"));
        opt->SetOptionIndex(value ? 1 : 0);
        opt->onValueChange->Add([opt, onChange]() { onChange(opt->GetCurrentOptionValue() == 1); });
    }

    void ChooseService(int mode);
    void PageBase();
    void PageSkin();
    void PagePartners();
    void PageWeapons();
    void PageCar();

    struct Gun { const char* name; int id; int model; int ammo; }; // name nullptr = "Nenhuma"
    const std::vector<Gun> kPistols  = { {nullptr, 0, 0, 0}, {"9mm", 22, 346, 200}, {"Desert Eagle", 24, 348, 100} };
    const std::vector<Gun> kLongGuns = { {nullptr, 0, 0, 0}, {"M4", 31, 356, 800}, {"AK-47", 30, 355, 800},
                                         {"Rifle", 33, 357, 60}, {"Sniper", 34, 358, 60} };
    const std::vector<Gun> kShotguns = { {nullptr, 0, 0, 0}, {"Shotgun", 25, 349, 100}, {"SPAS-12", 27, 351, 100} };

    const Gun* FindGun(const std::vector<Gun>& list, int id)
    {
        for (const auto& g : list) if (g.id == id && id > 0) return &g;
        return nullptr;
    }

    void LoadGunModels()
    {
        if (auto g = FindGun(kPistols, cfg.pistol))   ModelLoader::AddModelToLoad(g->model);
        if (auto g = FindGun(kLongGuns, cfg.longGun)) ModelLoader::AddModelToLoad(g->model);
        if (auto g = FindGun(kShotguns, cfg.shotgun)) ModelLoader::AddModelToLoad(g->model);
    }

    // Tira as armas nao escolhidas e entrega as escolhidas
    void GiveGuns(int player)
    {
        const std::pair<const std::vector<Gun>*, int> groups[] = {
            { &kPistols, cfg.pistol }, { &kLongGuns, cfg.longGun }, { &kShotguns, cfg.shotgun } };
        for (const auto& group : groups)
        {
            for (const auto& g : *group.first)
                if (g.id > 0 && g.id != group.second && PedHasWeaponId(player, g.id))
                    REMOVE_WEAPON_FROM_CHAR(player, g.id);
            const Gun* g = FindGun(*group.first, group.second);
            if (g && !PedHasWeaponId(player, g->id)) GIVE_ACTOR_WEAPON(player, g->id, g->ammo);
        }
    }

    using PickItems = std::vector<std::pair<int, std::string>>;

    // Botoes que so aplicam a escolha e avisam embaixo; quem avanca e o confirmar
    void PickList(const Page& page, const PickItems& items, const char* messageKey, std::function<void(int)> pick)
    {
        for (const auto& item : items)
        {
            int id = item.first;
            std::string text = GetTranslatedText(messageKey) + item.second;
            page.window->AddButton(item.second, [id, text, pick]() {
                pick(id);
                Notify(text);
            });
        }
    }

    // Radio + armas + farda
    void Equip(int skin)
    {
        int player = GET_PLAYER_ACTOR(0);
        if (!PedHasWeaponId(player, 10)) GIVE_ACTOR_WEAPON(player, 10, 1);
        ModelLoader::AddModelToLoad(skin);
        if (g_workMode == 0) LoadGunModels();
        ModelLoader::AddModelToLoad(366);
        ModelLoader::LoadAll([player, skin]() {
            if (!HAS_MODEL_LOADED(skin)) return;
            CHANGE_PLAYER_MODEL_TO(0, skin);
            if (g_workMode == 0) GiveGuns(player);
            else if (g_workMode == 3) GIVE_ACTOR_WEAPON(player, 42, 2000);
        });
    }

    void ShowDutyWidgets()
    {
        // Atraso de 1 tick: evita crash se clicar no radio imediatamente apos o colete
        WAIT(0, []() { policeMod->CreateWidgets(); });
    }

    void Finish()
    {
        g_onService = true;
        if (s_skin < 0) Equip(280);
        ShowDutyWidgets();
        Notify(GetTranslatedText("t_service_label") + GetTranslatedText(kServiceKeys[g_workMode]));
    }

    // Inicio sem menu: farda e armas padrao
    void StartWithDefaults()
    {
        g_onService = true;
        TestWindow::TestEquip();
        ShowDutyWidgets();
    }

    void ChooseService(int mode)
    {
        g_workMode = mode;
        SET_MAX_WANTED_LEVEL_TO(0);
        SET_PLAYER_WANTED_LEVEL(0, 0);
        if (s_remember) { cfg.service = mode; Save(); }
        PageBase();
    }

    void PageService()
    {
        if (cfg.service >= 0 && cfg.service <= 3) { s_remember = false; ChooseService(cfg.service); return; }
        auto page = NewPage("t_choose_service");
        Toggle(page, "t_duty_start_remember_choice", s_remember, [](bool v) { s_remember = v; });
        // mesmas cores do "Escolher servico" das ocorrencias
        const char* colors[] = { "~b~", "~r~", "~y~", "~r~" };
        for (int i = 0; i < 4; i++)
            Button(page, std::string(colors[i]) + GetTranslatedText(kServiceKeys[i]), [i]() { ChooseService(i); });
        // pula tudo somente desta vez (nao salva nada)
        Button(page, GetTranslatedText("t_duty_start_skip_once"), []() { g_workMode = 0; StartWithDefaults(); });
        NextOnClose(page, []() { ChooseService(0); }); // X sem escolher: policial
    }

    void PageBase()
    {
        if (cfg.skipBase) { PageSkin(); return; }
        auto page = NewPage("t_duty_start_choose_base");
        Confirm(page, []() { PageSkin(); });
        PickItems items;
        for (int i = 0; i < PoliceBases::GetCount(); i++)
        {
            PoliceBase* base = PoliceBases::GetByIndex(i);
            if (!base || !base->saved || PoliceBase::IsZero(base->basePosition)) continue;
            items.push_back({ i, base->displayName });
        }
        PickList(page, items, "t_duty_start_teleported", [](int i) {
            PoliceBase* base = PoliceBases::GetByIndex(i);
            if (!base) return;
            CVector pos = base->basePosition;
            SET_CHAR_COORDINATES(GET_PLAYER_ACTOR(0), pos.x, pos.y, pos.z);
        });
        Button(page, GetTranslatedText("t_duty_start_skip_choice"), []() { PageSkin(); }); // so desta vez
    }

    void PageSkin()
    {
        if (cfg.skipSkin) { PagePartners(); return; }
        ReloadPoliceSkinsFromApoioP();
        auto page = NewPage("t_duty_start_choose_uniform");
        Confirm(page, []() { PagePartners(); });
        PickItems items;
        for (const auto& s : g_policeSkins) items.push_back({ s.id, s.name });
        PickList(page, items, "t_duty_start_uniform_set", [](int id) { s_skin = id; Equip(id); });
    }

    // Um por vez: so chama o proximo depois de um intervalo
    void SpawnNextPartner(int left, int skin, int weapon)
    {
        if (left <= 0 || Partners::GetPartners().size() >= 3) return;
        Partners::SpawnPartnerWith(skin, weapon,
            GetPedPositionWithOffset(GET_PLAYER_ACTOR(0), CVector((float)(left - 2), 2.0f, 0)));
        WAIT(800, [left, skin, weapon]() { SpawnNextPartner(left - 1, skin, weapon); });
    }

    void PagePartners()
    {
        if (cfg.skipPartners) { PageWeapons(); return; }
        s_count = 0;
        auto page = NewPage("t_duty_start_choose_partners");
        page.window->AddIntOptions(GetTranslatedText("t_duty_start_quantity"), &s_count, 0, 3, 1);
        auto opt = page.window->AddOptions(GetTranslatedText("t_duty_start_weapon"));
        for (size_t i = 0; i < g_weaponList.size(); i++) opt->AddOption((int)i, g_weaponList[i].name);
        if (s_weapon >= (int)g_weaponList.size()) s_weapon = 0;
        opt->SetOptionIndex(s_weapon);
        opt->onValueChange->Add([opt]() { s_weapon = opt->GetCurrentOptionValue(); });
        Confirm(page, []() {
            SpawnNextPartner(std::clamp(s_count, 0, 3), s_skin > 0 ? s_skin : 280, s_weapon);
            PageWeapons();
        });
    }

    // Seletor de setas; grava a escolha na hora
    void GunOption(const Page& page, const char* titleKey, const std::vector<Gun>& list, int* value)
    {
        auto opt = page.window->AddOptions(GetTranslatedText(titleKey));
        int index = 0;
        for (size_t i = 0; i < list.size(); i++)
        {
            opt->AddOption((int)i, list[i].name ? list[i].name : GetTranslatedText("t_duty_start_no_weapon"));
            if (list[i].id == *value) index = (int)i;
        }
        opt->SetOptionIndex(index);
        const std::vector<Gun>* guns = &list;
        opt->onValueChange->Add([opt, guns, value]() {
            int i = opt->GetCurrentOptionValue();
            if (i < 0 || i >= (int)guns->size()) return;
            *value = (*guns)[i].id;
            Save();
        });
    }

    void PageWeapons()
    {
        if (cfg.skipWeapons || g_workMode != 0) { PageCar(); return; }
        auto page = NewPage("t_duty_start_weapons");
        GunOption(page, "t_duty_start_pistol", kPistols, &cfg.pistol);
        GunOption(page, "t_duty_start_long_gun", kLongGuns, &cfg.longGun);
        GunOption(page, "t_duty_start_shotgun", kShotguns, &cfg.shotgun);
        Confirm(page, []() {
            int player = GET_PLAYER_ACTOR(0);
            LoadGunModels();
            ModelLoader::LoadAll([player]() { GiveGuns(player); });
            PageCar();
        });
    }

    using CarList = std::vector<std::pair<int, std::string>>; // modelo, nome

    CarList Cars()
    {
        CarList list;
        if (cfg.srcBackupVehicles) list = DualPatrol::ListBackupVehicles(false);
        if (cfg.srcBackupHelis)
            for (const auto& h : DualPatrol::ListBackupVehicles(true)) list.push_back(h);
        auto add = [&list](const std::vector<PoliceVehicleData>& units) {
            for (const auto& u : units) list.push_back({ u.vehicleModelId, u.name });
        };
        if (cfg.srcVehicles) add(PoliceVehicles::vehicles);
        if (cfg.srcHelis) add(PoliceVehicles::helicopters);
        if (cfg.srcCoroner) add(PoliceVehicles::imlVehicles);
        // todas as fontes juntas em ordem crescente de ID (carro, moto e helicoptero)
        std::stable_sort(list.begin(), list.end(),
            [](const std::pair<int, std::string>& a, const std::pair<int, std::string>& b) { return a.first < b.first; });
        return list;
    }

    bool IsHelicopterModel(int model)
    {
        for (const auto& h : DualPatrol::ListBackupVehicles(true)) if (h.first == model) return true;
        for (const auto& u : PoliceVehicles::helicopters) if (u.vehicleModelId == model) return true;
        return false;
    }

    void PageSources()
    {
        auto page = NewPage("t_duty_start_vehicle_sources");
        Toggle(page, "t_duty_start_source_backup_vehicles", cfg.srcBackupVehicles, [](bool v) { cfg.srcBackupVehicles = v; Save(); });
        Toggle(page, "t_duty_start_source_backup_helis", cfg.srcBackupHelis, [](bool v) { cfg.srcBackupHelis = v; Save(); });
        Toggle(page, "t_duty_start_source_vehicles", cfg.srcVehicles, [](bool v) { cfg.srcVehicles = v; Save(); });
        Toggle(page, "t_duty_start_source_helis", cfg.srcHelis, [](bool v) { cfg.srcHelis = v; Save(); });
        Toggle(page, "t_duty_start_source_coroner", cfg.srcCoroner, [](bool v) { cfg.srcCoroner = v; Save(); });
        Button(page, "~y~" + GetTranslatedText("t_back"), []() { DutyStart::OpenSettingsMenu(); });
    }

    void SpawnCar(int model)
    {
        int player = GET_PLAYER_ACTOR(0);
        if (IS_CHAR_IN_ANY_CAR(player))
        {
            BottomMessage::SetMessage(GetTranslatedText("t_duty_start_leave_vehicle"), 2500);
            return;
        }
        int token = ++s_carToken;
        ModelLoader::AddModelToLoad(model);
        ModelLoader::LoadAll([model, token, player]() {
            if (token != s_carToken || !HAS_MODEL_LOADED(model) || IS_CHAR_IN_ANY_CAR(player)) return;
            if (s_car > 0 && CAR_DEFINED(s_car)) DESTROY_CAR(s_car);
            CVector p = GetPedPositionWithOffset(player, CVector(0, 6.0f, 0.5f));
            s_car = CREATE_CAR_AT(model, p.x, p.y, p.z);
            if (s_car > 0 && CAR_DEFINED(s_car))
            {
                SET_CAR_Z_ANGLE(s_car, GET_CHAR_HEADING(player) + 90.0f);
                s_carModel = model;
                s_remap = -1;
                DualPatrol::SetPlayerCar(s_car); // comboio nasce atras dela
            }
        });
    }

    // Uma viatura por vez, atras da anterior, com o mesmo remap escolhido
    void SpawnNextConvoyCar(int left, int model, int cops, int skin, int remap, bool heli)
    {
        if (left <= 0) return;
        PoliceVehicleData unit{};
        unit.name = "Convoy";
        unit.vehicleModelId = model;
        unit.skinModelId = skin;
        unit.occupants = cops;

        // SpawnEscortUnit le essas opcoes do menu na hora da chamada: troca e devolve
        const bool oldAuto = DualPatrol::autoPosition;
        const int oldRemap = DualPatrol::selectedRemapIndex;
        const int oldHeliRemap = DualPatrol::selectedHeliRemapIndex;
        DualPatrol::autoPosition = true;
        DualPatrol::selectedRemapIndex = remap >= 0 ? remap + 2 : 0;
        DualPatrol::selectedHeliRemapIndex = DualPatrol::selectedRemapIndex;
        DualPatrol::SpawnEscortUnit(&unit, heli);
        DualPatrol::autoPosition = oldAuto;
        DualPatrol::selectedRemapIndex = oldRemap;
        DualPatrol::selectedHeliRemapIndex = oldHeliRemap;

        WAIT(1200, [left, model, cops, skin, remap, heli]() {
            SpawnNextConvoyCar(left - 1, model, cops, skin, remap, heli);
        });
    }

    void PageConvoy()
    {
        if (!cfg.convoy || s_carModel <= 0) { Finish(); return; }
        s_convoyCars = 0;
        auto page = NewPage("t_duty_start_convoy");
        page.window->AddIntOptions(GetTranslatedText("t_duty_start_convoy_count"), &s_convoyCars, 0, 10, 1);
        page.window->AddIntOptions(GetTranslatedText("t_duty_start_cops_per_vehicle"), &s_convoyCops, 1, 4, 1);
        Confirm(page, []() {
            SpawnNextConvoyCar(s_convoyCars, s_carModel, s_convoyCops, s_skin > 0 ? s_skin : 280, s_remap,
                IsHelicopterModel(s_carModel));
            Finish();
        });
    }

    // So aparece se a viatura tiver 2 ou mais remaps; cada toque troca na hora
    void PageRemap()
    {
        if (!multiRemap || s_car <= 0 || !CAR_DEFINED(s_car)) { PageConvoy(); return; }
        const auto remaps = multiRemap->GetModelInfoRemaps(s_carModel);
        if (remaps.size() < 2) { PageConvoy(); return; }
        auto page = NewPage("t_duty_start_choose_remap");
        Confirm(page, []() { PageConvoy(); });
        PickItems items;
        for (size_t i = 0; i < remaps.size(); i++) items.push_back({ (int)i, remaps[i] });
        PickList(page, items, "t_duty_start_remap_set", [remaps](int i) {
            if (i < 0 || i >= (int)remaps.size() || s_car <= 0 || !CAR_DEFINED(s_car)) return;
            s_remap = i;
            multiRemap->SetVehicleRemap(s_car, remaps[i]);
        });
    }

    void PageCar()
    {
        if (cfg.skipCar) { Finish(); return; }
        auto page = NewPage("t_duty_start_choose_vehicle");
        Confirm(page, []() { PageRemap(); });
        for (const auto& car : Cars())
        {
            int id = car.first;
            std::string label = std::to_string(id) + " - " + car.second;
            std::string text = GetTranslatedText("t_duty_start_vehicle_set") + label;
            page.window->AddButton(label, [id, text]() {
                const bool inCar = IS_CHAR_IN_ANY_CAR(GET_PLAYER_ACTOR(0));
                SpawnCar(id); // dentro de um veiculo ele so mostra o aviso
                if (!inCar) Notify(text);
            });
        }
    }

    // Clique no colete
    void StartDuty()
    {
        Load();
        if (!cfg.enabled) { StartWithDefaults(); return; }
        s_skin = -1;
        s_remember = false;
        s_car = 0;
        s_carModel = 0;
        s_remap = -1;
        PageService();
    }

    mszk::IWidget* CreateVest(float x, float y, float size)
    {
        return menuSZK->CreateWidget(x, y, size,
            modData->GetFileFromMenuSZK("assets/widget_background1.png"),
            modData->GetFile("assets/widgets/widget_vest.png"));
    }

    // Widget::Destroy() duas vezes quebra o jogo: so destroi o que ainda esta em s_vest
    void RemoveVest()
    {
        if (s_vest) s_vest->Destroy();
        s_vest = nullptr;
    }
}

namespace DutyStart
{
    void CreateVestWidget()
    {
        Load();
        auto widget = CreateVest(cfg.vestX, cfg.vestY, cfg.vestSize);
        if (!widget) return;
        s_vest = widget;
        widget->onClick->Add([widget]() {
            if (s_vest != widget) return; // toque duplo
            RemoveVest();
            StartDuty();
        });
    }

    void OpenSettingsMenu()
    {
        Load();
        auto page = NewPage("t_duty_start_menu");
        // refaz o inicio sem precisar sair do jogo
        Button(page, GetTranslatedText("t_duty_start_now"), []() { RemoveVest(); StartDuty(); });
        // On = o colete liga o servico direto, sem o menu de inicio
        Toggle(page, "t_duty_start_skip_all", !cfg.enabled, [](bool v) { cfg.enabled = !v; Save(); });
        // Ligar sem servico salvo guarda o servico atual
        Toggle(page, "t_duty_start_remember_service", cfg.service >= 0, [](bool v) { cfg.service = v ? g_workMode : -1; Save(); });
        Toggle(page, "t_duty_start_skip_base", cfg.skipBase, [](bool v) { cfg.skipBase = v; Save(); });
        Toggle(page, "t_duty_start_skip_uniform", cfg.skipSkin, [](bool v) { cfg.skipSkin = v; Save(); });
        Toggle(page, "t_duty_start_skip_partners", cfg.skipPartners, [](bool v) { cfg.skipPartners = v; Save(); });
        Toggle(page, "t_duty_start_skip_weapons", cfg.skipWeapons, [](bool v) { cfg.skipWeapons = v; Save(); });
        Toggle(page, "t_duty_start_skip_vehicle", cfg.skipCar, [](bool v) { cfg.skipCar = v; Save(); });
        Toggle(page, "t_duty_start_no_text", cfg.noText, [](bool v) { cfg.noText = v; Save(); });
        Toggle(page, "t_duty_start_convoy", cfg.convoy, [](bool v) { cfg.convoy = v; Save(); });
        Button(page, GetTranslatedText("t_duty_start_vehicle_sources"), []() { PageSources(); });
        Button(page, "~y~" + GetTranslatedText("t_back"), []() { TestWindow::OpenWindow(); });
    }

    // O colete fica na tela enquanto e movido
    void OpenVestConfigMenu()
    {
        Load();
        static int x, y, size;
        x = (int)cfg.vestX; y = (int)cfg.vestY; size = (int)cfg.vestSize;

        const bool hadVest = s_vest != nullptr; // ainda nao tinha sido usado
        RemoveVest();
        auto preview = CreateVest((float)x, (float)y, (float)size);

        auto page = NewPage("t_duty_start_move_vest");
        auto add = [&page, preview](const std::string& name, int* value, int min, int max) {
            auto item = page.window->AddIntOptions(name, value, min, max, 10);
            item->onValueChange->Add([preview]() {
                if (!preview) return;
                preview->SetPosition((float)x, (float)y);
                preview->SetSize((float)size);
            });
        };
        add("X", &x, 0, 4000);
        add("Y", &y, 0, 2000);
        add(GetTranslatedText("t_duty_start_vest_size"), &size, 40, 400);

        // Salva tanto no "Voltar" quanto no X (uma vez so: Destroy() repetido quebra o jogo)
        auto saved = std::make_shared<bool>(false);
        page.window->onClose->Add([preview, hadVest, saved]() {
            if (*saved) return;
            *saved = true;
            cfg.vestX = (float)x; cfg.vestY = (float)y; cfg.vestSize = (float)size;
            Save();
            if (preview) preview->Destroy();
            if (hadVest) CreateVestWidget();
        });
        Button(page, "~y~" + GetTranslatedText("t_back"), []() { TestWindow::OpenWidgetsMenu(); });
    }
}
