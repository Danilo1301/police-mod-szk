#include "Callouts.h"
#include "BackupUnits.h"
#include "RadioWindow.h"
#include "DualPatrol.h"

#include "BottomMessage.h"
#include "DispatchPanel.h"
#include "BoardComputer.h"
#include "CleoFunctions.h"
#include "ATMSystem.h"
#include "ScriptTask.h"
#include "ModelLoader.h"
#include "Peds.h"
#include "Criminals.h"
#include "AIController.h"
#include "Chase.h"
#include "AICriminal.h"
#include "AudioCollection.h"
#include "RadioSounds.h"

#include "callouts/ATMCallout.h"
#include "callouts/TestCallout.h"
#include "callouts/StolenCarCallout.h"
#include "callouts/PursuitCallout.h"
#include "callouts/AbandonedCarCallout.h"
#include "callouts/DrugDealerCallout.h"
#include "callouts/HomeInvasionCallout.h"
#include "callouts/KidnapCallout.h"
#include "callouts/BankRobberyCallout.h"
#include "callouts/ArmoredCarRobberyCallout.h"
#include "callouts/WantedSearchCallout.h"
#include "callouts/ShootoutCallout.h"
#include "callouts/FavelaShootoutCallout.h"
#include "callouts/InjuredVictimCallout.h"
#include "callouts/DisputeCallout.h"
#include "callouts/TransferCustodyCallout.h"
#include "callouts/ScientificPoliceCallout.h"
#include "callouts/FireCarCallout.h"
#include "callouts/AmbushPoliceCarCallout.h"
#include "NearbyStolenSystem.h"

bool g_onACallout = false;
bool g_calloutReached = false;
// g_receiveCalloutTimer declarado em Callouts.h

static CalloutBase* g_broadcastingCallout = nullptr;
static CalloutBase* g_currentCallout = nullptr;
static CalloutBase* g_lastBroadcastedCallout = nullptr;

// Safety: se o audio do callout nunca marcar Finished(), libera o broadcast
static int g_broadcastingElapsed = 0;
static const int BROADCAST_MAX_MS = 20000;

// Se nao aceitar o callout, limpa apos este tempo
static int g_pendingAcceptElapsed = 0;
static const int PENDING_ACCEPT_MAX_MS = 45000;

bool g_spawnedCriminals = false;
int g_calloutEndGraceMs = 0; // evita encerrar callout logo apos spawn

void Callouts::Initialize()
{
    CalloutRegistry::Register(new ATMCallout());
    CalloutRegistry::Register(new StolenCarCallout());
    CalloutRegistry::Register(new PursuitCallout());
    CalloutRegistry::Register(new AbandonedCarCallout());
    CalloutRegistry::Register(new DrugDealerCallout());
    CalloutRegistry::Register(new HomeInvasionCallout());
    CalloutRegistry::Register(new KidnapCallout());
    CalloutRegistry::Register(new BankRobberyCallout());
    CalloutRegistry::Register(new ArmoredCarRobberyCallout());
    CalloutRegistry::Register(new WantedSearchCallout());
    CalloutRegistry::Register(new ShootoutCallout());
    CalloutRegistry::Register(new FavelaShootoutCallout());
    CalloutRegistry::Register(new InjuredVictimCallout());
    CalloutRegistry::Register(new DisputeCallout());
    CalloutRegistry::Register(new TransferCustodyCallout());
    CalloutRegistry::Register(new ScientificPoliceCallout());
    CalloutRegistry::Register(new FireCarCallout());
    CalloutRegistry::Register(new AmbushPoliceCarCallout());
}

