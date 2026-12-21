#pragma once

#include "../pch.h"
#include "CalloutBase.h"

class PursuitCallout : public CalloutBase {
public:
    std::string GetBroadcastMessage() override;
    AudioVariationGroup* GetBroadcastAudio() override;
    void OnAccept() override;

    int GetWeight() const override { return CALLOUT_WEIGHT_PURSUIT; }
    int GetLevel() const override { return CALLOUT_LEVEL_PURSUIT; }
};
