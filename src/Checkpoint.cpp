#include "Checkpoint.h"

#include "CleoFunctions.h"

void Checkpoint::Update()
{
    bool canCreate = !hidden;

    auto distanceToPlayer = DistanceFromPed(GetPlayerActor(), position);
    if(distanceToPlayer > 100)
    {
        canCreate = false;
    }

    if(canCreate)
    {
        if(checkpoint != NO_CHECKPOINT)
        {
            auto distance = distanceBetweenPoints(position, lastPosition);

            if(distance > 0.5f || fabsf(radius - lastRadius) > 0.01f)
            {
                DestroyCheckpoint();
            }
        }

        if(checkpoint == NO_CHECKPOINT)
        {
            checkpoint = CREATE_SPHERE(position.x, position.y, position.z, radius);
            lastPosition = position;
            lastRadius = radius;
        }
    } else {
        if(checkpoint != NO_CHECKPOINT)
        {
            DestroyCheckpoint();
        }
    }
}

bool Checkpoint::IsInRange(CVector point)
{
    // Usa 'position' (e nao a posicao da esfera) para funcionar mesmo com o circulo escondido.
    // Circulos pequenos: margem proporcional (radius 2.0 ou mais = 0.8, igual ao original).
    float margin = radius * 0.4f;
    if (margin > 0.8f) margin = 0.8f;
    return distanceBetweenPoints(position, point) <= (radius - margin);
}

bool Checkpoint::CheckEntered(CVector point)
{
    if(IsInRange(point))
    {
        if(!isInside)
        {
            isInside = true;

            if(onEnterCheckpoint) onEnterCheckpoint();
        }
    } else {
        isInside = false;
    }

    return false;
}

void Checkpoint::DestroyCheckpoint()
{
    if(checkpoint == NO_CHECKPOINT) return;

    DESTROY_SPHERE(checkpoint);
    checkpoint = NO_CHECKPOINT;
}

// --------------------------------------------

std::vector<Checkpoint*> Checkpoints::AllCheckpoints;

void Checkpoints::Update()
{
    for(auto checkpoint : AllCheckpoints)
    {
        checkpoint->Update();
    }
}

Checkpoint* Checkpoints::CreateCheckpoint(CVector position)
{
    auto checkpoint = new Checkpoint();
    checkpoint->position = position;

    AllCheckpoints.push_back(checkpoint);

    menuSZK->AddLogMessage("Checkpoint created");

    return checkpoint;
}

void Checkpoints::DestroyCheckpoint(Checkpoint* checkpoint)
{
    if (!checkpoint)
        return;

    checkpoint->DestroyCheckpoint();

    // Remove do vetor
    auto it = std::find(AllCheckpoints.begin(), AllCheckpoints.end(), checkpoint);
    if (it != AllCheckpoints.end())
        AllCheckpoints.erase(it);

    // Libera memória
    delete checkpoint;

    menuSZK->AddLogMessage("Checkpoint destroyed");
}