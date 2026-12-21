#pragma once

#include "../pch.h"
#include "CalloutBase.h"

// Pessoa descontrolada: agressor com faca atacando pedestres na rua
class DisputeCallout : public CalloutBase {
public:
    std::string GetBroadcastMessage() override;
    AudioVariationGroup* GetBroadcastAudio() override;
    void OnAccept() override;
    int GetWeight() const override;
};
