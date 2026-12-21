#include "Vehicle.h"
#include <chrono>
#include <memory>
#include <algorithm>
#include <vector>

#include "Pullover.h"
#include "CleoFunctions.h"
#include "WorldWidgets.h"
#include "Peds.h"
#include "Vehicles.h"
#include "Chase.h"
#include "Escort.h"
#include "BackupUnits.h"
#include "PoliceVehicles.h"
#include "InventoryItemManager.h"
#include "Trunk.h"

extern bool freezingCriminals;

Vehicle::Vehicle(int ref, void* ptr)
{
    this->ref = ref;
    this->ptr = ptr;

    trunk = new Trunk(ref);

    {
        auto widget = menuSZK->CreateWidget(
            200,
            200,
            100,
            modData->GetFileFromMenuSZK("assets/widget_background1.png"),
            modData->GetFile("assets/widgets/widget_frisk_car.png")
        );
        widget->visible = false;

        WorldWidget w;
        w.widget = widget;
        w.attachToVehicle = ref;
        WorldWidgets.push_back(w);

        widget->onClick->Add([this]() {
            if (this->trunk && this->trunk->HasPedsInside() && !Escort::IsCarryingSomeone())
            {
                Escort::OpenRemoveTrunkPedMenu(this);
                return;
            }
            if (this->flags.isTransportUnit)
                Escort::OpenTransportVehicleMenu(this);
            else
                Pullover::OpenVehicleMenu(this);
        });

        widgetOptions = widget;
    }

    originalDoc.isStolen = calculateProbability(CHANCE_VEHICLE_STOLEN);
    originalDoc.isDocumentExpired = calculateProbability(CHANCE_VEHICLE_DOCUMENT_EXPIRED);

    flags.swappedPlate = calculateProbability(originalDoc.isStolen ? 0.50 : 0.05);
    if(flags.swappedPlate == false)
    {
        currentDoc = originalDoc;
    }

    if(originalDoc.isStolen)
    {
        if(calculateProbability(0.50))
        {
            flags.chassisErased = true;
        }
    }

    policeVehicleData = GetPoliceVehicleDataByModelId(GetModelId());
    if (policeVehicleData != nullptr)
    {
        trunkOffset = policeVehicleData->trunkOffset;
    }

    TryInitializeCarInventory();
}

void Vehicle::TryInitializeCarInventory()
{
    if (inventory.HasInitialized()) return;
    inventory.MarkAsInitialized();

    for (const auto& pair : InventoryItemManager::carItemDefinitions)
    {
        auto id = pair.first;
        auto def = pair.second;
        if (!ItemDefinitionContainFlag(*def, "can_spawn_on_any_car"))
            continue;
        if (calculateProbability((float)def->chance))
        {
            auto amount = getRandomNumber(1, def->maxAmount);
            inventory.AddItem(id, amount);
        }
    }
}

Vehicle::~Vehicle()
{
    fileLog->Log("Vehicle: ~Vehicle");

    // Nenhuma lista global pode continuar apontando para este objeto
    Chase::OnVehicleDestroyed(this);

    if(widgetOptions)
    {
        widgetOptions->Close();
        widgetOptions = nullptr;
    }
    RemoveWorldWidgetsForVehicle(ref);

    if(trunk)
    {
        delete trunk;
        trunk = nullptr;
    }

    if(trunkCheckpoint != nullptr)
    {
        Checkpoints::DestroyCheckpoint(trunkCheckpoint);
        trunkCheckpoint = nullptr;
    }
}