void Callouts::Update()
{
    RadioWindow::UpdateAcceptButton();
    // Timer so avanca com servico ativo e livre de broadcast/ocorrencia
    if (g_onService && g_broadcastingCallout == nullptr && !g_onACallout)
    {
        g_receiveCalloutTimer += g_deltaTime;
    }

    // Safety timeout do broadcast travado
    if (g_broadcastingCallout != nullptr)
    {
        g_broadcastingElapsed += g_deltaTime;
        if (g_broadcastingElapsed >= BROADCAST_MAX_MS)
        {
            g_broadcastingCallout = nullptr;
            g_broadcastingElapsed = 0;
            RadioSounds::UnmuteRadio();
        }
    }
    else
    {
        g_broadcastingElapsed = 0;
    }

    // Timeout de callout nao aceito
    if (g_lastBroadcastedCallout != nullptr && !g_onACallout)
    {
        g_pendingAcceptElapsed += g_deltaTime;
        if (g_pendingAcceptElapsed >= PENDING_ACCEPT_MAX_MS)
        {
            g_lastBroadcastedCallout = nullptr;
            g_pendingAcceptElapsed = 0;
            BoardComputer::OnCalloutExpired();
            DispatchPanel::Hide();
        }
    }
    else
    {
        g_pendingAcceptElapsed = 0;
    }

    // Broadcast independente do RadioSounds (respeita seconds_between_callouts)
    if (g_onService && g_broadcastingCallout == nullptr && !g_onACallout)
    {
        TryBroadcastCallout();
    }

    if (!g_onACallout)
    {
        g_spawnedCriminals = false;
        g_calloutReached = false;
        g_kidnapRegionActive = false;
        g_calloutEndGraceMs = 0;
        extern bool g_rescuePatientSpawned;
        g_rescuePatientSpawned = false;
        // nao limpa g_customCalloutEndMessage aqui — ja limpou no fim
    }
    else
    {
        // Contagem regressiva da graca pos-spawn
        if (g_calloutEndGraceMs > 0)
        {
            g_calloutEndGraceMs -= menuSZK ? g_deltaTime : 50;
            if (g_calloutEndGraceMs < 0) g_calloutEndGraceMs = 0;
        }

        auto criminalsCount = Criminals::GetCriminals()->size();

        if (criminalsCount > 0 && g_calloutReached)
        {
            g_spawnedCriminals = true;
        }

        // So pode encerrar se ja passou a graca (evita sumir em 1s no procurado)
        if (g_spawnedCriminals && criminalsCount == 0 && g_calloutReached && g_calloutEndGraceMs <= 0)
        {
            g_onACallout = false;
            if (!g_customCalloutEndMessage.empty())
            {
                BottomMessage::AddMessage(g_customCalloutEndMessage, 4000);
                g_customCalloutEndMessage.clear();
            }
            else
            {
                BottomMessage::AddMessage("Ocorrencia encerrada", 3000);
            }

            // Limpa carro-forte (e ocupantes) no fim — igual some viatura apos ocorrencia
            if (g_armoredSecCarRef > 0 && CAR_DEFINED(g_armoredSecCarRef))
            {
                auto sv = Vehicles::GetVehicle(g_armoredSecCarRef);
                if (sv)
                {
                    for (auto o : sv->GetOwners())
                    {
                        auto ped = Peds::GetPed(o);
                        if (ped) ped->QueueDestroy();
                    }
                    sv->HideBlip();
                    sv->QueueDestroy(false);
                }
                g_armoredSecCarRef = -1;
            }
            g_armoredCrimCarRef = -1;

            // Assalto a banco: aguia ja em orbita → sobe/abre raio e vai embora (sem auto heli pos)
            if (g_bankRobberyHeliActive)
            {
                DualPatrol::StartBankHeliLeave();
                g_bankRobberyHeliActive = false;
            }
            else
            {
                DualPatrol::SpawnAutoHeliAfterCallout();
            }
        }

        // Resgate: so encerra se o paciente JA SPAWNOU e depois sumiu
        // (hospital / liberar / obito). Nunca encerra so por "ainda nao spawnou".
        extern bool g_rescuePatientSpawned;
        if (g_rescuePatientSpawned && g_calloutReached && g_calloutEndGraceMs <= 0
            && criminalsCount == 0 && !g_spawnedCriminals)
        {
            bool hasRescuePatient = false;
            for (auto& kv : Peds::GetPedsMap())
            {
                auto ped = kv.second;
                if (!ped || !Peds::IsValid(ped)) continue;
                if (ped->flags.isRescuePatient)
                {
                    hasRescuePatient = true;
                    break;
                }
            }
            if (!hasRescuePatient)
            {
                g_onACallout = false;
                g_kidnapRegionActive = false;
                g_rescuePatientSpawned = false;
                if (!g_customCalloutEndMessage.empty())
                {
                    BottomMessage::AddMessage(g_customCalloutEndMessage, 4000);
                    g_customCalloutEndMessage.clear();
                }
                else
                {
                    BottomMessage::AddMessage("~g~Resgate concluido", 3000);
                }
                // Resgate encerrado: viaturas do local entram e vao embora (nao ficam/somem)
                BackupUnits::DismissStaticEmergency();
            }
        }
    }

    if (g_onACallout)
    {
        if (ACTOR_DEAD(GetPlayerActor()))
        {
            g_onACallout = false;
            g_kidnapRegionActive = false;

            BottomMessage::SetMessage(GetTranslatedText("t_looks_like_player_died"), 2000);

            WAIT(500, []() {
                auto criminals = *Criminals::GetCriminals();

                for (auto criminal : criminals)
                {
                    Criminals::RemoveCriminal(criminal);
                    criminal->QueueDestroy();
                }
            });
        }
    }
}

