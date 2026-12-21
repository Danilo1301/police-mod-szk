#include "FriskWindow.h"
#include "Pullover.h"
#include "Partners.h"
#include "ItemDefinition.h"
#include "Peds.h"
#include "Vehicles.h"
#include "FriskPanel.h"
#include "InventoryItemManager.h"
#include "BottomMessage.h"
#include "CleoFunctions.h"

static void CollectPedItems(Ped* ped, std::vector<std::string>& out)
{
    out.clear();
    if (!ped) return;
    for (const auto& item : ped->inventory.GetItems())
    {
        auto def = item.GetDefinition();
        std::string text = FormatAmount(*def, item.GetAmount());
        if (def && def->isIllegal) text = "~r~" + text;
        out.push_back(text);
    }
}

static void CollectVehicleItems(Vehicle* vehicle, std::vector<std::string>& out)
{
    out.clear();
    if (!vehicle) return;
    for (const auto& item : vehicle->inventory.GetItems())
    {
        auto def = item.GetDefinition();
        std::string text = FormatAmount(*def, item.GetAmount());
        if (def && def->isIllegal) text = "~r~" + text;
        out.push_back(text);
    }
}

void FriskWindow::TakeWeaponFromHand(Ped* ped)
{
    if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref)) return;
    if (ped->ref == GetPlayerActor()) return;          // so NPC
    if (ped->flags.friskHeldWeapon > 0) return;        // ja guardada
    int w = GET_CURRENT_CHAR_WEAPON(ped->ref);
    if (w <= 0) return;                                // desarmado
    ped->flags.friskHeldWeapon = w;
    SET_CURRENT_ACTOR_WEAPON(ped->ref, 0);
}

void FriskWindow::RestoreWeaponInHand(int pedRef)
{
    auto p = Peds::GetPed(pedRef);
    if (!p || !Peds::IsValid(p)) return;
    int w = p->flags.friskHeldWeapon;
    p->flags.friskHeldWeapon = 0;
    if (w > 0 && ACTOR_DEFINED(p->ref) && !p->IsDeadOrInconcious())
        SET_CURRENT_ACTOR_WEAPON(p->ref, w);
}

void FriskWindow::OpenForPed(Ped* ped)
{
    if (!ped) return;
    ped->flags.hasBeenFrisked = true;
    TakeWeaponFromHand(ped);

    int style = FRISK_UI_STYLE;
    if (style < 0) style = 0;
    if (style > 2) style = 2;

    std::vector<std::string> items;
    CollectPedItems(ped, items);

    int pedRef = ped->ref;
    ped->flags.isBeingFrisked = true;
    g_blockInteractions = true;

    // Painel novo (1 ou 2)
    if (style == 1 || style == 2)
    {
        FriskPanel::SetOnClosed([pedRef, style]() {
            // Se so painel, libera tudo ao fechar o painel
            if (style == 1)
            {
                g_blockInteractions = false;
                auto p = Peds::GetPed(pedRef);
                if (p && Peds::IsValid(p))
                    p->flags.isBeingFrisked = false;
                RestoreWeaponInHand(pedRef);
                Partners::OnFriskEnded();
            }
        });
        FriskPanel::Show(items, "Individuo - itens encontrados");
    }

    // Menu classico (0 ou 2)
    if (style == 0 || style == 2)
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_frisk"));

        if (items.empty())
            window->AddText(GetTranslatedText("t_nothing_here"));

        for (const auto& text : items)
        {
            auto button = window->AddButton(text);
            button->onClick->Add([](){});
        }

        auto button = window->AddButton("~y~" + GetTranslatedText("close"));
        button->onClick->Add([window, pedRef, style]() {
            window->Close();
            // Se tem painel junto, so libera interacao/flags quando painel tambem sumir
            if (style == 0 || !FriskPanel::IsVisible())
            {
                g_blockInteractions = false;
                auto p = Peds::GetPed(pedRef);
                if (p && Peds::IsValid(p))
                    p->flags.isBeingFrisked = false;
                RestoreWeaponInHand(pedRef);
                Partners::OnFriskEnded();
            }
        });
    }
}

void FriskWindow::ShowPedPopup(Ped* ped)
{
    if (!ped) return;
    ped->flags.hasBeenFrisked = true;

    // Estilo 0 = so menu classico: nao abre menu sozinho (bloquearia o jogo). Estilos 1 e 2 = pop-up do painel.
    if (!FriskPanel::UsePanel()) return;

    std::vector<std::string> items;
    CollectPedItems(ped, items);
    if (items.empty())
        items.push_back(GetTranslatedText("t_nothing_here"));

    FriskPanel::SetOnClosed(nullptr);   // sem callback pendente de outra revista
    FriskPanel::Show(items, "Individuo - itens encontrados");
}