void Vehicle::Update()
{
    timeAlive = std::min(timeAlive + (int)menuSZK->deltaTime, 100000);
    timeSinceLastRepair = std::min(timeSinceLastRepair + (int)menuSZK->deltaTime, 100000);

    auto carPosition = GetPosition();
    auto playerPosition = *g_playerPosition;

    if(widgetOptions)
    {
        bool widgetVisible = false;

        if(distanceBetweenPoints(carPosition, playerPosition) < 15.0f)
        {
            widgetVisible = flags.showWidget;

            if(g_canShowCarWidgetAnyTime) widgetVisible = true;
        }

        widgetOptions->visible = widgetVisible;
    }
 
    if(!hasInitializedPeds)
    {
        TryInitializePedsInside();
    }

    // Reparo anti-explosao a cada 5s (antes era 1s e spamava debug)
    auto carHealth = GET_CAR_HEALTH(ref);
    if(carHealth < 300 && timeSinceLastRepair > 5000)
    {
        timeSinceLastRepair = 0;
        SET_CAR_HEALTH(ref, 350);
    }

    // Porta-malas: config ini OU viatura de emergencia com carga especial (resgate/cientifica)
    int mid = GetModelId();
    bool emergencyModel = (mid == 416 || mid == 407 || mid == 596 || mid == 597 || mid == 598 || mid == 599
        || mid == 490 || mid == 523 || mid == 528);
    const bool isCarrying = Escort::IsCarryingSomeone();
    const bool hasTrunkPeds = (trunk && trunk->HasPedsInside());

    // Circulo vermelho SO enquanto estiver CARREGANDO (pra colocar no porta-malas)
    // Nao aparece quando so tem gente la dentro / sem carregar
    const bool showTrunkMarker =
        isCarrying &&
        (PoliceVehicles::HasTrunkConfig(mid) || emergencyModel);

    // Mantem rotacao/invert dos peds no porta-malas (turret sobrescreve heading)
    if (hasTrunkPeds)
        trunk->ApplySeatHeadings();

    // Edicao de posicao do trunk (menu customize)
    const bool showEditMarker =
        !isCarrying &&
        (ref == g_trunkEditingVehicleRef) &&
        (PoliceVehicles::HasTrunkConfig(mid) || emergencyModel);

    if (showTrunkMarker || showEditMarker)
    {
        auto trunkPosition = GetCarPositionWithOffset(ref, trunkOffset);

        if (!trunkCheckpoint)
        {
            trunkCheckpoint = Checkpoints::CreateCheckpoint(trunkPosition);
        }

        trunkCheckpoint->position = trunkPosition;
        trunkCheckpoint->onEnterCheckpoint = nullptr;
    }
    else
    {
        if (trunkCheckpoint != nullptr)
        {
            Checkpoints::DestroyCheckpoint(trunkCheckpoint);
            trunkCheckpoint = nullptr;
        }
    }

    // Widget "tirar criminoso": SO fora da viatura, <=5m, com gente no porta-malas,
    // sem carregar, e NAO viatura NPC
    if (widgetOptions)
    {
        bool showRemoveWidget = false;
        int player = GetPlayerActor();
        const bool playerInThisCar =
            ACTOR_DEFINED(player) && IS_CHAR_IN_ANY_CAR(player) && (GetVehiclePedIsUsing(player) == ref);
        const bool playerInAnyCar =
            ACTOR_DEFINED(player) && IS_CHAR_IN_ANY_CAR(player);

        // Durante edicao de porta-malas: NUNCA mostra "remover criminoso"
        if (ref == g_trunkEditingVehicleRef)
        {
            showRemoveWidget = false;
        }
        else if (hasTrunkPeds && !isCarrying && !playerInAnyCar)
        {
            double dist = distanceBetweenPoints(carPosition, playerPosition);
            if (dist <= 5.0)
            {
                int drv = GetCurrentDriver();
                bool isNpcVeh = (flags.isBackup || flags.isDualPatrol || flags.isTransportUnit);
                if (drv > 0 && ACTOR_DEFINED(player) && drv != player)
                    isNpcVeh = true;
                if (!isNpcVeh)
                    showRemoveWidget = true;
            }
        }
        if (showRemoveWidget)
            widgetOptions->visible = true;
        else if (playerInThisCar || playerInAnyCar)
        {
            // Dentro de qualquer viatura: nao forca o widget de tirar
            // (o bloco de showWidget padrao ja rodou acima; se so tinha tirar, esconde)
            if (hasTrunkPeds && !flags.showWidget && !g_canShowCarWidgetAnyTime)
                widgetOptions->visible = false;
        }
    }
}

