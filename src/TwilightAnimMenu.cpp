#include "TwilightAnimMenu.h"
#include "TestWindow.h"
#include "BottomMessage.h"
#include "pch.h"
#include "Weapons.h"

#include <fstream>
#include <sstream>
#include <algorithm>
#include <vector>
#include <map>
#include <sys/stat.h>

namespace
{
    std::string ConfigDir()
    {
        const char* root = aml->GetAndroidDataRootPath();
        return std::string(root ? root : ".") + "/configs/animationCapTwilight007";
    }

    std::string IniPath()
    {
        return ConfigDir() + "/captwilight007.ini";
    }

    std::string Trim(std::string s)
    {
        while (!s.empty() && (s.front()==' '||s.front()=='\t'||s.front()=='\r')) s.erase(s.begin());
        while (!s.empty() && (s.back()==' '||s.back()=='\t'||s.back()=='\r')) s.pop_back();
        return s;
    }

    std::string Lower(std::string s)
    {
        for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        return s;
    }

    // 0=base, 1=B ... 10=K, 11=IFP padrao
    static const int kNumLetterVariants = 11; // base + B..K
    static const int kIfpIndex = 11;
    static const int kSlotCount = 12;

    struct TwilightCfg
    {
        bool installed = false;
        bool master = true;
        bool carEnabled = true, bikeEnabled = true, heliEnabled = true;
        bool p2 = true, p3 = true, p4 = true;
        bool bikeP = true;
        bool heliP2 = true, heliP3 = true, heliP4 = true;
        int rot2 = 0, rot3 = 0, rot4 = 0;
        int bikeRot = 0, heliRot2 = 0, heliRot3 = 0, heliRot4 = 0;
        // IDs do INI — nao regenerar defaults no Save se o usuario apagou
        std::string carIds = "596,597,598,599,490,528,427";
        std::string bikeIds = "523";
        std::string heliIds = "497";
        bool sel2[kSlotCount] = {};
        bool sel3[kSlotCount] = {};
        bool sel4[kSlotCount] = {};
        bool selBike[kSlotCount] = {};
        bool selHeli2[kSlotCount] = {};
        bool selHeli3[kSlotCount] = {};
        bool selHeli4[kSlotCount] = {};
        // item por anim: 0=nenhum, 10=radio, 11=prancheta, outros=weaponId
        int item2[kSlotCount] = {};
        int item3[kSlotCount] = {};
        int item4[kSlotCount] = {};
        int itemBike[kSlotCount] = {};

        bool showWidget = false;
        int widgetX = 1700, widgetY = 90, widgetSize = 150, widgetStep = 10;

        TwilightCfg()
        {
            sel2[0] = true;
            sel3[0] = true;
            sel4[0] = true;
            selBike[0] = true;
            selHeli2[0] = true;
            selHeli3[0] = true;
            selHeli4[0] = true;
        }
    };

    // idx 0 = TW_car_pN, idx 1 = TW_car_pNB ... idx 10 = TW_car_pNK
    std::string VariantNameStr(int seat, int idx)
    {
        char buf[48];
        if (seat == 12)
        {
            // Moto: TW_bike_P, TW_bike_PB ... TW_bike_PK
            if (idx <= 0) snprintf(buf, sizeof(buf), "TW_bike_P");
            else if (idx <= 10) snprintf(buf, sizeof(buf), "TW_bike_P%c", (char)('A' + idx));
            else snprintf(buf, sizeof(buf), "IFP_PADRAO");
            return buf;
        }
        if (seat >= 22 && seat <= 24)
        {
            int n = seat - 20; // 2,3,4
            if (idx <= 0) snprintf(buf, sizeof(buf), "TW_heli_P%d", n);
            else if (idx <= 10) snprintf(buf, sizeof(buf), "TW_heli_P%d%c", n, (char)('A' + idx));
            else snprintf(buf, sizeof(buf), "IFP_PADRAO");
            return buf;
        }
        if (idx <= 0)
            snprintf(buf, sizeof(buf), "TW_car_p%d", seat);
        else if (idx <= 10)
            snprintf(buf, sizeof(buf), "TW_car_p%d%c", seat, (char)('A' + idx));
        else
            snprintf(buf, sizeof(buf), "IFP_PADRAO");
        return buf;
    }

    std::string VariantLabel(int seat, int idx)
    {
        if (idx == kIfpIndex)
            return "IFP padrao (sentada do jogo)";
        if (idx <= 0)
            return VariantNameStr(seat, 0) + " (base)";
        return VariantNameStr(seat, idx);
    }

    void ParseAnimList(const std::string& val, bool out[kSlotCount], int seat)
    {
        for (int i = 0; i < kSlotCount; i++) out[i] = false;
        if (val.empty())
        {
            // vazio de proposito = nenhuma TW (AnimTW usa CAR_sitp)
            return;
        }
        std::stringstream ss(val);
        std::string part;
        while (std::getline(ss, part, ','))
        {
            part = Trim(part);
            std::string low = Lower(part);
            if (low == "ifp_padrao" || low == "ifp_default" || low == "default" || low == "ifp padrao")
                out[kIfpIndex] = true;
            else
            {
                for (int i = 0; i < kNumLetterVariants; i++)
                {
                    if (part == VariantNameStr(seat, i) || low == Lower(VariantNameStr(seat, i)))
                        out[i] = true;
                }
            }
        }
        // lista vazia permitida (CAR_sitp no AnimTW)
    }

