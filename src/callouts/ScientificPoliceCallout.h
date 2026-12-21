#pragma once
#include "../pch.h"
#include "CalloutBase.h"

// Chamado quando um corpo forense e removido (teleporte IML / IML / viatura)
void NotifyForensicBodyRemoved();

class ScientificPoliceCallout : public CalloutBase {
public:
    std::string GetBroadcastMessage() override;
    AudioVariationGroup* GetBroadcastAudio() override;
    void OnAccept() override;
    int GetWeight() const override { return 100; }
    int GetLevel() const override { return 1; }
    int GetWorkMode() const override { return 2; }
};
