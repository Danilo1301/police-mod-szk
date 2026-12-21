#include <chrono>
#include "DocsWindow.h"

#include "BottomMessage.h"
#include "CleoFunctions.h"
#include "Vehicles.h"
#include "Peds.h"
#include "AudioCollection.h"
#include "AudioSequence.h"
#include "RadioSounds.h"
#include "RadioWindow.h"
#include "menuSZK/IAudio.h"
#include "FriskPanel.h"
#include "Names.h"
#include "VoiceSettings.h"

void DocsWindow::ShowRG(Ped* ped)
{
    if (!ped) return;
    int pedRef = ped->ref;

    std::vector<std::string> lines;
    lines.push_back(GetTranslatedText("t_label_name") + ped->name);
    lines.push_back(GetTranslatedText("t_label_id_card") + ped->rg);
    lines.push_back(GetTranslatedText("t_label_tax_id") + ped->cpf);
    lines.push_back(GetTranslatedText("t_label_birth_date") + ped->birthDate);

    // Painel: mostra dados do RG e ja inicia consulta automatica
    if (FriskPanel::UsePanel())
    {
        FriskPanel::Show(GetTranslatedText("window_id"), "RG", GetTranslatedText("t_suspect_document"), lines);
        BottomMessage::SetMessage(GetTranslatedText("checking_id"), 5000);
        WAIT(5000, [pedRef]() {
            auto p = Peds::GetPed(pedRef);
            if (!p || !Peds::IsValid(p)) return;
            ShowRGResults(p);
        });
    }
        // -- VOZ RG: 1) NOME  2) apos 3s MANDADO --
    // Log: Group not find N87 = wavs Nxx nao carregados (corrigido no AudioCollection)
    if (VoiceSettings::Id())
    {
        std::string nameCode = ped->nameAudioCode;
        if (nameCode.empty())
            nameCode = Names::GetAudioCode(ped->name);
        const bool wanted = ped->flags.wantedByJustice;

        auto playWarrant = [wanted]() {
            if (wanted)
                BottomMessage::SetMessage(GetTranslatedText("t_open_arrest_warrant"), 4000);
            else
                BottomMessage::SetMessage(GetTranslatedText("suspect_with_no_warrant"), 4000);
            const char* key = wanted ? "mandado_sim" : "mandado_nao";
            AudioVariationGroup* wg = AudioCollection::GetGroup(key);
            if (!wg) return;
            auto wa = wg->GetRandomAudio();
            if (!wa) return;
            // Canal de voz: nao e parado por ocorrencia/callout
            RadioSounds::PlayVoiceDontStop(wa);
        };

        BottomMessage::SetMessage(GetTranslatedText("t_label_name") + ped->name, 3500);

        IAudio* nameAudio = nullptr;
        if (!nameCode.empty())
        {
            AudioVariationGroup* ng = AudioCollection::GetGroup(nameCode);
            if (ng)
                nameAudio = ng->GetRandomAudio();
        }

        if (nameAudio)
        {
            // TOCA O NOME — canal separado (nao interrompe / nao e interrompido por ocorrencia)
            RadioSounds::PlayVoiceDontStop(nameAudio);
            // 3 segundos depois: mandado
            WAIT(3000, [playWarrant]() {
                playWarrant();
            });
        }
        else
        {
            // Sem wav do nome: ainda espera 1s e fala mandado
            WAIT(1000, [playWarrant]() { playWarrant(); });
        }
    }

    if (FriskPanel::UseClassic())
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_id"));

        window->AddText(GetTranslatedText("t_label_name") +  ped->name);
        window->AddText(GetTranslatedText("t_label_id") +  std::to_string(ped->ref));
        window->AddText(GetTranslatedText("t_label_id_card") +  ped->rg);
        window->AddText(GetTranslatedText("t_label_tax_id") +  ped->cpf);
        window->AddText(GetTranslatedText("t_label_birth_date") +  ped->birthDate);

        {
            auto button = window->AddButton(GetTranslatedText("check_id"));
            button->onClick->Add([window, pedRef]() {
                window->Close();
                BottomMessage::SetMessage(GetTranslatedText("checking_id"), 5000);
                WAIT(5000, [pedRef]() {
                    auto p = Peds::GetPed(pedRef);
                    if (!p || !Peds::IsValid(p)) return;
                    ShowRGResults(p);
                });
            });
        }

        {
            auto button = window->AddButton("~y~" + GetTranslatedText("close"));
            button->onClick->Add([window]() {
                window->Close();
            });
        }
    }
}