    void ParseItemMap(const std::string& val, int out[kSlotCount], int seat)
    {
        for (int i = 0; i < kSlotCount; i++) out[i] = 0;
        if (val.empty()) return;
        std::stringstream ss(val);
        std::string part;
        while (std::getline(ss, part, ','))
        {
            part = Trim(part);
            auto colon = part.find(':');
            if (colon == std::string::npos) continue;
            std::string name = Trim(part.substr(0, colon));
            std::string ids = Trim(part.substr(colon + 1));
            int id = 0;
            try { id = std::stoi(ids); } catch (...) { id = 0; }
            std::string low = Lower(name);
            if (low == "ifp_padrao" || low == "ifp_default" || low == "default")
                out[kIfpIndex] = id;
            else
            {
                for (int i = 0; i < kNumLetterVariants; i++)
                {
                    if (name == VariantNameStr(seat, i) || low == Lower(VariantNameStr(seat, i)))
                    {
                        out[i] = id;
                        break;
                    }
                }
            }
        }
    }

    std::string BuildAnimList(const bool sel[kSlotCount], int seat)
    {
        std::string r;
        for (int i = 0; i < kNumLetterVariants; i++)
        {
            if (!sel[i]) continue;
            if (!r.empty()) r += ",";
            r += VariantNameStr(seat, i);
        }
        if (sel[kIfpIndex])
        {
            if (!r.empty()) r += ",";
            r += "IFP_PADRAO";
        }
        // r vazio = nenhuma anim TW selecionada
        return r;
    }

    std::string BuildItemMap(const bool sel[kSlotCount], const int items[kSlotCount], int seat)
    {
        std::string r;
        auto append = [&](int idx) {
            if (!sel[idx] || items[idx] <= 0) return;
            if (!r.empty()) r += ",";
            r += (idx == kIfpIndex ? "IFP_PADRAO" : VariantNameStr(seat, idx));
            r += ":";
            r += std::to_string(items[idx]);
        };
        for (int i = 0; i < kNumLetterVariants; i++) append(i);
        append(kIfpIndex);
        return r;
    }