void Vehicle::ShowBlip(CRGBA color)
{
    flags.showBlip = true;
    flags.blipColor = color;
}

void Vehicle::HideBlip()
{
    flags.showBlip = false;
}

void Vehicle::RemoveBlips()
{
    HideBlip();

    auto occupants = GetCurrentOccupants();

    for(auto pedRef : occupants)
    {
        auto ped = Peds::GetPed(pedRef);
        if(!ped) continue; // ocupante nao registrado / ja removido
        ped->HideBlip();
    }
}

CVector Vehicle::GetPosition()
{
    return GetCarPosition(ref);
}

bool Vehicle::IsPlayerInside()
{
    // Antes retornava sempre false — podia marcar o carro do jogador como roubado
    int player = GetPlayerActor();
    if (!ACTOR_DEFINED(player)) return false;
    if (!IS_CHAR_IN_ANY_CAR(player)) return false;
    int playerCar = GetVehiclePedIsUsing(player);
    return (playerCar > 0 && playerCar == ref);
}

int Vehicle::GetCurrentDriver()
{
    auto refDriver = GET_DRIVER_OF_CAR(ref);
    return refDriver;
}

bool Vehicle::HasDriver()
{
    auto driver = GetCurrentDriver();
    return driver > 0;
}

std::vector<int> Vehicle::GetCurrentPassengers()
{
    std::vector<int> passengers;

    auto maxPassengers = CAR_MAX_PASSENGERS(ref);

    for(int seatId = 0; seatId < maxPassengers; seatId++)
    {
        if(!CAR_PASSENGER_SEAT_FREE(ref, seatId))
        {
            auto passengerHandle = GET_ACTOR_HANDLE_FROM_CAR_PASSENGER_SEAT(ref, seatId);
            passengers.push_back(passengerHandle);
        }
    }

    return passengers;
}

std::vector<int> Vehicle::GetCurrentOccupants()
{
    std::vector<int> occupants;

    auto driverRef = GetCurrentDriver();
    if (driverRef > 0)
    {
        occupants.push_back(driverRef);
    }

    auto passengers = GetCurrentPassengers();
    occupants.insert(occupants.end(), passengers.begin(), passengers.end());

    return occupants;
}

bool Vehicle::GetSeatThatPedBelongs(int pedRef, int& seatId)
{
    // DRIVER É seatId 0
    if(ownerDriver == pedRef)
    {
        seatId = 0;
        return true;
    }

    // PASSAGEIROS seatId 0 até 3
    for(int i = 0; i < ownerPassengers.size(); i++)
    {
        if(ownerPassengers[i] == pedRef)
        {
            seatId = i + 1;
            return true;
        }
    }

    seatId = -1;
    return false;
}

int Vehicle::GetCurrentSeatOfPed(int carRef, int pedRef)
{
    auto driverRef = GET_DRIVER_OF_CAR(carRef);

    if(driverRef > 0)
    {
        if(driverRef == pedRef)
        {
            return 0;
        }
    }

    auto maxPassengers = CAR_MAX_PASSENGERS(carRef);

    for(int seatId = 0; seatId < maxPassengers; seatId++)
    {
        if(!CAR_PASSENGER_SEAT_FREE(carRef, seatId))
        {
            auto passengerHandle = GET_ACTOR_HANDLE_FROM_CAR_PASSENGER_SEAT(carRef, seatId);

            if(pedRef == passengerHandle) return seatId + 1;
        }
    }

    return -1;
}

