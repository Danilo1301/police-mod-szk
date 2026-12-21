#include "RadioConfigWindow.h"

#include "BottomMessage.h"
#include "ModData.h"
#include "RadioSounds.h"

// MenuSZK do police: IWindow tem AddOptions (nao AddSlider no header do projeto).
// Valores por seta/opcao, faixas novas: volume 10..1000 step 10, distancia 5..100 m step 5.

void RadioConfigWindow::OpenWindow()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("t_radio_settings"));

    // 1) Som ao aceitar ocorrencia
    {
        auto options = window->AddOptions(GetTranslatedText("t_sound_on_accept_callout"));
        options->AddOption(GetTranslatedText("t_no"), 0);
        options->AddOption(GetTranslatedText("t_yes"), 1);
        options->SetOptionIndex(RADIO_PLAY_ACCEPT_CALLOUT_SOUND ? 1 : 0);
        options->onOptionChange->Add([options]() {
            RADIO_PLAY_ACCEPT_CALLOUT_SOUND = (options->GetCurrentOptionValue() == 1);
            modData->SaveSettings();
        });
    }

    // 2) Volume chamados 10..1000 step 10
    {
        auto options = window->AddOptions(GetTranslatedText("t_callout_sound_volume"));
        int selectedIdx = 0;
        int i = 0;
        for (int v = 10; v <= 1000; v += 10)
        {
            options->AddOption(std::to_string(v), v);
            if (v == RADIO_CALLOUT_VOLUME) selectedIdx = i;
            i++;
        }
        options->SetOptionIndex(selectedIdx);
        options->onOptionChange->Add([options]() {
            RADIO_CALLOUT_VOLUME = options->GetCurrentOptionValue();
            modData->SaveSettings();
        });
    }

    // 3) Distancia chamados 5..100 m (passo 5)
    {
        auto options = window->AddOptions(GetTranslatedText("t_callout_sound_distance"));
        int selectedIdx = 0;
        int i = 0;
        int cur = RADIO_CALLOUT_DISTANCE;
        if (cur < 5) cur = 5;
        if (cur > 100) cur = 100;
        cur = ((cur + 2) / 5) * 5; // arredonda pro multiplo de 5 mais proximo
        if (cur < 5) cur = 5;
        for (int v = 5; v <= 100; v += 5)
        {
            options->AddOption(std::to_string(v) + " m", v);
            if (v == cur) selectedIdx = i;
            i++;
        }
        options->SetOptionIndex(selectedIdx);
        options->onOptionChange->Add([options]() {
            RADIO_CALLOUT_DISTANCE = options->GetCurrentOptionValue();
            modData->SaveSettings();
        });
    }

    // 4) Radio de viaturas
    {
        auto options = window->AddOptions(GetTranslatedText("t_police_radio"));
        options->AddOption(GetTranslatedText("t_no"), 0);
        options->AddOption(GetTranslatedText("t_yes"), 1);
        options->SetOptionIndex(RADIO_VEHICLE_RADIO_ENABLED ? 1 : 0);
        options->onOptionChange->Add([options]() {
            RADIO_VEHICLE_RADIO_ENABLED = (options->GetCurrentOptionValue() == 1);
            modData->SaveSettings();
            if (!RADIO_VEHICLE_RADIO_ENABLED)
                RadioSounds::StopCurrent();
        });
    }

    // 5) Som do radio
    {
        auto options = window->AddOptions(GetTranslatedText("t_radio_sound"));
        int count = RadioSounds::GetAudioCount();
        if (count <= 0)
        {
            options->AddOption(GetTranslatedText("t_none"), 0);
            options->SetOptionIndex(0);
        }
        else
        {
            if (RADIO_SOUND_INDEX < 0) RADIO_SOUND_INDEX = 0;
            if (RADIO_SOUND_INDEX >= count) RADIO_SOUND_INDEX = count - 1;
            for (int i = 0; i < count; i++)
                options->AddOption(std::to_string(i + 1), i);
            options->SetOptionIndex(RADIO_SOUND_INDEX);
            options->onOptionChange->Add([options]() {
                RADIO_SOUND_INDEX = options->GetCurrentOptionValue();
                modData->SaveSettings();
                RadioSounds::PlaySelectedIndex();
            });
        }
    }

    // 6) Volume radio 10..1000 step 10
    {
        auto options = window->AddOptions(GetTranslatedText("t_radio_volume"));
        int selectedIdx = 0;
        int i = 0;
        for (int v = 10; v <= 1000; v += 10)
        {
            options->AddOption(std::to_string(v), v);
            if (v == RADIO_SOUND_VOLUME) selectedIdx = i;
            i++;
        }
        options->SetOptionIndex(selectedIdx);
        options->onOptionChange->Add([options]() {
            RADIO_SOUND_VOLUME = options->GetCurrentOptionValue();
            modData->SaveSettings();
            RadioSounds::ApplyCurrentVolume();
        });
    }

    // 7) Distancia radio 5..100 m (passo 5)
    {
        auto options = window->AddOptions(GetTranslatedText("t_radio_distance"));
        int selectedIdx = 0;
        int i = 0;
        int cur = RADIO_SOUND_DISTANCE;
        if (cur < 5) cur = 5;
        if (cur > 100) cur = 100;
        cur = ((cur + 2) / 5) * 5;
        if (cur < 5) cur = 5;
        for (int v = 5; v <= 100; v += 5)
        {
            options->AddOption(std::to_string(v) + " m", v);
            if (v == cur) selectedIdx = i;
            i++;
        }
        options->SetOptionIndex(selectedIdx);
        options->onOptionChange->Add([options]() {
            RADIO_SOUND_DISTANCE = options->GetCurrentOptionValue();
            modData->SaveSettings();
        });
    }

    // 8) V222: Reduzir em primeira pessoa (padrao OFF). Dentro do veiculo, em 1a pessoa, usa os volumes abaixo.
    {
        auto options = window->AddOptions(GetTranslatedText("t_reduce_in_first_person"));
        options->AddOption(GetTranslatedText("t_no"), 0);
        options->AddOption(GetTranslatedText("t_yes"), 1);
        options->SetOptionIndex(RADIO_FP_REDUCE_ENABLED ? 1 : 0);
        options->onOptionChange->Add([options]() {
            RADIO_FP_REDUCE_ENABLED = (options->GetCurrentOptionValue() == 1);
            modData->SaveSettings();
            RadioSounds::ApplyCurrentVolume();
        });
    }

    // 9) V222: tambem reduzir em primeira pessoa FORA do veiculo (padrao OFF; so vale com a opcao 8 ligada)
    {
        auto options = window->AddOptions(GetTranslatedText("t_reduce_first_person_outside_vehicle"));
        options->AddOption(GetTranslatedText("t_no"), 0);
        options->AddOption(GetTranslatedText("t_yes"), 1);
        options->SetOptionIndex(RADIO_FP_REDUCE_OUTSIDE ? 1 : 0);
        options->onOptionChange->Add([options]() {
            RADIO_FP_REDUCE_OUTSIDE = (options->GetCurrentOptionValue() == 1);
            modData->SaveSettings();
            RadioSounds::ApplyCurrentVolume();
        });
    }

    // 10) V222: Volume do radio padrao em 1a pessoa 10..200 step 10 (100 = metade do volume da 3a pessoa)
    {
        auto options = window->AddOptions(GetTranslatedText("t_radio_volume_first_person"));
        int selectedIdx = 0;
        int i = 0;
        int cur = RADIO_FP_VOLUME_RADIO;
        if (cur < 10) cur = 10;
        if (cur > 200) cur = 200;
        cur = ((cur + 5) / 10) * 10; // arredonda pro multiplo de 10 mais proximo
        for (int v = 10; v <= 200; v += 10)
        {
            options->AddOption(std::to_string(v), v);
            if (v == cur) selectedIdx = i;
            i++;
        }
        options->SetOptionIndex(selectedIdx);
        options->onOptionChange->Add([options]() {
            RADIO_FP_VOLUME_RADIO = options->GetCurrentOptionValue();
            modData->SaveSettings();
            RadioSounds::ApplyCurrentVolume();
        });
    }

    // 11) V222: Volume do radio de ocorrencia (chamados) em 1a pessoa 10..200 step 10
    {
        auto options = window->AddOptions(GetTranslatedText("t_callout_volume_first_person"));
        int selectedIdx = 0;
        int i = 0;
        int cur = RADIO_FP_VOLUME_CALLOUT;
        if (cur < 10) cur = 10;
        if (cur > 200) cur = 200;
        cur = ((cur + 5) / 10) * 10;
        for (int v = 10; v <= 200; v += 10)
        {
            options->AddOption(std::to_string(v), v);
            if (v == cur) selectedIdx = i;
            i++;
        }
        options->SetOptionIndex(selectedIdx);
        options->onOptionChange->Add([options]() {
            RADIO_FP_VOLUME_CALLOUT = options->GetCurrentOptionValue();
            modData->SaveSettings();
            RadioSounds::ApplyCurrentVolume();
        });
    }

    {
        auto button = window->AddButton(GetTranslatedText("t_close_2"));
        button->onClick->Add([window]() {
            window->Close();
        });
    }
}
