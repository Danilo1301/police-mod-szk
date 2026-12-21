#pragma once

#include "pch.h"
#include "callouts/CalloutRegistry.h"

#define NO_CALLOUT -1
#define CALLOUT_ATM 0

inline int g_secondsBetweenCallouts = 70;

// Servico ativo (sessao apenas - nao salva no ini).
// Liga ao clicar no colete; pode desligar em Opcoes de testes.
inline bool g_onService = false;

// Timer de espera entre ocorrencias (ms)
inline int g_receiveCalloutTimer = 0;

class Callouts {
public:
    static void Initialize();
    static void Update();

    static void TryBroadcastCallout();
    static void BroadcastRandomCallout();
    static void BroadcastCallout(CalloutBase* callout);

    static void AcceptCallout();
    static void CancelPendingOrActive();

    // Computador de bordo: aceita de novo uma ocorrencia que foi cancelada (reativada na lista).
    // Retorna true se a ocorrencia foi aceita.
    static bool AcceptSpecific(CalloutBase* callout);

    static bool HasCalloutToAccept();
    static bool IsBroacastingCallout();
    static bool IsInCallout();
};