void Callouts::TryBroadcastCallout()
{
    if (!g_onService)
        return;

    if (g_broadcastingCallout != nullptr || g_onACallout)
        return;

    // Carro roubado NAO bloqueia outras ocorrencias (UI empilha; audio prioriza o primeiro)
    if (g_receiveCalloutTimer >= (((g_workMode == 1) ? RESCUE_SECONDS_BETWEEN_CALLOUTS : ((g_workMode == 2) ? SCIENCE_SECONDS_BETWEEN_CALLOUTS : ((g_workMode == 3) ? FIRE_SECONDS_BETWEEN_CALLOUTS : g_secondsBetweenCallouts))) * 1000))
    {
        BroadcastRandomCallout();
    }
}

void Callouts::BroadcastRandomCallout()
{
    auto callout = CalloutRegistry::GetRandom();
    BroadcastCallout(callout);
}

void Callouts::BroadcastCallout(CalloutBase* callout)
{
    if (!callout)
        return;

    g_receiveCalloutTimer = 0;
    g_broadcastingElapsed = 0;
    g_pendingAcceptElapsed = 0;

    g_broadcastingCallout = callout;
    g_lastBroadcastedCallout = callout;

    {
        std::string raw = g_broadcastingCallout->GetBroadcastMessage();
        {
            std::string s = raw;
            auto removeAll = [&](const std::string& token) {
                size_t p;
                while ((p = s.find(token)) != std::string::npos)
                {
                    size_t start = p;
                    if (start >= 3 && s[start - 3] == '~') start -= 3;
                    while (start > 0 && (s[start - 1] == '[' || s[start - 1] == ' ')) start--;
                    size_t end = p + token.size();
                    while (end < s.size() && (s[end] == ' ' || s[end] == ']')) end++;
                    s.erase(start, end - start);
                }
            };
            removeAll("COPOM");
            removeAll("Copom");
            while (!s.empty() && (s[0] == '[' || s[0] == ']' || s[0] == ' '))
                s.erase(0, 1);
            while (!s.empty() && s[0] == '~' && s.size() >= 3)
                s.erase(0, 3);
            while (!s.empty() && s[0] == ' ')
                s.erase(0, 1);
            for (size_t i = 0; i + 2 < s.size(); )
            {
                if (s[i] == '~' && s[i + 2] == '~')
                    s.erase(i, 3);
                else
                    ++i;
            }
            raw = s;
        }

        std::string callType = raw.empty() ? GetTranslatedText("t_dispatch_default_call") : raw;
        std::string location = GetTranslatedText("t_dispatch_map_location");
        std::string instruction = GetTranslatedText("t_dispatch_instruction");
        int duration = CALLOUT_UI_DURATION_MS;

        // Computador de bordo: registra a ocorrencia (independe do estilo de UI escolhido)
        BoardComputer::OnCalloutBroadcast(callType, location, instruction, 0, callout);

        // Empilha com qualquer tabela ja aberta (ex.: carro roubado na regiao)
        // 0 = so padrao | 1 = so novo | 2 = ambos
        if (CALLOUT_UI_STYLE == 0 || CALLOUT_UI_STYLE == 2)
        {
            BottomMessage::SetMessage(std::string(GetTranslatedText("t_dispatch_tag")) + callType, duration);
        }
        if (CALLOUT_UI_STYLE == 1 || CALLOUT_UI_STYLE == 2)
        {
            DispatchPanel::Show(callType, location, instruction, duration);
        }
        else
        {
            DispatchPanel::Hide();
        }
    }

    auto audioGroup = g_broadcastingCallout->GetBroadcastAudio();
    IAudio* audio = audioGroup ? audioGroup->GetRandomAudio() : nullptr;

    // Radio da pasta continua tocando, mas fica MUDO durante a fala da ocorrencia
    if (DISABLE_CALLOUTS_RADIO_SOUND || !audio)
    {
        RadioSounds::MuteRadio();
        WAIT(5000, []() {
            g_broadcastingCallout = nullptr;
            g_broadcastingElapsed = 0;
            RadioSounds::UnmuteRadio();
        });
    }
    else
    {
        // PlayAudioNow: deixa radio mudo (sem resetar a faixa) e toca a voz do chamado
        RadioSounds::PlayAudioNow(audio);

        WaitForAudioFinish(audio, []() {
            RadioSounds::UnmuteRadio();
            WAIT(1000, []() {
                g_broadcastingCallout = nullptr;
                g_broadcastingElapsed = 0;
            });
        });
    }
}

