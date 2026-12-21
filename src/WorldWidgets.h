#pragma once

#include "menuSZK/IWidget.h"

struct WorldWidget
{
    IWidget* widget;
    int attachToPed = -1;
    int attachToVehicle = -1;
};

inline std::vector<WorldWidget> WorldWidgets;

void UpdateWorldWidgets();

// Remove da lista os widgets presos a um ped/veiculo que foi destruido
// (antes a lista so crescia e era percorrida inteira todo frame).
void RemoveWorldWidgetsForPed(int pedRef);
void RemoveWorldWidgetsForVehicle(int vehicleRef);