void Vehicle::MakeOccupantsLeave()
{
    fileLog->Log("Vehicle: MakeOccupantsLeave");
    
    auto ocuppants = GetCurrentOccupants();

    for(auto pedRef : ocuppants)
    {
        if (pedRef <= 0 || !ACTOR_DEFINED(pedRef)) continue;
        auto ped = Peds::GetPed(pedRef);
        if (!ped || !Peds::IsValid(ped))
        {
            // V219: ocupante nao registrado (passageiro) tambem desce, antes era ignorado e ficava no carro
            if (IS_CHAR_IN_ANY_CAR(pedRef) && pedRef != GetPlayerActor())
            {
                CLEAR_ACTOR_TASK(pedRef);
                EXIT_CAR_AS_ACTOR(pedRef);
            }
            continue;
        }
        ped->LeaveCar();
    }
}

// Passo da conferencia de saida. Maximo kLeaveMaxAttempts passos, 1 a cada 1,5 s (nao fica em loop).
static constexpr int kLeaveMaxAttempts = 5;
static void LeaveReliableStep(int carRef, int attempt, std::shared_ptr<std::vector<int>> only)
{
    if (!CAR_DEFINED(carRef)) return;
    auto veh = Vehicles::GetVehicle(carRef);
    if (!veh || !Vehicles::IsValid(veh)) return;

    // ocupantes atuais + donos (passageiro pode nao aparecer na leitura dos bancos)
    std::vector<int> refs = veh->GetCurrentOccupants();
    for (int r : veh->GetOwners())
        if (std::find(refs.begin(), refs.end(), r) == refs.end())
            refs.push_back(r);

    if (only)
    {
        // so os que devem descer
        refs.erase(std::remove_if(refs.begin(), refs.end(), [&](int r) {
            return std::find(only->begin(), only->end(), r) == only->end();
        }), refs.end());
    }

    const int player = GetPlayerActor();
    bool anyInside = false;

    for (int pedRef : refs)
    {
        if (pedRef <= 0 || pedRef == player || !ACTOR_DEFINED(pedRef)) continue;
        if (!IS_CHAR_IN_ANY_CAR(pedRef)) continue;

        auto ped = Peds::GetPed(pedRef);
        const bool registered = (ped && Peds::IsValid(ped));

        anyInside = true;

        // V219: a partir da 4a tentativa remove do carro (antes so na 5a) e funciona mesmo sem o ped registrado
        if (attempt < kLeaveMaxAttempts - 2)
        {
            if (registered) ped->LeaveCar();
            else { CLEAR_ACTOR_TASK(pedRef); EXIT_CAR_AS_ACTOR(pedRef); }
        }
        else
        {
            // remove do carro mantendo a posicao (o Ped::Update dispara o evento de saida)
            if (registered) ped->isLeavingCar = true;
            REMOVE_CHAR_FROM_CAR_MAINTAIN_POSITION(pedRef, carRef);
        }
    }

    if (anyInside && attempt + 1 < kLeaveMaxAttempts)
        WAIT(1500, [carRef, attempt, only]() { LeaveReliableStep(carRef, attempt + 1, only); });
}

void Vehicle::MakeAllOccupantsLeaveReliable(const std::vector<int>* onlyPeds)
{
    if (!CAR_DEFINED(ref)) return;

    // Carro parado: passageiro nao consegue descer com o carro andando
    SET_CAR_MAX_SPEED(ref, 0.0f);

    std::shared_ptr<std::vector<int>> only;
    if (onlyPeds)
    {
        only = std::make_shared<std::vector<int>>(*onlyPeds);
        for (int pedRef : *only)
        {
            if (pedRef <= 0 || !ACTOR_DEFINED(pedRef)) continue;
            auto ped = Peds::GetPed(pedRef);
            if (!ped || !Peds::IsValid(ped))
            {
                // V219: passageiro nao registrado tambem desce
                if (IS_CHAR_IN_ANY_CAR(pedRef) && pedRef != GetPlayerActor())
                {
                    CLEAR_ACTOR_TASK(pedRef);
                    EXIT_CAR_AS_ACTOR(pedRef);
                }
                continue;
            }
            ped->LeaveCar();
        }
    }
    else
    {
        MakeOccupantsLeave();
    }

    const int carRef = ref;
    WAIT(1500, [carRef, only]() { LeaveReliableStep(carRef, 1, only); });
}