void DocsWindow::ShowRGResults(Ped* ped)
{
    std::vector<std::string> lines;
    if (ped->flags.wantedByJustice)
        lines.push_back("~r~" + GetTranslatedText("suspect_with_warrant"));
    else
        lines.push_back(GetTranslatedText("suspect_with_no_warrant"));
    lines.push_back(GetTranslatedText("t_label_id_card") + ped->rg);
    lines.push_back(GetTranslatedText("t_label_tax_id") + ped->cpf);
    // Mandado ja no ShowRG



    if (FriskPanel::UsePanel())
        FriskPanel::Show(GetTranslatedText("window_id_results"), "RG", GetTranslatedText("t_query_result"), lines);

    if (FriskPanel::UseClassic())
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_id_results"));

        if (ped->flags.wantedByJustice)
            window->AddText(GetTranslatedText("suspect_with_warrant"));
        else
            window->AddText(GetTranslatedText("suspect_with_no_warrant"));

        {
            auto button = window->AddButton("~y~" + GetTranslatedText("close"));
            button->onClick->Add([window]() {
                window->Close();
            });
        }
    }
}

void DocsWindow::ShowVehicleVisualInfo(Vehicle* vehicle)
{
    if (vehicle == nullptr) return;

    std::vector<std::string> lines;
    lines.push_back(GetTranslatedText("t_label_plate") + vehicle->currentDoc.plate);
    lines.push_back(GetTranslatedText("t_color"));

    // Painel so mostra info; botoes de consulta ficam no menu classico
    if (FriskPanel::UsePanel() && !FriskPanel::UseClassic())
    {
        // estilo so painel: mostra info e oferece consulta automatica por placa
        FriskPanel::Show(GetTranslatedText("window_vehicle"), "VEI", GetTranslatedText("t_visual_data"), lines);
        BottomMessage::SetMessage(GetTranslatedText("checking_plate"), 5000);
        int vehRef = vehicle->ref;
        if (SILENCE_VEHICLE_CHECK_VOICE)
        {
            ShowVehicleResults(vehicle, true);
        }
        else
        {
            IAudio* audio = (audioPlateCheck) ? audioPlateCheck->GetRandomAudio() : nullptr;
            if (audio)
            {
                RadioWindow::RadioAnimBegin();
                RadioSounds::PlayAudioNowDontAttach(audio);
            }
            WaitForAudioFinish(audio, [vehRef]() {
                RadioWindow::RadioAnimEnd();
                auto* v = Vehicles::GetVehicle(vehRef);
                if (!v || !Vehicles::IsValid(v)) return;
                ShowVehicleResults(v, true);
            });
        }
        return;
    }

    if (FriskPanel::UsePanel())
        FriskPanel::Show(GetTranslatedText("window_vehicle"), "VEI", GetTranslatedText("t_visual_data"), lines);

    if (FriskPanel::UseClassic())
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_vehicle"));

        window->AddText(GetTranslatedText("t_label_plate") +  vehicle->currentDoc.plate);
        window->AddText(GetTranslatedText("t_color"));

        {
            auto button = window->AddButton(GetTranslatedText("check_vehicle_by_plate"));
            button->onClick->Add([window, vehicle]() {
                window->Close();
                if (!vehicle || !Vehicles::IsValid(vehicle)) return;
                BottomMessage::SetMessage(GetTranslatedText("checking_plate"), 5000);
                int vehRef = vehicle->ref;
                if (SILENCE_VEHICLE_CHECK_VOICE)
                {
                    auto* v = Vehicles::GetVehicle(vehRef);
                    if (v && Vehicles::IsValid(v))
                        ShowVehicleResults(v, true);
                }
                else
                {
                    IAudio* audio = (audioPlateCheck) ? audioPlateCheck->GetRandomAudio() : nullptr;
                    if (audio)
                    {
                        RadioWindow::RadioAnimBegin();
                        RadioSounds::PlayAudioNowDontAttach(audio);
                    }
                    WaitForAudioFinish(audio, [vehRef]() {
                        RadioWindow::RadioAnimEnd();
                        auto* v = Vehicles::GetVehicle(vehRef);
                        if (!v || !Vehicles::IsValid(v)) return;
                        ShowVehicleResults(v, true);
                    });
                }
            });
        }

        {
            auto button = window->AddButton("~y~" + GetTranslatedText("close"));
            button->onClick->Add([window]() {
                window->Close();
            });
        }
    }
}

