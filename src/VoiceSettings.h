#pragma once

class IniReaderWriter;

// Vozes do policial. Ficam em [settings] no settings.ini (1=on, 0=off).
// Carregadas e salvas junto com o resto das configuracoes (ModData).
namespace VoiceSettings
{
    bool Request();  // voice_request: voz ao pedir apoio/servicos pelo radio
    bool Id();       // voice_id: voz ao consultar o RG
    bool Pullover(); // voice_pullover: voz na abordagem

    void Load(const IniReaderWriter& ini);
    void Save(IniReaderWriter& ini);
}
