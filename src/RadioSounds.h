#pragma once

#include "pch.h"

#include "menuSZK/IAudio.h"

class RadioSounds {
public:
    static void Initialize();
    static void Update();

    static void PlayNext();
    static void PlaySelectedIndex();
    static void AttachAudio();
    static void AttachAudioForCallout();
    static void PlayAudioNow(IAudio* audio);
    static void PlayAudioNowDontAttach(IAudio* audio);
    static void PlayVoiceDontStop(IAudio* audio); // voz nome/abordagem: nao interrompe callout
    static bool IsCalloutAudioPlaying();
    static void StopCurrent();
    static void MuteRadio();      // deixa radio mudo sem parar a faixa
    static void UnmuteRadio();    // restaura volume do radio
    static void ApplyCurrentVolume();
    // V222: fator (0..1) aplicado ao volume em 1a pessoa; 1.0 quando a opcao esta OFF ou a camera nao esta em 1a pessoa
    static float GetFirstPersonFactor(bool callout);

    static int GetAudioCount();
};