void DocsWindow::ShowVehicleResults(Vehicle* vehicle, bool byPlate, bool autoChassis)
{
    // Anti-duplicacao: ignora chamada repetida (mesmo veiculo/modo) em ate 3s (voz e janela duplicadas)
    {
        static int s_lastRef = -1;
        static bool s_lastMode = false;
        static long long s_lastMs = 0;
        long long nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        int curRef = vehicle ? vehicle->ref : -2;
        if (curRef == s_lastRef && byPlate == s_lastMode && (nowMs - s_lastMs) < 3000)
            return;
        s_lastRef = curRef; s_lastMode = byPlate; s_lastMs = nowMs;
    }
    auto doc = byPlate ? vehicle->currentDoc : vehicle->originalDoc;

    std::vector<std::string> lines;
    lines.push_back("Placa: " + doc.plate);
    lines.push_back("Chassi: " + doc.chassis);

    if (doc.isStolen)
        lines.push_back("~r~" + GetTranslatedText("vehicle_stolen"));
    else
        lines.push_back(GetTranslatedText("vehicle_not_stolen"));

    if (doc.isDocumentExpired)
        lines.push_back("~r~" + GetTranslatedText("vehicle_doc_expired"));
    else
        lines.push_back(GetTranslatedText("vehicle_doc_ok"));

    if (vehicle->flags.swappedPlate)
        lines.push_back("~r~" + GetTranslatedText("vehicle_caracteristics_not_ok"));
    else
        lines.push_back(GetTranslatedText("vehicle_caracteristics_ok"));
            // -- SISTEMA PROFISSIONAL DE LEITURA DA PLACA VIA RÁDIO --
    if (byPlate && !SILENCE_VEHICLE_CHECK_VOICE)
    {
        std::string plateStr = doc.plate;

        auto playNextChar = std::make_shared<std::function<void(size_t)>>();
        *playNextChar = [plateStr, doc, playNextChar](size_t index) {
            if (index >= plateStr.length()) {
                if (doc.isStolen && audioPlateStolen) {
                    auto audioResponse = audioPlateStolen->GetRandomAudio();
                    RadioSounds::PlayAudioNowDontAttach(audioResponse);
                } else if (!doc.isStolen && audioPlateClear) {
                    auto audioResponse = audioPlateClear->GetRandomAudio();
                    RadioSounds::PlayAudioNowDontAttach(audioResponse);
                }
                return;
            }

            char c = plateStr[index];
            AudioVariationGroup* group = nullptr;

            if (std::isalpha(c)) {
                std::string letterKey = "char_";
                letterKey += std::tolower(c);
                group = AudioCollection::GetGroup(letterKey);
            } else if (std::isdigit(c)) {
                std::string numKey = "num_";
                numKey += c;
                group = AudioCollection::GetGroup(numKey);
            }

            if (group) {
                auto charAudio = group->GetRandomAudio();
                if (charAudio) {
                    RadioSounds::PlayAudioNowDontAttach(charAudio);
                    WaitForAudioFinish(charAudio, [index, playNextChar]() {
                        (*playNextChar)(index + 1);
                    });
                } else {
                    (*playNextChar)(index + 1);
                }
            } else {
                (*playNextChar)(index + 1);
            }
        };

        (*playNextChar)(0);
    }
    else
    {
        if (doc.isStolen && audioPlateStolen) {
            auto audioResponse = audioPlateStolen->GetRandomAudio();
            RadioSounds::PlayAudioNowDontAttach(audioResponse);
        } else if (!doc.isStolen && audioPlateClear) {
            auto audioResponse = audioPlateClear->GetRandomAudio();
            RadioSounds::PlayAudioNowDontAttach(audioResponse);
        }
    }

    if (FriskPanel::UsePanel())
        FriskPanel::Show(GetTranslatedText("t_query"), "VEI", byPlate ? GetTranslatedText("t_plate_query") : GetTranslatedText("t_chassis_query"), lines);

    if (FriskPanel::UseClassic())
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_vehicle_results"));

        window->AddText(GetTranslatedText("t_label_plate") +  doc.plate);
        window->AddText(GetTranslatedText("t_label_chassis_number") +  doc.chassis);

        if (doc.isStolen)
            window->AddText("- " + GetTranslatedText("vehicle_stolen"));
        else
            window->AddText("- " + GetTranslatedText("vehicle_not_stolen"));

        if (doc.isDocumentExpired)
            window->AddText("- " + GetTranslatedText("vehicle_doc_expired"));
        else
            window->AddText("- " + GetTranslatedText("vehicle_doc_ok"));

        if (vehicle->flags.swappedPlate)
        {
            window->AddText("- ~r~" + GetTranslatedText("vehicle_caracteristics_not_ok"));
            if (byPlate)
            {
                auto button = window->AddButton(GetTranslatedText("check_vehicle_by_chassis"));
                button->onClick->Add([window, vehicle]() {
                    window->Close();
                    BottomMessage::SetMessage(GetTranslatedText("checking_chassis"), 5000);
                    WAIT(5000, [vehicle]() {
                        ShowVehicleResults(vehicle, false);
                    });
                });
            }
        }
        else
        {
            window->AddText("- " + GetTranslatedText("vehicle_caracteristics_ok"));
        }

        {
            auto button = window->AddButton("~y~" + GetTranslatedText("close"));
            button->onClick->Add([window]() {
                window->Close();
            });
        }
    }
    else if (vehicle->flags.swappedPlate && byPlate && autoChassis)
    {
        // estilo so painel: se placa trocada, consulta chassi automatica depois
        BottomMessage::SetMessage(GetTranslatedText("checking_chassis"), 5000);
        WAIT(5000, [vehicle]() {
            ShowVehicleResults(vehicle, false);
        });
    }
}

