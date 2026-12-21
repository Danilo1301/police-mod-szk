#pragma once

#include "pch.h"

#include "menuSZK/IAudio.h"

#include "AudioVariationGroup.h"

inline AudioVariationGroup* audioPulloverCar = nullptr;
inline AudioVariationGroup* audioPulloverPed = nullptr;
inline AudioVariationGroup* audioFreePed = nullptr;
inline AudioVariationGroup* audioAskRG = nullptr;
inline AudioVariationGroup* audioAskCNH = nullptr;
inline AudioVariationGroup* audioAskCRLV = nullptr;
inline AudioVariationGroup* audioExitVehicleHandsUp = nullptr;
inline AudioVariationGroup* audioPlateCheck = nullptr;
inline AudioVariationGroup* audioPlateStolen = nullptr;
inline AudioVariationGroup* audioPlateClear = nullptr;
inline AudioVariationGroup* audioRequestBackup = nullptr;
inline AudioVariationGroup* audioRequestAmbulance = nullptr;
inline AudioVariationGroup* audioRequestIML = nullptr;
inline AudioVariationGroup* audioHandcuff = nullptr;
inline AudioVariationGroup* audioCalloutATM = nullptr;
inline AudioVariationGroup* audioCalloutStolenCar = nullptr;
inline AudioVariationGroup* audioCalloutPursuit = nullptr;
// Ocorrencia ambiente "carro roubado proximo" — audio novo
inline AudioVariationGroup* audioCalloutStolenNearby = nullptr;
inline AudioVariationGroup* audioCalloutDrugDealer = nullptr;
inline AudioVariationGroup* audioCalloutKidnap = nullptr;
inline AudioVariationGroup* audioCalloutHomeInvasion = nullptr;
inline AudioVariationGroup* audioCalloutBankRobbery = nullptr;
inline AudioVariationGroup* audioCalloutArmoredCar = nullptr;
inline AudioVariationGroup* audioCalloutWantedSearch = nullptr;
inline AudioVariationGroup* audioCalloutShootout = nullptr;
inline AudioVariationGroup* audioCalloutFavelaShootout = nullptr;
inline AudioVariationGroup* audioCalloutInjuredVictim = nullptr;
inline AudioVariationGroup* audioCalloutAbandonedCar = nullptr;
inline AudioVariationGroup* audioCalloutDispute = nullptr;
inline AudioVariationGroup* audioCalloutTransferCustody = nullptr;
inline AudioVariationGroup* audioCalloutAmbushPoliceCar = nullptr;
inline AudioVariationGroup* audioCalloutScientificPolice = nullptr;
inline AudioVariationGroup* audioCalloutCarFire = nullptr;
inline AudioVariationGroup* audioRequestTowTruck = nullptr;
inline AudioVariationGroup* audioRequestFirefighters = nullptr;
inline AudioVariationGroup* audioRequestTransport = nullptr;
inline AudioVariationGroup* audioTransportTakeSuspect = nullptr;
inline AudioVariationGroup* audioMoveVehicleToRight = nullptr;
inline AudioVariationGroup* audioPutHandsBehind = nullptr;
inline AudioVariationGroup* audioPutHandsHead = nullptr;
inline AudioVariationGroup* audioLieDown = nullptr;
inline AudioVariationGroup* audioAcceptCallout = nullptr;
inline AudioVariationGroup* audioRGWanted = nullptr;
inline AudioVariationGroup* audioRGClear = nullptr;
// Gasoline: mesmo som para abastecimento de carros e aeronaves. Opcional.
inline AudioVariationGroup* audioGasolineRefueling = nullptr;
// Gasoline Heli: aviso de reserva da aeronave. Opcional.
inline AudioVariationGroup* audioGasolineHeliReserve = nullptr;

class AudioCollection {
public:
    static void Initialize();

    static AudioVariationGroup* CreateGroup(std::string key);
    static AudioVariationGroup* GetGroup(std::string key);

    static void PlayAsVoice(AudioVariationGroup* group);
    static void PlayAsVoice(AudioVariationGroup* group, std::function<void()> callback);
};

void WaitForAudioFinish(IAudio* audio, std::function<void()> callback);