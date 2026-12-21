#pragma once

#include "pch.h"

#define NO_CHECKPOINT -1

class Checkpoint {
private:
    int checkpoint = NO_CHECKPOINT;
    CVector lastPosition;
    bool isInside = false;
    float lastRadius = 2.0f;
public:
    CVector position;
    float radius = 2.0f;
    bool hidden = false; // true = nao desenha a esfera vermelha (o gatilho continua funcionando)
    std::function<void()> onEnterCheckpoint;

    void Update();
    bool IsInRange(CVector point);
    bool CheckEntered(CVector point);
    void DestroyCheckpoint();
};

class Checkpoints {
public:
    static std::vector<Checkpoint*> AllCheckpoints;

    static void Update();
    static Checkpoint* CreateCheckpoint(CVector position);
    static void DestroyCheckpoint(Checkpoint* checkpoint);
};