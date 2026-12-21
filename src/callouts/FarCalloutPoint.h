#pragma once
// Escolha do ponto de ocorrencias com faixa de distancia (resgate, bombeiros, cientifica).
//
// BUG corrigido: STORE_PED_PATH_COORDS_CLOSEST_TO / GET_CLOSEST_CAR_NODE so enxergam os nos de
// rua CARREGADOS (perto do jogador). Longe, o jogo devolve "o no carregado mais proximo",
// que pode estar a 20 km dali. O ponto escolhido ignorava a faixa configurada, e o fallback
// devolvia esse no sem checar a distancia.
// Agora: so aceita no encaixado se a distancia REAL estiver dentro de [min,max]; senao usa o
// ponto cru (garantido dentro da faixa) e so encaixa na rua quando o jogador chega perto.
#include "../pch.h"
#include "../CleoFunctions.h"
#include <cmath>

inline double FarDist2D(const CVector& a, const CVector& b)
{
    double dx = (double)a.x - (double)b.x, dy = (double)a.y - (double)b.y;
    return sqrt(dx * dx + dy * dy);
}

inline CVector FarSnapNode(float x, float y, float z, bool carNode)
{
    return carNode ? GET_CLOSEST_CAR_NODE(x, y, z) : STORE_PED_PATH_COORDS_CLOSEST_TO(x, y, z);
}

// Normaliza a faixa vinda do settings.ini (nunca troca o valor do usuario sem necessidade)
inline void NormalizeFarRange(int& minM, int& maxM)
{
    if (minM < 100) minM = 100;
    if (minM > 50000) minM = 50000;
    if (maxM < minM + 100) maxM = minM + 100;
    if (maxM > 60000) maxM = 60000;
}

// Ponto aleatorio a uma distancia (2D) ENTRE minD e maxD do jogador.
inline CVector PickCalloutPointInRange(float minD, float maxD, bool carNode)
{
    auto p = GetPlayerPosition();
    if (minD < 50.0f) minD = 50.0f;
    if (maxD < minD + 50.0f) maxD = minD + 50.0f;

    for (int i = 0; i < 12; i++)
    {
        float ang = (float)getRandomNumber(0, 359) * 0.017453292f;
        float dist = (float)getRandomNumber((int)minD, (int)maxD);
        CVector n = FarSnapNode(p.x + cosf(ang) * dist, p.y + sinf(ang) * dist, p.z, carNode);
        if (n.z < -50.0f || n.z > 800.0f) continue;
        double d = FarDist2D(p, n);
        if (d >= minD && d <= maxD) return n;   // no real dentro da faixa exata
    }

    // Nos longe nao estao carregados: usa o ponto cru, dentro da faixa garantida.
    float ang = (float)getRandomNumber(0, 359) * 0.017453292f;
    float dist = (float)getRandomNumber((int)minD, (int)maxD);
    CVector raw;
    raw.x = p.x + cosf(ang) * dist;
    raw.y = p.y + sinf(ang) * dist;
    raw.z = p.z;
    return raw;
}

// Chamar quando o jogador chegou perto (nos ja carregados): encaixa na rua real.
inline CVector ResolveCalloutPointAtArrival(CVector p, bool carNode)
{
    CVector n = FarSnapNode(p.x, p.y, p.z, carNode);
    if (n.z > -50.0f && n.z < 800.0f && FarDist2D(p, n) < 400.0)
        return n;
    auto pl = GetPlayerPosition();
    p.z = pl.z;
    return p;
}
