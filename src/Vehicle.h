#pragma once

#include "pch.h"

#include "Checkpoint.h"
#include "Trunk.h"
#include "PoliceVehicleData.h"
#include "Inventory.h"

inline bool g_canShowCarWidgetAnyTime = false;

struct VehicleDocInfo
{
    std::string plate;
    std::string chassis;
    std::string renavam;
    
    bool isStolen;
    bool isDocumentExpired;

    VehicleDocInfo()
    {
        plate = randomPlate();
        chassis = randomVIN();
        renavam = randomRENAVAM();

        isStolen = false;
        isDocumentExpired = false;
    }
};

struct eVehicleFlags
{
    CRGBA blipColor = CRGBA(255, 255, 255);
    bool showBlip = false;
    int drivingToPed = -1;

    bool showWidget = false;
    bool isDrivingAway = false;

    bool chassisErased = false;
    bool swappedPlate = false;
    // Alvo do sistema ambiente de veiculo roubado na regiao
    bool isNearbyStolenTarget = false;
    bool pendingFleeDriving = false; // fuga de carro agendada apos ordem de parada
    bool fleeStartSet = false;
    float fleeStartX = 0, fleeStartY = 0, fleeStartZ = 0;
    float fleeStoppedMs = 0;
    float fleeMinDistOverride = 0;   // V220: distancia minima de fuga (m) so deste veiculo (0 = usa CHASE_MIN_FLEE_DISTANCE). Evento da moto = 1000
    bool fleeRolled = false;         // ja rolou a chance de fuga (ordem de parada) para este veiculo

    // Origem da viatura
    bool isDualPatrol = false;
    bool isBackup = false;
    bool isTransportUnit = false; // viatura pra conduzir
    bool hasBeenFrisked = false; // revista ja feita (libera apreender)
};

class Vehicle {
private:
    bool hasInitializedPeds = false;
    int modelId = 0;
public:
    int ref;
    void* ptr;

    eVehicleFlags flags;

    mszk::IWidget* widgetOptions = nullptr;

    VehicleDocInfo originalDoc;
    VehicleDocInfo currentDoc;

    int ownerDriver = -1;
    std::vector<int> ownerPassengers;

    int timeAlive = 0;
    unsigned long long lastMakeOwnersEnterMs = 0;
    int timeSinceLastRepair = 0;

    Checkpoint* trunkCheckpoint = nullptr;
    CVector trunkOffset = CVector(0, -4.0f, 0);

    Trunk* trunk;

    PoliceVehicleData* policeVehicleData = nullptr;

    Inventory inventory;
    void TryInitializeCarInventory();

    Vehicle(int ref, void* ptr);
    ~Vehicle();

    void Update();

    void ShowBlip(CRGBA color);
    void HideBlip();

    void RemoveBlips();

    CVector GetPosition();

    bool IsPlayerInside();

    int GetCurrentDriver();
    bool HasDriver();
    std::vector<int> GetCurrentPassengers();
    std::vector<int> GetCurrentOccupants();
    bool GetSeatThatPedBelongs(int pedRef, int& seatId);
    static int GetCurrentSeatOfPed(int carRef, int pedRef);

    void MakeOccupantsLeave();
    // Igual MakeOccupantsLeave, mas confere (poucas tentativas, sem spam) se TODOS desceram:
    // motorista E passageiros. Quem continuar dentro tenta sair de novo; no fim, remove do carro.
    // only = lista de peds que devem descer (os outros ficam no carro). nullptr = todos.
    void MakeAllOccupantsLeaveReliable(const std::vector<int>* only = nullptr);
    void MakeOwnersEnter();

    void SetOwners();
    std::vector<int> GetOwners();
    void ValidateOwners();

    void DestroyImmediate();
    void QueueDestroy(bool destroyOccupants = false);

    void TryInitializePedsInside();

    int GetModelId();

    bool IsAllOwnersInside();
    bool IsAnyOwnersLeavingOrEnteringCar();

    float GetSpeed();

    CRGBA GetBlipColor();

    void RemoveReferences();
};

// Veiculo "irregular" = qualquer irregularidade que o jogador ve no documento/consulta:
// roubado, documento VENCIDO, placa trocada ou chassi raspado.
// Usado pelas chances chance_of_fleeing_when_irregular /
// chance_of_suspect_running_away_when_vehicle_is_irregular.
inline bool IsVehicleIrregular(const Vehicle* v)
{
    if (!v) return false;
    return v->originalDoc.isStolen
        || v->currentDoc.isStolen
        || v->originalDoc.isDocumentExpired
        || v->currentDoc.isDocumentExpired
        || v->flags.swappedPlate
        || v->flags.chassisErased;
}