    TwilightCfg LoadCfg()
    {
        TwilightCfg c;
        std::ifstream in(IniPath());
        if (!in.is_open())
            return c;

        // compat: radio/weapon lists antigas
        bool radio2[kSlotCount] = {}, radio3[kSlotCount] = {}, radio4[kSlotCount] = {};
        bool wpn2[kSlotCount] = {}, wpn3[kSlotCount] = {}, wpn4[kSlotCount] = {};
        int wid2 = 0, wid3 = 0, wid4 = 0;
        bool gotHand2 = false, gotHand3 = false, gotHand4 = false;

        std::string line;
        while (std::getline(in, line))
        {
            line = Trim(line);
            if (line.empty() || line[0] == '#' || line[0] == ';') continue;
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = Lower(Trim(line.substr(0, eq)));
            std::string val = Trim(line.substr(eq + 1));

            if (key == "installed")
                c.installed = (val == "1" || val == "true" || val == "on" || val == "yes");
            else if (key == "show_widget" || key == "widget")
                c.showWidget = !(val == "0" || val == "false" || val == "off" || val == "no");
            else if (key == "widget_x") { try { c.widgetX = std::stoi(val); } catch (...) {} }
            else if (key == "widget_y") { try { c.widgetY = std::stoi(val); } catch (...) {} }
            else if (key == "widget_size") { try { c.widgetSize = std::stoi(val); } catch (...) {} }
            else if (key == "widget_step") { try { c.widgetStep = std::stoi(val); if (c.widgetStep < 1) c.widgetStep = 1; } catch (...) {} }
            else if (key == "enabled" || key == "master" || key == "anim_modificada" || key == "animacao_modificada")
                c.master = !(val == "0" || val == "false" || val == "off" || val == "no");
            else if (key == "anim_p2" || key == "animp2" || key == "tw_car_p2")
                c.p2 = !(val == "0" || val == "false" || val == "off" || val == "no");
            else if (key == "anim_p3" || key == "animp3" || key == "tw_car_p3")
                c.p3 = !(val == "0" || val == "false" || val == "off" || val == "no");
            else if (key == "anim_p4" || key == "animp4" || key == "tw_car_p4")
                c.p4 = !(val == "0" || val == "false" || val == "off" || val == "no");
            else if (key == "anim_bike" || key == "anim_moto")
                c.bikeP = !(val == "0" || val == "false" || val == "off" || val == "no");
            else if (key == "bike_rotate_sec" || key == "rotate_bike")
            {
                try { c.bikeRot = std::stoi(val); } catch (...) {}
                if (c.bikeRot < 0) c.bikeRot = 0;
                if (c.bikeRot > 500) c.bikeRot = 500;
            }
            else if (key == "p2_rotate_sec" || key == "p2_rot" || key == "rotate_p2")
            {
                try { c.rot2 = std::stoi(val); } catch (...) {}
                if (c.rot2 < 0) c.rot2 = 0;
                if (c.rot2 > 500) c.rot2 = 500;
            }
            else if (key == "p3_rotate_sec" || key == "p3_rot" || key == "rotate_p3")
            {
                try { c.rot3 = std::stoi(val); } catch (...) {}
                if (c.rot3 < 0) c.rot3 = 0;
                if (c.rot3 > 500) c.rot3 = 500;
            }
            else if (key == "p4_rotate_sec" || key == "p4_rot" || key == "rotate_p4")
            {
                try { c.rot4 = std::stoi(val); } catch (...) {}
                if (c.rot4 < 0) c.rot4 = 0;
                if (c.rot4 > 500) c.rot4 = 500;
            }
            else if (key == "p2_anims") ParseAnimList(val, c.sel2, 2);
            else if (key == "p3_anims") ParseAnimList(val, c.sel3, 3);
            else if (key == "p4_anims") ParseAnimList(val, c.sel4, 4);
            else if (key == "bike_anims" || key == "moto_anims") ParseAnimList(val, c.selBike, 12);
            else if (key == "bike_hand_items" || key == "moto_hand_items") ParseItemMap(val, c.itemBike, 12);
            else if (key == "heli_p2_anims" || key == "heli_anims_p2") ParseAnimList(val, c.selHeli2, 22);
            else if (key == "heli_p3_anims" || key == "heli_anims_p3") ParseAnimList(val, c.selHeli3, 23);
            else if (key == "heli_p4_anims" || key == "heli_anims_p4") ParseAnimList(val, c.selHeli4, 24);
            else if (key == "p2_hand_items" || key == "hand_items_p2")
            { ParseItemMap(val, c.item2, 2); gotHand2 = true; }
            else if (key == "p3_hand_items" || key == "hand_items_p3")
            { ParseItemMap(val, c.item3, 3); gotHand3 = true; }
            else if (key == "p4_hand_items" || key == "hand_items_p4")
            { ParseItemMap(val, c.item4, 4); gotHand4 = true; }
            else if (key == "p2_radio_anims") ParseAnimList(val, radio2, 2);
            else if (key == "p3_radio_anims") ParseAnimList(val, radio3, 3);
            else if (key == "p4_radio_anims") ParseAnimList(val, radio4, 4);
            else if (key == "p2_weapon_anims") ParseAnimList(val, wpn2, 2);
            else if (key == "p3_weapon_anims") ParseAnimList(val, wpn3, 3);
            else if (key == "p4_weapon_anims") ParseAnimList(val, wpn4, 4);
            else if (key == "p2_weapon_id") { try { wid2 = std::stoi(val); } catch (...) {} }
            else if (key == "p3_weapon_id") { try { wid3 = std::stoi(val); } catch (...) {} }
            else if (key == "p4_weapon_id") { try { wid4 = std::stoi(val); } catch (...) {} }
        }

        // Compat: se nao tem hand_items, monta a partir de radio/weapon
        auto mergeCompat = [](bool gotHand, int items[kSlotCount], const bool radio[kSlotCount],
                              const bool wpn[kSlotCount], int wid) {
            if (gotHand) return;
            for (int i = 0; i < kSlotCount; i++)
            {
                if (radio[i]) items[i] = 10;
                else if (wpn[i] && wid > 0) items[i] = wid;
            }
        };
        mergeCompat(gotHand2, c.item2, radio2, wpn2, wid2);
        mergeCompat(gotHand3, c.item3, radio3, wpn3, wid3);
        mergeCompat(gotHand4, c.item4, radio4, wpn4, wid4);

        // installed ja foi lido da chave installed= no INI (nao forcar true so porque o arquivo existe)

        // 2a passagem: IDs de veiculo por secao (nao regenerar no Save)
        {
            std::ifstream in2(IniPath());
            std::string sec, line2;
            while (in2.is_open() && std::getline(in2, line2))
            {
                while (!line2.empty() && (line2.front()==' '||line2.front()=='\t'||line2.front()=='\r'))
                    line2.erase(line2.begin());
                while (!line2.empty() && (line2.back()==' '||line2.back()=='\t'||line2.back()=='\r'))
                    line2.pop_back();
                if (line2.empty() || line2[0]==';' || line2[0]=='#') continue;
                if (line2[0]=='[')
                {
                    sec = line2.substr(1);
                    if (!sec.empty() && sec.back()==']') sec.pop_back();
                    for (auto& ch : sec)
                        if (ch>='A'&&ch<='Z') ch = (char)(ch-'A'+'a');
                    continue;
                }
                auto eq = line2.find('=');
                if (eq == std::string::npos) continue;
                std::string key = line2.substr(0, eq);
                std::string val = line2.substr(eq + 1);
                while (!key.empty() && (key.front()==' '||key.front()=='\t')) key.erase(key.begin());
                while (!key.empty() && (key.back()==' '||key.back()=='\t')) key.pop_back();
                while (!val.empty() && (val.front()==' '||val.front()=='\t')) val.erase(val.begin());
                while (!val.empty() && (val.back()==' '||val.back()=='\t'||val.back()=='\r')) val.pop_back();
                for (auto& ch : key)
                    if (ch>='A'&&ch<='Z') ch = (char)(ch-'A'+'a');
                if (key == "ids")
                {
                    if (sec == "carros" || sec == "cars") c.carIds = val;
                    else if (sec == "motos" || sec == "bikes") c.bikeIds = val;
                    else if (sec == "helicopteros" || sec == "heli" || sec == "helicopters") c.heliIds = val;
                }
                else if (key == "enabled")
                {
                    bool on = !(val == "0" || val == "false" || val == "off" || val == "no");
                    if (sec == "carros" || sec == "cars") c.carEnabled = on;
                    else if (sec == "motos" || sec == "bikes") c.bikeEnabled = on;
                    else if (sec == "helicopteros" || sec == "heli" || sec == "helicopters") c.heliEnabled = on;
                }
            }
        }
        return c;
    }