void Callouts::AcceptCallout()
{
    auto callout = g_lastBroadcastedCallout;

    if (callout == nullptr) return;
    // Evita aceitar 2x (toque duplo no botao) enquanto ja esta em ocorrencia
    if (g_onACallout) return;

    g_onACallout = true;
    g_currentCallout = callout;
    g_lastBroadcastedCallout = nullptr;
    g_broadcastingCallout = nullptr;
    g_broadcastingElapsed = 0;
    g_pendingAcceptElapsed = 0;
    RadioSounds::UnmuteRadio();

    BoardComputer::OnCalloutAccepted();
    DispatchPanel::Hide();

    if (RADIO_PLAY_ACCEPT_CALLOUT_SOUND && audioAcceptCallout)
    {
        auto audio = audioAcceptCallout->GetRandomAudio();
        if (audio)
        {
            int vol = RADIO_CALLOUT_VOLUME;
            if (vol < 30) vol = 30;
            if (vol > 500) vol = 500;
            audio->SetVolume((vol / 100.0f) * RadioSounds::GetFirstPersonFactor(true)); // V222
            audio->Play();
        }
    }

    // Resgate: limpa carro roubado proximo se ainda ativo
    if (g_workMode == 1 && (NearbyStolenSystem::IsActive() || NearbyStolenSystem::IsBlockingOtherCallouts()))
        NearbyStolenSystem::ClearActive(true);

    g_currentCallout->OnAccept();

    // Fecha o radio automaticamente ao aceitar
    if (RadioWindow::MainContainer && RadioWindow::MainContainer->isVisible)
        RadioWindow::Toggle();
}


void Callouts::CancelPendingOrActive()
{
    BoardComputer::OnCalloutCancelled();
    // Sempre limpa marker amarelo / blip de area
    ClearActiveCalloutMarker();
    g_kidnapRegionActive = false;
    g_lastBroadcastedCallout = nullptr;
    g_broadcastingCallout = nullptr;
    g_broadcastingElapsed = 0;
    g_pendingAcceptElapsed = 0;
    DispatchPanel::Hide();

    // Encerra tambem a busca por veiculo roubado na regiao
    if (NearbyStolenSystem::IsActive() || NearbyStolenSystem::IsBlockingOtherCallouts())
        NearbyStolenSystem::ClearActive(true);

    if (!g_onACallout)
    {
        BottomMessage::SetMessage(GetTranslatedText("t_call_cancelled"), 2500);
        return;
    }

    // Em ocorrencia ativa: limpa estado + criminosos + chase, SEM apagar carros civis
    // e SEM remover viaturas de comboio (DualPatrol)
    g_onACallout = false;
    g_calloutReached = false;
    g_spawnedCriminals = false;
    g_calloutEndGraceMs = 0;
    g_customCalloutEndMessage.clear();
    extern bool g_rescuePatientSpawned;
    g_rescuePatientSpawned = false;
    g_armoredSecCarRef = -1;
    g_armoredCrimCarRef = -1;

    auto criminals = *Criminals::GetCriminals();
    for (auto criminal : criminals)
    {
        if (!criminal) continue;
        Criminals::RemoveCriminal(criminal);
        AIController::RemoveAIsFromPed(criminal);
        criminal->HideBlip();
        criminal->QueueDestroy();
    }

    Chase::AbortChase();
    Chase::vehiclesInChase.clear();

    // Remove tambem individuos caidos / inconscientes da ocorrencia
    for (auto& kv : Peds::GetPedsMap())
    {
        auto ped = kv.second;
        if (!ped || !Peds::IsValid(ped)) continue;
        if (ped->flags.isInconcious || (ACTOR_DEFINED(ped->ref) && ACTOR_DEAD(ped->ref)))
        {
            AIController::RemoveAIsFromPed(ped);
            ped->HideBlip();
            ped->flags.showWidget = false;
            ped->QueueDestroy();
            continue;
        }
        if (ped->flags.showWidget || Criminals::IsCriminal(ped))
        {
            ped->HideBlip();
            ped->flags.showWidget = false;
        }
    }

    ClearActiveCalloutMarker();
    BottomMessage::SetMessage(GetTranslatedText("t_callout_cancelled"), 3000);
}

bool Callouts::AcceptSpecific(CalloutBase* callout)
{
    if (!callout || g_onACallout) return false;
    g_lastBroadcastedCallout = callout;
    AcceptCallout();
    return g_onACallout;
}

bool Callouts::HasCalloutToAccept()
{
    return g_lastBroadcastedCallout != nullptr;
}

bool Callouts::IsBroacastingCallout()
{
    return g_broadcastingCallout != nullptr;
}

bool Callouts::IsInCallout()
{
    return g_onACallout;
}
