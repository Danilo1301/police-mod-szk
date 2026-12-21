#pragma once

#include "../pch.h"

#include "CalloutBase.h"

class AbandonedCarCallout : public CalloutBase {
public:
    std::string GetBroadcastMessage() override;
    AudioVariationGroup* GetBroadcastAudio() override;
    
    void OnAccept() override;

    int GetWeight() const override { return 30; }
    int GetLevel() const override { return 1; }
};
