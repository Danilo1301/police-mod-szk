#pragma once

#include "pch.h"

#include "Location.h"

class DrugSpots {
public:
    static void Initialize();

    static Location GetRandomCloseDrugSpot(CVector point);
};