void DocsWindow::ShowCRLV(Ped* ped, Vehicle* vehicle)
{
    std::vector<std::string> lines;
    lines.push_back(GetTranslatedText("t_label_plate") + vehicle->originalDoc.plate);
    lines.push_back(GetTranslatedText("t_label_vehicle_registry") + vehicle->originalDoc.renavam);
    lines.push_back(GetTranslatedText("t_label_chassis_field") + vehicle->originalDoc.chassis);
    lines.push_back(GetTranslatedText("t_label_tax_id") + ped->cpf);

    if (FriskPanel::UsePanel())
        FriskPanel::Show("CRLV", "DOC", GetTranslatedText("t_vehicle_document"), lines);

    if (FriskPanel::UseClassic())
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_vehicle_results"));

        window->AddText(GetTranslatedText("t_label_plate_2") +  vehicle->originalDoc.plate);
        window->AddText(GetTranslatedText("t_label_vehicle_registry") +  vehicle->originalDoc.renavam);
        window->AddText(GetTranslatedText("t_label_chassis_2") +  vehicle->originalDoc.chassis);
        window->AddText(GetTranslatedText("t_label_tax_id_2") +  ped->cpf);

        {
            auto button = window->AddButton("~y~" + GetTranslatedText("close"));
            button->onClick->Add([window]() {
                window->Close();
            });
        }
    }
}

void DocsWindow::ShowCNH(Ped* ped)
{
    if (!ped) return;

    std::vector<std::string> lines;
    lines.push_back(GetTranslatedText("t_label_name") + ped->name);
    lines.push_back(GetTranslatedText("t_label_tax_id") + ped->cpf);
    lines.push_back(GetTranslatedText("t_label_birth_date") + ped->birthDate);
    if (ped->catHab.length() > 0)
        lines.push_back(GetTranslatedText("license_category") + ped->catHab);
    else
        lines.push_back(GetTranslatedText("with_no_license"));
    if (ped->cnhExpireDate.length() > 0)
        lines.push_back("Validade: " + ped->cnhExpireDate);

    // Painel: mostra dados da CNH (ja e a "consulta" completa)
    if (FriskPanel::UsePanel())
        FriskPanel::Show("CNH", "CNH", GetTranslatedText("t_license_title"), lines);

    if (FriskPanel::UseClassic())
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_license"));

        window->AddText(GetTranslatedText("t_label_name") +  ped->name);
        window->AddText(GetTranslatedText("t_label_tax_id") +  ped->cpf);
        window->AddText(GetTranslatedText("t_label_birth_date") +  ped->birthDate);
        if (ped->catHab.length() > 0)
            window->AddText("- " + GetTranslatedText("license_category") + ped->catHab);
        else
            window->AddText("- " + GetTranslatedText("with_no_license"));
        if (ped->cnhExpireDate.length() > 0)
            window->AddText(GetTranslatedText("t_label_expiry") +  ped->cnhExpireDate);

        {
            auto button = window->AddButton("~y~" + GetTranslatedText("close"));
            button->onClick->Add([window]() {
                window->Close();
            });
        }
    }
}

void DocsWindow::ShowChassisResult(Vehicle* vehicle)
{
    std::vector<std::string> lines;
    if (vehicle->flags.chassisErased)
        lines.push_back("~r~Chassis: Suprimido");
    else
        lines.push_back("Chassis: " + vehicle->originalDoc.chassis);

    if (FriskPanel::UsePanel())
        FriskPanel::Show("CHASSI", "VEI", "Resultado do chassi", lines);

    if (FriskPanel::UseClassic())
    {
        auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_vehicle_results"));

        if (vehicle->flags.chassisErased)
            window->AddText(GetTranslatedText("t_chassis_removed"));
        else
            window->AddText(GetTranslatedText("t_label_chassis_field") +  vehicle->originalDoc.chassis);

        {
            auto button = window->AddButton("~y~" + GetTranslatedText("close"));
            button->onClick->Add([window]() {
                window->Close();
            });
        }
    }
}
