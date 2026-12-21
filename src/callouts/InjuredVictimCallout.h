#pragma once

#include "../pch.h"
#include "CalloutBase.h"

// Resgate: vitima gravemente ferida / inconsciente
class InjuredVictimCallout : public CalloutBase {
public:
    std::string GetBroadcastMessage() override;
    AudioVariationGroup* GetBroadcastAudio() override;
    void OnAccept() override;
    int GetWeight() const override;
    int GetLevel() const override;
    int GetWorkMode() const override { return 1; } // Resgate
};