void Vehicle::MakeOwnersEnter()
{
    // AICop chamava isto TODO frame (~90x/s) quando o policial estava longe e ninguem entrando:
    // mandava tarefa nova pra cada ped a cada frame. Agora no maximo 1x por segundo por veiculo.
    {
        unsigned long long nowMs = (unsigned long long)std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        if (lastMakeOwnersEnterMs != 0 && nowMs - lastMakeOwnersEnterMs < 1000ULL) return;
        lastMakeOwnersEnterMs = nowMs;
    }

    fileLog->Log("Vehicle: MakeOwnersEnter");

    if (!CAR_DEFINED(ref)) return;

    auto owners = GetOwners();

    for(auto pedRef : owners)
    {
        if (pedRef <= 0 || !ACTOR_DEFINED(pedRef)) continue;
        auto ped = Peds::GetPed(pedRef);
        if (!ped || !Peds::IsValid(ped)) continue;

        int seatId = -1;
        GetSeatThatPedBelongs(pedRef, seatId);
        if (seatId < 0) seatId = 0;

        ped->EnterVehicle(ref, seatId);
    }
}

void Vehicle::SetOwners()
{
    fileLog->Log("Vehicle: SetOwners");

    ownerPassengers.clear();
    ownerDriver = -1;

    auto driverRef = GetCurrentDriver();
    if(driverRef > 0)
    {
        ownerDriver = driverRef;

        auto ped = Peds::GetPed(driverRef);
        if(ped) ped->vehicleOwned = ref; // motorista pode nao estar registrado (ex.: o proprio player)
    }

    auto passengersRef = GetCurrentPassengers();
    for(auto passengerRef : passengersRef)
    {
        ownerPassengers.push_back(passengerRef);
    }

    TryInitializePedsInside();
}

std::vector<int> Vehicle::GetOwners()
{
    std::vector<int> owners;

    if(ownerDriver > 0)
    {
        if(ACTOR_DEFINED(ownerDriver))
        {
            owners.push_back(ownerDriver);
        }
    }

    if(ownerPassengers.size() > 0)
    {
        for(auto passengerRef : ownerPassengers)
        {
            if(passengerRef <= 0) continue;
            if(!ACTOR_DEFINED(passengerRef)) continue;

            owners.push_back(passengerRef);
        }
    }
    return owners;
}

void Vehicle::ValidateOwners()
{
    // caso não tenha referência válida do veículo
    if (!CAR_DEFINED(ref))
        return;

    // checa se o motorista atual ainda é válido
    bool hasValidDriver = ACTOR_DEFINED(ownerDriver);
    if (hasValidDriver)
    {
        auto driver = Peds::GetPed(ownerDriver);
        if (!driver || driver->IsDeadOrInconcious())
            hasValidDriver = false;
    }

    // se não tem motorista válido, tenta promover um passageiro
    if (!hasValidDriver)
    {
        int newDriverRef = -1;

        // percorre os passageiros procurando um válido
        for (auto it = ownerPassengers.begin(); it != ownerPassengers.end(); ++it)
        {
            auto pedRef = *it;

            if (!ACTOR_DEFINED(pedRef))
                continue;

            auto ped = Peds::GetPed(pedRef);
            if (!ped) continue;
            if (ped->IsDeadOrInconcious()) continue;

            // achou um bom candidato
            newDriverRef = pedRef;
            ownerDriver = pedRef;
            ped->vehicleOwned = ref;

            // remove dos passageiros, já que agora é o motorista
            ownerPassengers.erase(it);
            break;
        }

        // se achou um novo motorista, pode logar ou atualizar algo
        if (newDriverRef > 0)
        {
            fileLog->Log("Vehicle: Promoted passenger to driver");
        }
        else
        {
            // nenhum passageiro válido -> veículo fica sem motorista
            ownerDriver = -1;
            fileLog->Log("Vehicle: Driver dead and no passengers to promote");
        }
    }

    // remove passageiros mortos/inválidos
    std::vector<int> validPassengers;
    for (auto pedRef : ownerPassengers)
    {
        if (!ACTOR_DEFINED(pedRef))
            continue;

        auto ped = Peds::GetPed(pedRef);
        if (!ped || ped->IsDeadOrInconcious())
            continue;

        validPassengers.push_back(pedRef);
    }

    ownerPassengers = validPassengers;
}