    // Chaves do mod de animacao que este menu NAO edita: precisam sobreviver ao SaveCfg
    // (o arquivo e reescrito do zero e elas voltavam para o padrao, ex.: Player anim OFF).
    std::string ReadPreservedKeys(const std::string& path)
    {
        static const char* kKeep[] = {
            "apply_on_player", "aplicar_animacao_player", "aplicar_no_player",
            "apply_npc_vehicles", "aplicar_veiculos_npc", "npc_vehicles",
            "experimental_last_vehicle", "ultimo_veiculo_passageiro",
            "anim_heli_p2", "anim_heli_p3", "anim_heli_p4",
            "heli_p2_rotate_sec", "heli_p3_rotate_sec", "heli_p4_rotate_sec",
            "win_x", "win_y", "log", "installed"
        };
        std::ifstream in(path);
        std::string line, kept;
        while (std::getline(in, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key;
            for (char c : line.substr(0, eq))
                if (c != ' ' && c != '\t')
                    key.push_back((c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c);
            for (const char* k : kKeep)
                if (key == k) { kept += line + "\n"; break; }
        }
        return kept;
    }

    void SaveCfg(const TwilightCfg& c)
    {
        mkdir(ConfigDir().c_str(), 0777);
        const std::string preserved = ReadPreservedKeys(IniPath()); // ler ANTES de truncar
        std::ofstream out(IniPath());
        if (!out.is_open()) return;
        // installed so e gravado pelo mod de animacao, nao pela policia
        // (evita falso positivo em IsAnimModInstalled)
        out << "show_widget = " << (c.showWidget ? 1 : 0) << "\n";
        out << "widget_x = " << c.widgetX << "\n";
        out << "widget_y = " << c.widgetY << "\n";
        out << "widget_size = " << c.widgetSize << "\n";
        out << "widget_step = " << c.widgetStep << "\n";
        out << "enabled = " << (c.master ? 1 : 0) << "\n";
        out << "master_enabled = " << (c.master ? 1 : 0) << "\n";
        out << "anim_p2 = " << (c.p2 ? 1 : 0) << "\n";
        out << "anim_p3 = " << (c.p3 ? 1 : 0) << "\n";
        out << "anim_p4 = " << (c.p4 ? 1 : 0) << "\n";
        out << "anim_bike = " << ((c.bikeEnabled && c.bikeP) ? 1 : 0) << "\n";
        out << "p2_rotate_sec = " << c.rot2 << "\n";
        out << "p3_rotate_sec = " << c.rot3 << "\n";
        out << "p4_rotate_sec = " << c.rot4 << "\n";
        out << "bike_rotate_sec = " << c.bikeRot << "\n";
        out << "p2_anims = " << BuildAnimList(c.sel2, 2) << "\n";
        out << "p3_anims = " << BuildAnimList(c.sel3, 3) << "\n";
        out << "p4_anims = " << BuildAnimList(c.sel4, 4) << "\n";
        out << "p2_hand_items = " << BuildItemMap(c.sel2, c.item2, 2) << "\n";
        out << "p3_hand_items = " << BuildItemMap(c.sel3, c.item3, 3) << "\n";
        out << "p4_hand_items = " << BuildItemMap(c.sel4, c.item4, 4) << "\n";
        out << "bike_anims = " << BuildAnimList(c.selBike, 12) << "\n";
        out << "bike_hand_items = " << BuildItemMap(c.selBike, c.itemBike, 12) << "\n";
        out << "heli_p2_anims = " << BuildAnimList(c.selHeli2, 22) << "\n";
        out << "heli_p3_anims = " << BuildAnimList(c.selHeli3, 23) << "\n";
        out << "heli_p4_anims = " << BuildAnimList(c.selHeli4, 24) << "\n";
        out << "menu_open = 0\n";
        out << preserved;
        out << "\n";
        out << "[carros]\n";
        out << "enabled = " << (c.carEnabled ? 1 : 0) << "\n";
        out << "ids = " << c.carIds << "\n";
        out << "\n";
        out << "[motos]\n";
        out << "enabled = " << (c.bikeEnabled ? 1 : 0) << "\n";
        out << "ids = " << c.bikeIds << "\n";
        out << "\n";
        out << "[helicopteros]\n";
        out << "enabled = " << (c.heliEnabled ? 1 : 0) << "\n";
        out << "ids = " << c.heliIds << "\n";
    }

    void SetMenuOpenFlag(bool open)
    {
        // atualiza so a linha menu_open sem reescrever tudo
        std::string path = IniPath();
        std::ifstream in(path);
        std::string content;
        if (in.is_open()) {
            std::stringstream ss; ss << in.rdbuf(); content = ss.str(); in.close();
        }
        const std::string key = "menu_open";
        std::string line = std::string("menu_open = ") + (open ? "1" : "0");
        auto pos = content.find("menu_open");
        if (pos != std::string::npos) {
            auto end = content.find('\n', pos);
            if (end == std::string::npos) end = content.size();
            content.replace(pos, end - pos, line);
        } else {
            if (!content.empty() && content.back() != '\n') content += '\n';
            content += line + "\n";
        }
        std::ofstream out(path, std::ios::trunc);
        if (out.is_open()) out << content;
    }

    TwilightCfg g_edit;

    void OpenSeatMenu(int seat);
    void OpenAnimListMenu(int seat);
    void OpenAnimDetailMenu(int seat, int variantIdx);

    bool& SeatEnabled(int seat)
    {
        if (seat == 12) return g_edit.bikeP;
        if (seat == 22) return g_edit.heliP2;
        if (seat == 23) return g_edit.heliP3;
        if (seat == 24) return g_edit.heliP4;
        if (seat == 3) return g_edit.p3;
        if (seat == 4) return g_edit.p4;
        return g_edit.p2;
    }
    int& SeatRot(int seat)
    {
        if (seat == 12) return g_edit.bikeRot;
        if (seat == 22) return g_edit.heliRot2;
        if (seat == 23) return g_edit.heliRot3;
        if (seat == 24) return g_edit.heliRot4;
        if (seat == 3) return g_edit.rot3;
        if (seat == 4) return g_edit.rot4;
        return g_edit.rot2;
    }
    bool* SeatSel(int seat)
    {
        // SEPARADO: carro P2 != moto != heli
        if (seat == 12) return g_edit.selBike;
        if (seat == 22) return g_edit.selHeli2;
        if (seat == 23) return g_edit.selHeli3;
        if (seat == 24) return g_edit.selHeli4;
        if (seat == 3) return g_edit.sel3;
        if (seat == 4) return g_edit.sel4;
        return g_edit.sel2;
    }
    int* SeatItems(int seat)
    {
        if (seat == 12) return g_edit.itemBike;
        if (seat == 3) return g_edit.item3;
        if (seat == 4) return g_edit.item4;
        return g_edit.item2;
    }

    void OpenCarCategoryMenu();
    void OpenBikeCategoryMenu();
    void OpenHeliCategoryMenu();
    void OpenMainTwilightMenu();
    void OpenWidgetMenu();

    void OpenWidgetMenu()
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 900, "Widget");

        auto opt = window->AddOptions(GetTranslatedText("t_show_widget"));
        opt->AddOption("OFF", 0);
        opt->AddOption("ON", 1);
        opt->SetOptionIndex(g_edit.showWidget ? 1 : 0);
        opt->onOptionChange->Add([opt]() {
            g_edit.showWidget = (opt->GetCurrentOptionValue() != 0);
            SaveCfg(g_edit);
        });

        // Passo fixo 1/5/10/20/50/100 (igual widgets do policia)
        static const int kSteps[] = {1, 5, 10, 20, 50, 100};
        {
            int cur = 2;
            for (int i = 0; i < 6; i++) if (kSteps[i] == g_edit.widgetStep) cur = i;
            if (g_edit.widgetStep != 1 && g_edit.widgetStep != 5 && g_edit.widgetStep != 10
                && g_edit.widgetStep != 20 && g_edit.widgetStep != 50 && g_edit.widgetStep != 100)
                g_edit.widgetStep = 10;
            auto* optStep = window->AddOptions(GetTranslatedText("t_step"));
            for (int i = 0; i < 6; i++) {
                char buf[16]; snprintf(buf, sizeof(buf), "%d", kSteps[i]);
                optStep->AddOption(buf, kSteps[i]);
            }
            optStep->SetOptionIndex(cur);
            optStep->onOptionChange->Add([optStep]() {
                g_edit.widgetStep = optStep->GetCurrentOptionValue();
                if (g_edit.widgetStep < 1) g_edit.widgetStep = 10;
                SaveCfg(g_edit);
            });
        }

        // IntRange do MenuSZK anda de 1 em 1; StepApply multiplica pelo passo
        static int lastX, lastY, lastSz;
        lastX = g_edit.widgetX; lastY = g_edit.widgetY; lastSz = g_edit.widgetSize;
        auto stepApply = [](int* value, int* last) {
            int step = g_edit.widgetStep > 0 ? g_edit.widgetStep : 10;
            int cur = *value;
            if (cur == *last + 1) *value = *last + step;
            else if (cur == *last - 1) *value = *last - step;
            *last = *value;
        };

        auto ix = window->AddIntRange(GetTranslatedText("t_position_x"), &g_edit.widgetX, -99999, 99999);
        if (ix) ix->onOptionChange->Add([stepApply]() {
            stepApply(&g_edit.widgetX, &lastX);
            SaveCfg(g_edit);
        });
        auto iy = window->AddIntRange(GetTranslatedText("t_position_y"), &g_edit.widgetY, -99999, 99999);
        if (iy) iy->onOptionChange->Add([stepApply]() {
            stepApply(&g_edit.widgetY, &lastY);
            SaveCfg(g_edit);
        });
        auto isz = window->AddIntRange(GetTranslatedText("t_size"), &g_edit.widgetSize, 1, 99999);
        if (isz) isz->onOptionChange->Add([stepApply]() {
            stepApply(&g_edit.widgetSize, &lastSz);
            if (g_edit.widgetSize < 1) g_edit.widgetSize = 1;
            SaveCfg(g_edit);
        });

        auto back = window->AddButton(GetTranslatedText("t_back_yellow"));
        back->onClick->Add([window]() {
            SaveCfg(g_edit);
            window->Close();
            OpenMainTwilightMenu();
        });
    }

