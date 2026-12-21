#include "VoiceSettings.h"

#include "pch.h"
#include "IniReaderWriter.hpp"

namespace
{
    int s_voiceRequest = 1;
    int s_voiceId = 1;
    int s_voicePullover = 1;
}

namespace VoiceSettings
{
    bool Request()
    {
        return s_voiceRequest != 0;
    }

    bool Id()
    {
        return s_voiceId != 0;
    }

    bool Pullover()
    {
        return s_voicePullover != 0;
    }

    void Load(const IniReaderWriter& ini)
    {
        s_voiceRequest = ini.GetInt("settings", "voice_request", s_voiceRequest);
        s_voiceId = ini.GetInt("settings", "voice_id", s_voiceId);
        s_voicePullover = ini.GetInt("settings", "voice_pullover", s_voicePullover);
    }

    void Save(IniReaderWriter& ini)
    {
        ini.SetInt("settings", "voice_request", s_voiceRequest);
        ini.SetInt("settings", "voice_id", s_voiceId);
        ini.SetInt("settings", "voice_pullover", s_voicePullover);
    }
}
