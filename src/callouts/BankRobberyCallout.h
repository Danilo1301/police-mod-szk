#pragma once

#include "../pch.h"
#include "CalloutBase.h"

#include "../AudioCollection.h"
#include "../BottomMessage.h"
#include "../ScriptTask.h"
#include "../CleoFunctions.h"
#include "../ModelLoader.h"
#include "../Peds.h"
#include "../Criminals.h"
#include "../Callouts.h"
#include "../DualPatrol.h"

extern bool g_calloutReached;

// Implementacao inline no header (mesmo padrao do KidnapCallout)
// evita "vtable symbol may be undefined / missing key function" no linker NDK

class BankRobberyCallout : public CalloutBase {
public:
    std::string GetBroadcastMessage() override
    {
        return GetTranslatedText("callout_bank_robbery");
    }

    AudioVariationGroup* GetBroadcastAudio() override
    {
        return audioCalloutBankRobbery;
    }

    int GetWeight() const override
    {
        return CALLOUT_WEIGHT_BANK_ROBBERY;
    }

    int GetLevel() const override
    {
        return CALLOUT_LEVEL_BANK_ROBBERY;
    }

    void OnAccept() override
    {
        BottomMessage::SetMessage(GetTranslatedText("t_go_to_the_bank_on_map"), 3000);

        // Coordenada fixa do assalto a banco
        CVector position(1382.565f, -1369.005f, 14.734f);

        int marker = CreateMarker(position.x, position.y, position.z, 0, 3, 3);

        ScriptTask* taskApproach = new ScriptTask("aproach_bank_robbery");
        taskApproach->onBegin = []() {};
        taskApproach->onExecute = [position]() {
            auto playerPosition = GetPlayerPosition();
            auto distance = distanceBetweenPoints(playerPosition, position);
            if (distance > 150.0f) return SCRIPT_KEEP_GOING;
            return SCRIPT_SUCCESS;
        };
        taskApproach->onComplete = [marker, position]() {
            g_calloutReached = true;
            DISABLE_MARKER(marker);

            BottomMessage::SetMessage(GetTranslatedText("t_detain_the_suspects"), 4000); // V222: sem "Aguia em orbita"

            // Explosao (sem caixa eletronico)
            ScriptTask* taskExp = new ScriptTask("bank_explosion");
            taskExp->onBegin = []() {};
            taskExp->onExecute = [position]() {
                auto playerPosition = GetPlayerPosition();
                auto distance = distanceBetweenPoints(playerPosition, position);
                if (!Callouts::IsInCallout()) return SCRIPT_CANCEL;
                if (distance > 50.0f) return SCRIPT_KEEP_GOING;
                return SCRIPT_SUCCESS;
            };
            taskExp->onComplete = [position]() {
                ADD_EXPLOSION(position.x, position.y, position.z, 0);
            };
            taskExp->Start();

            // Dois pontos de spawn, 3 criminosos em cada (total 6) — mesmo metodo SpawnPedRandomly
            // Ponto A = posicao da ocorrencia; Ponto B = segundo cluster perto do banco
            std::vector<int> criminalSkins;
            for (int i = 0; i < 6; i++)
            {
                auto skin = GetRandomCriminalSkin();
                criminalSkins.push_back(skin);
                ModelLoader::AddModelToLoad(skin);
            }

            int coltId = 22;
            int coltModel = 346;
            ModelLoader::AddModelToLoad(coltModel);
            ModelLoader::AddModelToLoad(497); // polmav
            ModelLoader::AddModelToLoad(280); // piloto

            ModelLoader::LoadAll([position, criminalSkins, coltId]() {
                CVector pointA = position;
                CVector pointB(position.x + 9.0f, position.y - 6.0f, position.z);

                auto spawnAt = [&](const CVector& center, int skinIndex) {
                    auto skinModel = criminalSkins[skinIndex];
                    auto pedRef = SpawnPedRandomlyAtPosition_PedNode(center, PedType::CivMale, skinModel, 6.0f);
                    auto criminal = Peds::RegisterPed(pedRef);
                    Criminals::AddCriminal(criminal);
                    criminal->ShowBlip(COLOR_CRIMINAL);
                    GIVE_ACTOR_WEAPON(pedRef, coltId, 1000);
                    SET_ACTOR_HEALTH(criminal->ref, 100); // V195: vida de NPC normal
                    criminal->flags.willSurrender = false;
                    criminal->flags.willKillCops = true;
                };

                for (int i = 0; i < 3; i++)
                    spawnAt(pointA, i);
                for (int i = 0; i < 3; i++)
                    spawnAt(pointB, 3 + i);

                // Aguia so se aguia_no_banco = 1 no settings.ini
                if (g_aguiaNoBanco == 1)
                {
                    DualPatrol::SpawnOrbitLockHeliAt(
                        position,
                        497,
                        80,
                        60,
                        1003, // velocidade variavel 3
                        50,
                        true
                    );
                }
            });
        };
        taskApproach->Start();
    }
};