    void OpenMainTwilightMenu()
    {
        SetMenuOpenFlag(true);
        g_edit = LoadCfg();
        // Menu sempre em portugues (sem depender de idioma do policia)
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 900,
                                            "Animacao Twilight");

        auto optMaster = window->AddOptions(GetTranslatedText("t_modified_animation"));
        optMaster->AddOption("OFF", 0);
        optMaster->AddOption("ON", 1);
        optMaster->SetOptionIndex(g_edit.master ? 1 : 0);
        optMaster->onOptionChange->Add([optMaster]() {
            g_edit.master = (optMaster->GetCurrentOptionValue() != 0);
            SaveCfg(g_edit);
        });

        auto bCar = window->AddButton(GetTranslatedText("t_cars"));
        bCar->onClick->Add([window]() {
            SaveCfg(g_edit);
            window->Close();
            OpenCarCategoryMenu();
        });
        auto bBike = window->AddButton(GetTranslatedText("t_bikes"));
        bBike->onClick->Add([window]() {
            SaveCfg(g_edit);
            window->Close();
            OpenBikeCategoryMenu();
        });
        auto bHeli = window->AddButton(GetTranslatedText("t_helicopters"));
        bHeli->onClick->Add([window]() {
            SaveCfg(g_edit);
            window->Close();
            OpenHeliCategoryMenu();
        });

