#include "Peds.h"

#include "menuSZK/IMenuSZK.h"
#include "CleoFunctions.h"
extern IMenuSZK_v1* menuSZK;

std::map<int, Ped*> Peds::peds;

void Peds::AddPed(int ref, void* ptr)
{
    if(peds.find(ref) != peds.end())
    {
        // já existe
        return;
    }

    auto ped = new Ped(ref, ptr);
    peds[ref] = ped;
}

Ped* Peds::RegisterPed(int ref)
{
    // V219: nao registra handle invalido (ex.: carro com menos bancos que ocupantes devolve -1) -> evitava crash no ctor do Ped
    if (ref <= 0 || !ACTOR_DEFINED(ref)) return NULL;
    if(peds.find(ref) != peds.end())
    {
        // já existe
        return NULL;
    }

    auto ptr = menuSZK->GetCPedFromRef(ref);

    auto ped = new Ped(ref, ptr);
    peds[ref] = ped;

    return ped;
}

void Peds::RemovePed(int ref)
{
    // verifica se existe
    auto it = peds.find(ref);
    if (it == peds.end())
        return; // não existe, sai

    // pega o ped
    Ped* ped = it->second;

    // remove do map
    peds.erase(it);

    // deleta o objeto
    delete ped;
}

bool Peds::IsValid(Ped* ped)
{
    if (!ped) return false; // ponteiro nulo nunca é válido

    for (const auto& pair : peds)
    {
        if (pair.second == ped) // encontrou o ponteiro
        {
            return ACTOR_DEFINED(ped->ref);;
        }
    }

    return false; // não encontrado
}

Ped* Peds::GetPed(int ref)
{
    if(ref < 0) return nullptr;

    auto it = peds.find(ref);
    if (it == peds.end())
        return nullptr;   // não existe

    return it->second;    // existe, retorna
}

std::map<int, Ped*> Peds::GetPedsMap()
{
    return peds;
}

void Peds::Update()
{
    // Snapshot leve (vector reaproveitado): continua seguro se um ped for removido durante o Update
    static std::vector<std::pair<int, Ped*>> snapshot;
    snapshot.assign(peds.begin(), peds.end());

    // percorre todos os peds
    for (auto& pair : snapshot)
    {
        Ped* ped = pair.second;

        if (!ped) continue;
        // pode ter sido removido por um Update anterior deste mesmo frame
        if (peds.find(pair.first) == peds.end() || peds[pair.first] != ped) continue;
        if (!ACTOR_DEFINED(ped->ref)) continue;

        // chama o update individual do ped
        ped->Update();  
    }
}