void FriskWindow::OpenForVehicle(Vehicle* vehicle)
{
    if (!vehicle) return;
    vehicle->flags.hasBeenFrisked = true;

    int style = FRISK_UI_STYLE;
    if (style < 0) style = 0;
    if (style > 2) style = 2;

    vehicle->TryInitializeCarInventory();
    std::vector<std::string> items;
    CollectVehicleItems(vehicle, items);

    g_blockInteractions = true;

    if (style == 1 || style == 2)
    {
        FriskPanel::SetOnClosed([style]() {
            if (style == 1)
                g_blockInteractions = false;
        });
        FriskPanel::Show(items, "Veiculo - itens encontrados");
    }

    if (style == 0 || style == 2)
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_vehicle_search"));

        if (items.empty())
            window->AddText(GetTranslatedText("t_nothing_in_vehicle"));

        for (const auto& text : items)
        {
            auto button = window->AddButton(text);
            button->onClick->Add([](){});
        }

        auto button = window->AddButton("~y~" + GetTranslatedText("close"));
        button->onClick->Add([window, style]() {
            window->Close();
            if (style == 0 || !FriskPanel::IsVisible())
                g_blockInteractions = false;
        });
    }
}



static std::string FindInventoryId(const InventoryItem& item, bool car)
{
    auto def = item.GetDefinition();
    if (!def) return "";
    auto& map = car ? InventoryItemManager::carItemDefinitions : InventoryItemManager::itemDefinitions;
    for (auto& kv : map)
    {
        if (kv.second == def)
            return kv.first;
    }
    return "";
}

void FriskWindow::OpenSeizeForPed(Ped* ped)
{
    if (!ped || !Peds::IsValid(ped)) return;

    const auto& invItems = ped->inventory.GetItems();
    // copia para lista editavel de selecao
    struct Row { std::string id; std::string label; bool selected; };
    static std::vector<Row> rows;
    rows.clear();
    for (const auto& item : invItems)
    {
        auto def = item.GetDefinition();
        if (!def) continue;
        std::string id = FindInventoryId(item, false);
        if (id.empty()) continue;
        rows.push_back({ id, FormatAmount(*def, item.GetAmount()), false });
    }

    int pedRef = ped->ref;
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_impound"));

    if (rows.empty())
    {
        window->AddText(GetTranslatedText("t_nothing_here"));
    }
    else
    {
        for (size_t i = 0; i < rows.size(); i++)
            window->AddCheckbox(rows[i].label, &rows[i].selected);
    }

    {
        auto btn = window->AddButton(GetTranslatedText("t_impound"));
        btn->onClick->Add([window, pedRef]() {
            int count = 0;
            auto p = Peds::GetPed(pedRef);
            if (p && Peds::IsValid(p))
            {
                for (auto& r : rows)
                {
                    if (!r.selected) continue;
                    p->inventory.RemoveItem(r.id);
                    count++;
                }
            }
            window->Close();
            if (count > 0)
                BottomMessage::SetMessage(GetTranslatedText("t_impounded_prefix") + std::to_string(count) + GetTranslatedText("t_impounded_suffix"), 3000);
            else
                BottomMessage::SetMessage(GetTranslatedText("t_no_item_selected"), 2500);
        });
    }

    {
        auto btn = window->AddButton("~y~" + GetTranslatedText("t_back"));
        btn->onClick->Add([window, pedRef]() {
            window->Close();
            auto p = Peds::GetPed(pedRef);
            if (p && Peds::IsValid(p))
                Pullover::OpenPedMenu(p);
        });
    }
}

void FriskWindow::OpenSeizeForVehicle(Vehicle* vehicle)
{
    if (!vehicle || !Vehicles::IsValid(vehicle)) return;

    vehicle->TryInitializeCarInventory();
    const auto& invItems = vehicle->inventory.GetItems();
    struct Row { std::string id; std::string label; bool selected; };
    static std::vector<Row> rows;
    rows.clear();
    for (const auto& item : invItems)
    {
        auto def = item.GetDefinition();
        if (!def) continue;
        std::string id = FindInventoryId(item, true);
        if (id.empty()) continue;
        rows.push_back({ id, FormatAmount(*def, item.GetAmount()), false });
    }

    int vehRef = vehicle->ref;
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_impound"));

    if (rows.empty())
        window->AddText(GetTranslatedText("t_nothing_in_vehicle"));
    else
    {
        for (size_t i = 0; i < rows.size(); i++)
            window->AddCheckbox(rows[i].label, &rows[i].selected);
    }

    {
        auto btn = window->AddButton(GetTranslatedText("t_impound"));
        btn->onClick->Add([window, vehRef]() {
            int count = 0;
            auto v = Vehicles::GetVehicle(vehRef);
            if (v && Vehicles::IsValid(v) && CAR_DEFINED(v->ref))
            {
                for (auto& r : rows)
                {
                    if (!r.selected) continue;
                    v->inventory.RemoveItem(r.id);
                    count++;
                }
            }
            window->Close();
            if (count > 0)
                BottomMessage::SetMessage(GetTranslatedText("t_impounded_prefix") + std::to_string(count) + GetTranslatedText("t_impounded_suffix"), 3000);
            else
                BottomMessage::SetMessage(GetTranslatedText("t_no_item_selected"), 2500);
        });
    }

    {
        auto btn = window->AddButton("~y~" + GetTranslatedText("t_back"));
        btn->onClick->Add([window, vehRef]() {
            window->Close();
            auto v = Vehicles::GetVehicle(vehRef);
            if (v && Vehicles::IsValid(v))
                Pullover::OpenVehicleMenu(v);
        });
    }
}
