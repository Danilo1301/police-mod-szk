#include "WorldWidgets.h"

#include "Peds.h"
#include "Vehicles.h"

#include <algorithm>
#include <cmath>

#ifdef AML64
#include "menucompat/MenuCompat.h"
#endif

static void PlaceWidget(IWidget* widget, const CVector& worldPos)
{
    if (!widget) return;
    // Igual a referencia: tamanho fixo do widget, centralizado no ponto do ped/veiculo
    // (antes o 64 bits redimensionava por distancia e a mao ficava afastada do personagem).
    auto screenPos = menuSZK->ConvertWorldPositionToScreenPosition(worldPos);
    auto size = widget->GetSize();
    widget->SetPosition(screenPos.x - size.x / 2, screenPos.y - size.y / 2);
}

void UpdateWorldWidgets()
{
    for (const auto& wWidget : WorldWidgets)
    {
        if (!wWidget.widget) continue;

        if (wWidget.attachToPed != -1)
        {
            auto ped = Peds::GetPed(wWidget.attachToPed);
            if (Peds::IsValid(ped))
                PlaceWidget(wWidget.widget, ped->GetPosition());
        }

        if (wWidget.attachToVehicle != -1)
        {
            auto vehicle = Vehicles::GetVehicle(wWidget.attachToVehicle);
            if (Vehicles::IsValid(vehicle))
                PlaceWidget(wWidget.widget, vehicle->GetPosition());
        }
    }
}

void RemoveWorldWidgetsForPed(int pedRef)
{
    WorldWidgets.erase(std::remove_if(WorldWidgets.begin(), WorldWidgets.end(),
        [pedRef](const WorldWidget& w) { return w.attachToPed == pedRef; }), WorldWidgets.end());
}

void RemoveWorldWidgetsForVehicle(int vehicleRef)
{
    WorldWidgets.erase(std::remove_if(WorldWidgets.begin(), WorldWidgets.end(),
        [vehicleRef](const WorldWidget& w) { return w.attachToVehicle == vehicleRef; }), WorldWidgets.end());
}
