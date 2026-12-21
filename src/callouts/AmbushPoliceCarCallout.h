#pragma once
#include "../pch.h"
#include "CalloutBase.h"

// Emboscada a viatura da PM: viatura fechada por 2 carros de criminosos, guarnicao sob fogo,
// com um chefe do trafico (algemado) sendo transferido. Os criminosos tentam resgata-lo.
class AmbushPoliceCarCallout : public CalloutBase {
public:
    std::string GetBroadcastMessage() override;
    AudioVariationGroup* GetBroadcastAudio() override;
    void OnAccept() override;
    int GetWeight() const override { return CALLOUT_WEIGHT_AMBUSH_POLICE_CAR; }
    int GetLevel() const override { return CALLOUT_LEVEL_AMBUSH_POLICE_CAR; }
};
