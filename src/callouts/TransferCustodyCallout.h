#pragma once
#include "CalloutBase.h"

class TransferCustodyCallout : public CalloutBase {
public:
    std::string GetBroadcastMessage() override;
    AudioVariationGroup* GetBroadcastAudio() override;
    int GetWeight() const override;
    int GetLevel() const override;
    void OnAccept() override;
};