        auto bWidget = window->AddButton("Widget");
        bWidget->onClick->Add([window]() {
            SaveCfg(g_edit);
            window->Close();
            OpenWidgetMenu();
        });

        auto back = window->AddButton(GetTranslatedText("t_back_yellow"));
        back->onClick->Add([window]() {
            SaveCfg(g_edit);
            SetMenuOpenFlag(false);
            window->Close();
        });
    }

    void OpenCarCategoryMenu()
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 900,
                                            "Carros");
        auto optEn = window->AddOptions(GetTranslatedText("t_use_modified_animation"));
        optEn->AddOption("OFF", 0);
        optEn->AddOption("ON", 1);
        optEn->SetOptionIndex(g_edit.carEnabled ? 1 : 0);
        optEn->onOptionChange->Add([optEn]() {
            g_edit.carEnabled = (optEn->GetCurrentOptionValue() != 0);
            SaveCfg(g_edit);
        });
        auto b2 = window->AddButton(GetTranslatedText("t_car_seat_p2"));
        b2->onClick->Add([window]() { SaveCfg(g_edit); window->Close(); OpenSeatMenu(2); });
        auto b3 = window->AddButton(GetTranslatedText("t_car_seat_p3"));
        b3->onClick->Add([window]() { SaveCfg(g_edit); window->Close(); OpenSeatMenu(3); });
        auto b4 = window->AddButton(GetTranslatedText("t_car_seat_p4"));
        b4->onClick->Add([window]() { SaveCfg(g_edit); window->Close(); OpenSeatMenu(4); });
        auto back = window->AddButton(GetTranslatedText("t_back_yellow"));
        back->onClick->Add([window]() { SaveCfg(g_edit); window->Close(); OpenMainTwilightMenu(); });
    }

    void OpenBikeCategoryMenu()
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 900,
                                            "Motos");
        auto optEn = window->AddOptions(GetTranslatedText("t_use_modified_animation"));
        optEn->AddOption("OFF", 0);
        optEn->AddOption("ON", 1);
        optEn->SetOptionIndex(g_edit.bikeEnabled ? 1 : 0);
        optEn->onOptionChange->Add([optEn]() {
            g_edit.bikeEnabled = (optEn->GetCurrentOptionValue() != 0);
            if (!g_edit.bikeEnabled)
                g_edit.bikeP = false;
            else
                g_edit.bikeP = true;
            SaveCfg(g_edit);
        });
        auto bP = window->AddButton(std::string(GetTranslatedText("t_bike_passenger")));
        bP->onClick->Add([window]() {
            SaveCfg(g_edit);
            window->Close();
            // Reusa OpenSeatMenu com seat=12 como codigo interno da moto
            OpenSeatMenu(12);
        });
        auto back = window->AddButton(GetTranslatedText("t_back_yellow"));
        back->onClick->Add([window]() { SaveCfg(g_edit); window->Close(); OpenMainTwilightMenu(); });
    }

    void OpenHeliCategoryMenu()
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 900,
                                            "Helicopteros");
        auto optEn = window->AddOptions(GetTranslatedText("t_use_modified_animation"));
        optEn->AddOption("OFF", 0);
        optEn->AddOption("ON", 1);
        optEn->SetOptionIndex(g_edit.heliEnabled ? 1 : 0);
        optEn->onOptionChange->Add([optEn]() {
            g_edit.heliEnabled = (optEn->GetCurrentOptionValue() != 0);
            SaveCfg(g_edit);
        });
        auto b2 = window->AddButton("Heli P2");
        b2->onClick->Add([window]() { SaveCfg(g_edit); window->Close(); OpenSeatMenu(22); });
        auto b3 = window->AddButton("Heli P3");
        b3->onClick->Add([window]() { SaveCfg(g_edit); window->Close(); OpenSeatMenu(23); });
        auto b4 = window->AddButton("Heli P4");
        b4->onClick->Add([window]() { SaveCfg(g_edit); window->Close(); OpenSeatMenu(24); });
        auto back = window->AddButton(GetTranslatedText("t_back_yellow"));
        back->onClick->Add([window]() { SaveCfg(g_edit); window->Close(); OpenMainTwilightMenu(); });
    }

    void OpenSeatMenu(int seat)
    {
        char title[64];
        if (seat == 12)
            snprintf(title, sizeof(title), "%s", "Passageiro moto");
        else if (seat >= 22 && seat <= 24)
            snprintf(title, sizeof(title), "Heli P%d", seat - 20);
        else
            snprintf(title, sizeof(title), "P%d da viatura", seat);
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 900, title);

        auto optEn = window->AddOptions(GetTranslatedText("t_use_modified_animation"));
        optEn->AddOption("OFF", 0);
        optEn->AddOption("ON", 1);
        optEn->SetOptionIndex(SeatEnabled(seat) ? 1 : 0);
        optEn->onOptionChange->Add([optEn, seat]() {
            SeatEnabled(seat) = (optEn->GetCurrentOptionValue() != 0);
            SaveCfg(g_edit);
        });

        auto pick = window->AddButton(GetTranslatedText("t_animation_to_use"));
        pick->onClick->Add([window, seat]() {
            SaveCfg(g_edit);
            window->Close();
            OpenAnimListMenu(seat);
        });

        // Tempo de troca: 0, 10, 20 ... 500
        {
            int& rot = SeatRot(seat);
            if (rot < 0) rot = 0;
            if (rot > 500) rot = 500;
            if (rot > 0 && rot % 10 != 0) rot = (rot / 10) * 10;

            auto optRot = window->AddOptions(GetTranslatedText("t_switch_time_seconds"));
            optRot->AddOption("0", 0);
            for (int s = 10; s <= 500; s += 10)
            {
                char buf[16];
                snprintf(buf, sizeof(buf), "%d", s);
                optRot->AddOption(buf, s);
            }
            int idx = (rot <= 0) ? 0 : (rot / 10);
            if (idx > 50) idx = 50;
            optRot->SetOptionIndex(idx);
            optRot->onOptionChange->Add([optRot, seat]() {
                SeatRot(seat) = optRot->GetCurrentOptionValue();
                SaveCfg(g_edit);
            });
        }

        auto back = window->AddButton(GetTranslatedText("t_back_yellow"));
        back->onClick->Add([window, seat]() {
            SaveCfg(g_edit);
            window->Close();
            if (seat == 12) OpenBikeCategoryMenu();
            else if (seat >= 22 && seat <= 24) OpenHeliCategoryMenu();
            else if (seat >= 2 && seat <= 4) OpenCarCategoryMenu();
            else OpenMainTwilightMenu();
        });
    }

    void OpenAnimListMenu(int seat)
    {
        char title[64];
        snprintf(title, sizeof(title), "Animacao a usar P%d", seat);
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 900, title);

        bool* sel = SeatSel(seat);

        for (int idx = 0; idx < kNumLetterVariants; idx++)
        {
            std::string label = VariantLabel(seat, idx);
            if (sel[idx]) label = "~g~" + label;
            auto btn = window->AddButton(label);
            int captured = idx;
            btn->onClick->Add([window, seat, captured]() {
                SaveCfg(g_edit);
                window->Close();
                OpenAnimDetailMenu(seat, captured);
            });
        }

        {
            std::string label = VariantLabel(seat, kIfpIndex);
            if (sel[kIfpIndex]) label = "~g~" + label;
            auto btn = window->AddButton(label);
            btn->onClick->Add([window, seat]() {
                SaveCfg(g_edit);
                window->Close();
                OpenAnimDetailMenu(seat, kIfpIndex);
            });
        }

        auto back = window->AddButton(GetTranslatedText("t_back_yellow"));
        back->onClick->Add([window, seat]() {
            SaveCfg(g_edit);
            window->Close();
            OpenSeatMenu(seat);
        });
    }

    void OpenAnimDetailMenu(int seat, int variantIdx)
    {
        char title[64];
        std::string name = VariantLabel(seat, variantIdx);
        snprintf(title, sizeof(title), "%s", name.c_str());
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 900, title);

        bool* sel = SeatSel(seat);
        int* items = SeatItems(seat);

        // Ativar/desativar esta animacao
        auto optUse = window->AddOptions(GetTranslatedText("t_use_this_animation"));
        optUse->AddOption("OFF", 0);
        optUse->AddOption("ON", 1);
        optUse->SetOptionIndex(sel[variantIdx] ? 1 : 0);
        optUse->onOptionChange->Add([optUse, seat, variantIdx]() {
            SeatSel(seat)[variantIdx] = (optUse->GetCurrentOptionValue() != 0);
            SaveCfg(g_edit);
        });

        // Item / arma na mao
        {
            auto opt = window->AddOptions(GetTranslatedText("t_item_in_hand"));
            opt->AddOption(GetTranslatedText("t_none"), 0);
            opt->AddOption("Radio", 10);
            opt->AddOption(GetTranslatedText("t_clipboard"), 11); // prancheta = weapon id 11
            for (size_t i = 0; i < g_weaponList.size(); i++)
                opt->AddOption(g_weaponList[i].name, g_weaponList[i].weaponId);

            int cur = items[variantIdx];
            int setIdx = 0;
            // find matching option index by scanning values - SetOptionIndex needs index not value
            // MenuSZK typically uses index; store options in order and find index
            int matchIdx = 0;
            if (cur == 10) matchIdx = 1;
            else if (cur == 11 || cur == 2) matchIdx = 2; // 2 legado, 11 real
            else if (cur > 0)
            {
                matchIdx = 3;
                for (size_t i = 0; i < g_weaponList.size(); i++)
                {
                    if (g_weaponList[i].weaponId == cur) { matchIdx = 3 + (int)i; break; }
                }
            }
            opt->SetOptionIndex(matchIdx);
            opt->onOptionChange->Add([opt, seat, variantIdx]() {
                SeatItems(seat)[variantIdx] = opt->GetCurrentOptionValue();
                SaveCfg(g_edit);
            });
        }

        auto apply = window->AddButton(GetTranslatedText("t_apply_green"));
        apply->onClick->Add([window, seat]() {
            SaveCfg(g_edit);
            BottomMessage::SetMessage(GetTranslatedText("t_apply"), 1500);
            window->Close();
            OpenAnimListMenu(seat);
        });

        auto back = window->AddButton(GetTranslatedText("t_back_yellow"));
        back->onClick->Add([window, seat]() {
            SaveCfg(g_edit);
            window->Close();
            OpenAnimListMenu(seat);
        });
    }
}

