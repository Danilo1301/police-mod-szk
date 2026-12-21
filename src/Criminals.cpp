#include "Criminals.h"

#include "Peds.h"
#include "CleoFunctions.h"
#include "AIController.h"
#include "AICriminal.h"

std::vector<Ped*> criminals;

void Criminals::Update()
{

}

void Criminals::CheckIfCriminalsAreValid()
{
    // Remove todos os criminosos que não existem mais
    criminals.erase(
        std::remove_if(criminals.begin(), criminals.end(),
            [](Ped* criminal) {
                // Peds::IsValid so le o ponteiro depois de achar ele no mapa (nao dereferencia ped apagado)
                if (criminal == nullptr || !Peds::IsValid(criminal))
                    return true;
                // Morto conta como removido para encerrar ocorrencias (ex.: carro-forte)
                if (ACTOR_DEAD(criminal->ref))
                    return true;
                return false;
            }),
        criminals.end()
    );
}

void Criminals::OnPedDestroyed(Ped* ped)
{
    criminals.erase(std::remove(criminals.begin(), criminals.end(), ped), criminals.end());
}

void Criminals::AddCriminal(Ped* ped)
{
    if(IsCriminal(ped)) return;

    // V195: qualquer criminoso tem a vida de um NPC normal (100). Nunca fica com vida extra / imortal.
    if (ped && ped->ref > 0 && ACTOR_DEFINED(ped->ref) && !ACTOR_DEAD(ped->ref) && ACTOR_HEALTH(ped->ref) > 100)
        SET_ACTOR_HEALTH(ped->ref, 100);

    criminals.push_back(ped);

    auto ai = new AICriminal();

    AIController::AddAIToPed(ped, ai);

    ai->Start();
}

void Criminals::RemoveCriminal(Ped* ped)
{
    if(!IsCriminal(ped)) return;

    auto it = std::find(criminals.begin(), criminals.end(), ped);

    criminals.erase(it);
    
    AIController::RemoveAIsFromPed(ped);
}

bool Criminals::IsCriminal(Ped* ped)
{
    if(ped == nullptr) return false;

    auto it = std::find(criminals.begin(), criminals.end(), ped);

    return it != criminals.end();
}

std::vector<Ped*>* Criminals::GetCriminals()
{
    return &criminals;
}

AICriminal* Criminals::GetAIOfPed(Ped* ped)
{
    auto it = AIController::pedsAI.find(ped);
    if (it == AIController::pedsAI.end() || it->second == nullptr)
        return nullptr;

    return static_cast<AICriminal*>(it->second);
}