#pragma once

#include "pch.h"

struct PoliceVehicleData
{
    std::string folderPath = "";   // caminho sem ".ini" (o ultimo pedaco identifica a unidade)
    std::string iniPath = "";      // .ini de onde a unidade foi lida
    std::string name = "";
    int vehicleModelId;
    int skinModelId;
    int occupants = 1; // 1..4 (padrao 1 se ini nao tiver)
    float chance = 1.0f;

    // Nomes de remap do MultiRemap — sorteia um se houver varios (sem lag)
    std::vector<std::string> remaps;

    bool trunkDisabled = false;
    CVector trunkOffset = CVector(0, -4.00f, 0);
    CVector trunkSeatPosition = CVector(0.50f, -1.80f, 0.90f);
    // Rotacao do individuo no porta-malas (0..360, passo 45). Inverter = 2o olha lado oposto
    float trunkSeatRotation = 0.0f;
    bool trunkInvert = false;
    // Animacao do ocupante do porta-malas DESTE veiculo (padrao = algemado na viatura)
    std::string trunkAnim = "algemadovtr";
    // Apenas um ocupante: porta-malas com 1 unica posicao (a principal)
    bool trunkSingleOccupant = false;
};