void Vehicle::DestroyImmediate()
{
    if(!CAR_DEFINED(ref)) return;

    DESTROY_CAR(ref);
    Vehicles::RemoveVehicle(ref);
}

void Vehicle::QueueDestroy(bool destroyOccupants)
{
    QueueDestroyVehicle(ref);

    if(destroyOccupants)
    {
        for(auto ref : GetCurrentOccupants())
        {
            auto ped = Peds::GetPed(ref);
            if(!ped) continue;
            ped->QueueDestroy();
        }
    }
}



void Vehicle::TryInitializePedsInside()
{
    if(hasInitializedPeds) return;
    hasInitializedPeds = true;

    fileLog->Log("Vehicle: TryInitializePedsInside");

    auto ocuppants = GetCurrentOccupants();

    if(ocuppants.size() > 0)
    {
        for(auto pedRef : ocuppants)
        {
            auto ped = Peds::GetPed(pedRef);
            if(!ped) continue;
            ped->InitializeOnVehicle(ref);
        }
    }
}

int Vehicle::GetModelId()
{
    if(modelId <= 0)
    {
        modelId = GET_CAR_MODEL(ref);
    }

    return modelId;
}

bool Vehicle::IsAllOwnersInside()
{
    auto owners = GetOwners();

    if(owners.size() == 0) return false;
    if(GetCurrentOccupants().size() == 0) return false;

    for(auto ownerRef : owners)
    {
        auto owner = Peds::GetPed(ownerRef);
        if(!owner) continue; // dono removido do jogo: nao conta (antes: ponteiro nulo)

        if(!owner->IsInAnyCar()) return false;
    }
    
    return true;
}

bool Vehicle::IsAnyOwnersLeavingOrEnteringCar()
{
    auto owners = GetOwners();

    if(owners.size() == 0) return false;

    for(auto ownerRef : owners)
    {
        auto owner = Peds::GetPed(ownerRef);
        if(!owner) continue; // dono removido do jogo

        if(owner->isLeavingCar) return true;
        if(owner->isEnteringCar) return true;
    }

    return false;
}

float Vehicle::GetSpeed()
{
    return CAR_SPEED(ref);
}

CRGBA Vehicle::GetBlipColor()
{
    if(ownerDriver > 0 && ACTOR_DEFINED(ownerDriver))
    {
        auto driver = Peds::GetPed(ownerDriver);

        if(driver)
        {
            if(driver->flags.showBlip) return driver->flags.blipColor;
        }
    }

    for(auto occupantRef : GetCurrentOccupants())
    {
        auto ped = Peds::GetPed(occupantRef);

        if(ped)
        {
            if(ped->flags.showBlip)
            {
                return ped->flags.blipColor;
            }
        }
    }

    return flags.blipColor;
}

void Vehicle::RemoveReferences()
{
    REMOVE_REFERENCES_TO_CAR(ref);

    for(auto pedRef : GetCurrentOccupants())
    {
        REMOVE_REFERENCES_TO_ACTOR(pedRef);
    }
}