bool TwilightAnimMenu::IsAnimModInstalled()
{
    // Prioridade: AML HasMod (GUID do AnimCaptwilight)
    if (aml) {
        if (aml->HasMod("com.twilight.animcaptwilight"))
            return true;
    }
    // Fallback: INI so conta se installed=1 (escrito pelo mod de animacao)
    std::ifstream in(IniPath());
    if (!in.is_open()) return false;
    std::string line;
    while (std::getline(in, line))
    {
        line = Trim(line);
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = Lower(Trim(line.substr(0, eq)));
        std::string val = Trim(line.substr(eq + 1));
        if (key == "installed" && (val == "1" || val == "true" || val == "on" || val == "yes"))
            return true;
    }
    return false; // arquivo existe mas sem installed e sem mod = nao instalado
}

void TwilightAnimMenu::OpenFromTestMenu()
{
    if (!TwilightAnimMenu::IsAnimModInstalled())
    {
        BottomMessage::SetMessage(GetTranslatedText("t_anim_mod_missing"), 3000);
        return;
    }
    OpenMainTwilightMenu();
}

void TwilightAnimMenu::ProcessOpenRequest()
{
    // AnimTW widget grava open_menu_request = 1 no mesmo INI
    std::ifstream in(IniPath());
    if (!in.is_open()) return;
    bool request = false;
    std::string content;
    {
        std::stringstream ss; ss << in.rdbuf(); content = ss.str(); in.close();
    }
    std::istringstream iss(content);
    std::string line;
    while (std::getline(iss, line))
    {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = Lower(Trim(line.substr(0, eq)));
        std::string val = Trim(line.substr(eq + 1));
        if (key == "open_menu_request" && (val == "1" || val == "true" || val == "on" || val == "yes"))
            request = true;
    }
    if (!request) return;

    // limpa o pedido
    {
        size_t pos = 0;
        bool found = false;
        while ((pos = content.find("open_menu_request", pos)) != std::string::npos)
        {
            if (pos > 0 && content[pos-1] != '\n' && content[pos-1] != '\r') { pos++; continue; }
            size_t end = content.find('\n', pos);
            if (end == std::string::npos) end = content.size();
            content.replace(pos, end - pos, "open_menu_request = 0");
            found = true;
            break;
        }
        if (!found) content += "\nopen_menu_request = 0\n";
        std::ofstream out(IniPath(), std::ios::trunc);
        if (out.is_open()) out << content;
    }

    if (!TwilightAnimMenu::IsAnimModInstalled())
        return;
    OpenMainTwilightMenu();
}
