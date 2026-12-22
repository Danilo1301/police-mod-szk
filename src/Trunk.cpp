#include "Trunk.h"
#include <unordered_map>

#include "CleoFunctions.h"
#include "Peds.h"
#include "Vehicles.h"
#include "BottomMessage.h"
#include "ModelLoader.h"
#include "PoliceVehicles.h"
#include "IniReaderWriter.hpp"
#include "Checkpoint.h"
#include <string>
#include <cmath>
#include <algorithm>

int g_trunkEditingVehicleRef = -1;


Trunk::Trunk(int vehicleRef)
{
    this->vehicleRef = vehicleRef;
}

// Config do porta-malas do veiculo (instancia > ini por modelo). nullptr se nao houver.
static const PoliceVehicleData* GetTrunkConfigFor(Vehicle* vehicle)
{
    if (!vehicle) return nullptr;
    if (vehicle->policeVehicleData) return vehicle->policeVehicleData;
    int modelId = vehicle->GetModelId();
    if (PoliceVehicles::HasTrunkConfig(modelId))
        return &PoliceVehicles::trunkByModelId[modelId];
    return nullptr;
}

int Trunk::GetCapacity()
{
    auto cfg = GetTrunkConfigFor(Vehicles::GetVehicle(vehicleRef));
    return (cfg && cfg->trunkSingleOccupant) ? 1 : 2;
}

std::string Trunk::GetAnimName()
{
    auto cfg = GetTrunkConfigFor(Vehicles::GetVehicle(vehicleRef));
    if (cfg && !cfg->trunkAnim.empty()) return cfg->trunkAnim;
    return "algemadovtr"; // padrao: algemado na viatura
}


// Normaliza angulo 0..360
static float Trunk_NormAng(float a)
{
    while (a >= 360.0f) a -= 360.0f;
    while (a < 0.0f) a += 360.0f;
    return a;
}

// Passo de rotacao do menu: 30 graus
static float Trunk_SnapRot30(float a)
{
    a = Trunk_NormAng(a);
    int step = (int)(a / 30.0f + 0.5f);
    if (step >= 12) step = 0;
    return (float)(step * 30);
}

// Turret GTA so tem 4 orientacoes (0 frente, 1 esq, 2 tras, 3 dir).
// Usa o cardenal mais proximo; o heading fino vem do SET_CHAR_HEADING.
static int Trunk_TurretFromDeg(float seatRot)
{
    int r = (int)(Trunk_NormAng(seatRot) + 45.0f) / 90;
    r %= 4;
    if (r < 0) r += 4;
    return r;
}

// Offset da animacao em relacao ao heading do ped.
// "algemadovtr" esta alinhada (0). "paciente1" a animacao gira o root ~+90
// em relacao ao heading — aplica -90 SEMPRE (edicao e ocupante real iguais).
// Assim o que aparece em Editar porta-malas e o mesmo no passageiro de verdade.
static float Trunk_AnimHeadingBias(const std::string& anim, int /*thisVehicleRef*/)
{
    if (anim == "paciente1")
        return -90.0f;
    return 0.0f;
}

void Trunk::AddPedToTrunk(int pedRef)
{
    if (!ACTOR_DEFINED(pedRef) || !CAR_DEFINED(vehicleRef))
        return;

    auto vehicle = Vehicles::GetVehicle(vehicleRef);
    if (!vehicle) return;

    // Maximo 2 criminosos no porta-malas (1 se "apenas um ocupante")
    CheckForNulls();
    const int capacity = GetCapacity();
    const bool singleOccupant = (capacity == 1);
    const std::string trunkAnimName = GetAnimName();
    if ((int)pedsInside.size() >= capacity)
    {
        BottomMessage::SetMessage(GetTranslatedText("t_police_car_full"), 3000);
        return;
    }
    // Ja esta dentro
    if (std::find(pedsInside.begin(), pedsInside.end(), pedRef) != pedsInside.end())
        return;

    int modelId = vehicle->GetModelId();

    // Posicao do assento no trunk (config trunks/ ou default)
    CVector seatPosition = CVector(0.30f, -2.60f, 0.90f); // igual veiculo policia (490)
    if (vehicle->policeVehicleData)
        seatPosition = vehicle->policeVehicleData->trunkSeatPosition;
    else if (PoliceVehicles::HasTrunkConfig(modelId))
        seatPosition = PoliceVehicles::trunkByModelId[modelId].trunkSeatPosition;
    else if (modelId == 416) // ambulancia / IML
        seatPosition = CVector(0.0f, -1.80f, 0.85f);

    // Escolhe espaco VAZIO: +X ou -X (nao empilha no mesmo)
    const float slotA = seatPosition.x;
    const float slotB = -seatPosition.x;
    bool usedA = false, usedB = false;
    for (int pr : pedsInside)
    {
        auto it = pedFixedOffsetX.find(pr);
        float ux = (it != pedFixedOffsetX.end()) ? it->second : 0.f;
        if (std::fabs(ux - slotA) < 0.05f) usedA = true;
        else if (std::fabs(ux - slotB) < 0.05f) usedB = true;
        else if (!usedA) usedA = true; // fallback por ordem
        else usedB = true;
    }
    float x = !usedA ? slotA : slotB;
    if (singleOccupant) { x = slotA; usedA = false; usedB = false; } // sempre a posicao principal
    if (usedA && usedB)
    {
        BottomMessage::SetMessage(GetTranslatedText("t_police_car_full"), 3000);
        return;
    }

    pedsInside.push_back(pedRef);
    int index = (int)pedsInside.size() - 1;

    auto ped = Peds::GetPed(pedRef);
    if (ped)
    {
        ped->flags.isFleeing = false;
        ped->flags.showWidget = false;
        ped->ClearAnim();
    }

    // Estabiliza: limpa tarefas e congela antes de prender no turret
    CLEAR_ACTOR_TASK(pedRef);
    FREEZE_CHAR_POSITION(pedRef, true);

    // Rotacao + invert (lido ANTES do put no turret)
    // O turret do GTA ignora SET_CHAR_HEADING — a orientacao vem do parametro "position":
    // 0=frente, 1=esquerda, 2=tras, 3=direita (relativo ao veiculo)
    float seatRot = 0.0f;
    bool invert = false;
    if (vehicle->policeVehicleData)
    {
        seatRot = vehicle->policeVehicleData->trunkSeatRotation;
        invert = vehicle->policeVehicleData->trunkInvert;
    }
    else if (PoliceVehicles::HasTrunkConfig(modelId))
    {
        seatRot = PoliceVehicles::trunkByModelId[modelId].trunkSeatRotation;
        invert = PoliceVehicles::trunkByModelId[modelId].trunkInvert;
    }
    if (singleOccupant) invert = false;
    if (invert && (x < 0.0f))
        seatRot += 180.0f;
    while (seatRot >= 360.0f) seatRot -= 360.0f;
    while (seatRot < 0.0f) seatRot += 360.0f;

    // Guarda posicao/rotacao fixas deste ped (nao muda se o outro sair)
    pedFixedOffsetX[pedRef] = x;
    pedFixedSeatRot[pedRef] = seatRot;

    // Mapeia graus (passo 30) para position do turret (0..3 = cardenais)
    seatRot = Trunk_SnapRot30(seatRot);
    pedFixedSeatRot[pedRef] = seatRot; // sobrescreve com snap
    int rDeg = (int)seatRot;
    int turretPos = Trunk_TurretFromDeg(seatRot);

    fileLog->Log("put into turret pos=" + std::to_string(turretPos) + " rot=" + std::to_string(rDeg));

    // position = orientacao relativa ao carro; angle_limit 360 permite livre
    PUT_ACTOR_INTO_TURRET_ON_CAR(pedRef, vehicleRef, x, seatPosition.y, seatPosition.z, turretPos, 360.0f, 0);

    // Mantem congelado no turret (nao sai sozinho / ragdoll)
    FREEZE_CHAR_POSITION(pedRef, true);

    // Heading absoluta (carH + seatRot + bias da anim, se houver)
    {
        float carH = GET_CAR_Z_ANGLE(vehicleRef);
        float finalH = carH + seatRot + Trunk_AnimHeadingBias(trunkAnimName, vehicleRef);
        finalH = Trunk_NormAng(finalH);
        SET_CHAR_HEADING(pedRef, finalH);
    }

    if (ped)
    {
        // Anim DESTA viatura (padrao: algemado na viatura; ex.: "paciente1")
        ped->SetAnim(trunkAnimName, "PED");
        ped->flags.showWidget = false;
        ped->flags.beeingEscorted = true;
        // REAPPLY_HEADING_AFTER_ANIM: anim pode resetar orientacao
        {
            float carH = GET_CAR_Z_ANGLE(vehicleRef);
            float finalH = Trunk_NormAng(carH + seatRot + Trunk_AnimHeadingBias(trunkAnimName, vehicleRef));
            SET_CHAR_HEADING(pedRef, finalH);
        }
    }

    // Re-put + heading apos ticks (garante que o turret nao resete a orientacao)
    const float headingToKeep = Trunk_NormAng(GET_CAR_Z_ANGLE(vehicleRef) + seatRot + Trunk_AnimHeadingBias(trunkAnimName, vehicleRef));
    const int turretPosKeep = turretPos;
    const float offX = x;
    const float offY = seatPosition.y;
    const float offZ = seatPosition.z;
    const int vehRefKeep = vehicleRef;
    WAIT(200, [pedRef, headingToKeep, turretPosKeep, offX, offY, offZ, vehRefKeep, trunkAnimName]() {
        if (!ACTOR_DEFINED(pedRef) || !CAR_DEFINED(vehRefKeep)) return;
        REMOVE_ACTOR_FROM_TURRET_MODE(pedRef);
        PUT_ACTOR_INTO_TURRET_ON_CAR(pedRef, vehRefKeep, offX, offY, offZ, turretPosKeep, 360.0f, 0);
        FREEZE_CHAR_POSITION(pedRef, true);
        auto p = Peds::GetPed(pedRef);
        if (p) p->SetAnim(trunkAnimName, "PED");
        // heading DEPOIS da anim — senao a anim sobrescreve a orientacao
        float h = headingToKeep;
        while (h >= 360.0f) h -= 360.0f;
        while (h < 0.0f) h += 360.0f;
        SET_CHAR_HEADING(pedRef, h);
    });
    WAIT(600, [pedRef, headingToKeep, turretPosKeep, offX, offY, offZ, vehRefKeep, trunkAnimName]() {
        if (!ACTOR_DEFINED(pedRef) || !CAR_DEFINED(vehRefKeep)) return;
        REMOVE_ACTOR_FROM_TURRET_MODE(pedRef);
        PUT_ACTOR_INTO_TURRET_ON_CAR(pedRef, vehRefKeep, offX, offY, offZ, turretPosKeep, 360.0f, 0);
        FREEZE_CHAR_POSITION(pedRef, true);
        auto p = Peds::GetPed(pedRef);
        if (p) p->SetAnim(trunkAnimName, "PED");
        // heading DEPOIS da anim — senao a anim sobrescreve a orientacao
        float h = headingToKeep;
        while (h >= 360.0f) h -= 360.0f;
        while (h < 0.0f) h += 360.0f;
        SET_CHAR_HEADING(pedRef, h);
    });

    if (ped && (ped->flags.isRescuePatient || ped->flags.isForensicBody))
        BottomMessage::SetMessage(GetTranslatedText("t_placed_in_police_car"), 2000);
    else
        BottomMessage::SetMessage(GetTranslatedText("t_placed_in_trunk"), 2000);
}

void Trunk::RemoveAllPeds(bool silent)
{
    auto pedsRefCopy = pedsInside;

    for(auto pedRef : pedsRefCopy)
    {
        RemovePed(pedRef, silent);
    }
}

void Trunk::RemovePed(int pedRef, bool silent)
{
    auto vehicle = Vehicles::GetVehicle(vehicleRef);

    auto it = std::find(pedsInside.begin(), pedsInside.end(), pedRef);
    if (it == pedsInside.end())
        return;

    if (ACTOR_DEFINED(pedRef))
    {
        try {
            FREEZE_CHAR_POSITION(pedRef, false);
            REMOVE_ACTOR_FROM_TURRET_MODE(pedRef);
        } catch (...) {}
    }

    auto ped = Peds::GetPed(pedRef);
    if (ped)
    {
        ped->ClearAnim();
        if (vehicle && CAR_DEFINED(vehicleRef))
        {
            try {
                auto newPosition = GetCarPositionWithOffset(vehicleRef, vehicle->trunkOffset);
                ped->SetPosition(newPosition);
            } catch (...) {}
        }
    }

    if (!silent)
        BottomMessage::SetMessage(GetTranslatedText("t_removed_from_trunk"), 2000);
    pedsInside.erase(it);
    pedFixedOffsetX.erase(pedRef);
    pedFixedSeatRot.erase(pedRef);

    // Nao re-aplica turret/anim no que ficou — mantem posicao e rotacao originais
}

void Trunk::RefreshSeats()
{
    if (!CAR_DEFINED(vehicleRef)) return;
    auto vehicle = Vehicles::GetVehicle(vehicleRef);
    if (!vehicle) return;

    int modelId = vehicle->GetModelId();
    CVector seatPosition = CVector(0.30f, -2.60f, 0.90f);
    if (vehicle->policeVehicleData)
        seatPosition = vehicle->policeVehicleData->trunkSeatPosition;
    else if (PoliceVehicles::HasTrunkConfig(modelId))
        seatPosition = PoliceVehicles::trunkByModelId[modelId].trunkSeatPosition;
    else if (modelId == 416)
        seatPosition = CVector(0.0f, -1.80f, 0.85f);

    float seatRotBase = 0.0f;
    bool invert = false;
    if (vehicle->policeVehicleData)
    {
        seatRotBase = vehicle->policeVehicleData->trunkSeatRotation;
        invert = vehicle->policeVehicleData->trunkInvert;
    }
    else if (PoliceVehicles::HasTrunkConfig(modelId))
    {
        seatRotBase = PoliceVehicles::trunkByModelId[modelId].trunkSeatRotation;
        invert = PoliceVehicles::trunkByModelId[modelId].trunkInvert;
    }

    for (size_t i = 0; i < pedsInside.size(); ++i)
    {
        int pr = pedsInside[i];
        if (!ACTOR_DEFINED(pr)) continue;

        try {
            REMOVE_ACTOR_FROM_TURRET_MODE(pr);
        } catch (...) {}

        // Mantem X/rot fixos do ped (nao flipa ao ficar sozinho)
        float x = seatPosition.x;
        auto itX = pedFixedOffsetX.find(pr);
        if (itX != pedFixedOffsetX.end())
            x = itX->second;
        else if ((int)i % 2 == 1 && GetCapacity() > 1)
            x = -x;

        float seatRot = seatRotBase;
        auto itR = pedFixedSeatRot.find(pr);
        if (itR != pedFixedSeatRot.end())
            seatRot = itR->second;
        else if (invert && ((int)i % 2 == 1))
            seatRot += 180.0f;
        while (seatRot >= 360.0f) seatRot -= 360.0f;
        while (seatRot < 0.0f) seatRot += 360.0f;

        seatRot = Trunk_SnapRot30(seatRot);
        int rDeg = (int)seatRot;
        int turretPos = Trunk_TurretFromDeg(seatRot);

        try {
            CLEAR_ACTOR_TASK(pr);
            FREEZE_CHAR_POSITION(pr, true);
            PUT_ACTOR_INTO_TURRET_ON_CAR(pr, vehicleRef, x, seatPosition.y, seatPosition.z, turretPos, 360.0f, 0);
            FREEZE_CHAR_POSITION(pr, true);

            auto p = Peds::GetPed(pr);
            if (p)
            {
                p->flags.isFleeing = false;
                p->flags.showWidget = false;
                p->SetAnim(GetAnimName(), "PED");
            }

            float carH = GET_CAR_Z_ANGLE(vehicleRef);
            float finalH = Trunk_NormAng(carH + seatRot + Trunk_AnimHeadingBias(GetAnimName(), vehicleRef));
            SET_CHAR_HEADING(pr, finalH);
        } catch (...) {}
    }
}

void Trunk::CreatePreviewPeds()
{
    fileLog->Log("CreatePreviewPeds");
    const int vehicleRefCopy = vehicleRef;

    // limpa preview anterior se existir
    if (auto v0 = Vehicles::GetVehicle(vehicleRefCopy))
    {
        if (v0->trunk)
        {
            auto old = v0->trunk->GetPedsInTrunk();
            v0->trunk->RemoveAllPeds();
            for (auto r : old)
            {
                if (auto p = Peds::GetPed(r))
                    p->QueueDestroy();
            }
        }
    }

    ModelLoader::AddModelToLoad(193);
    ModelLoader::LoadAll([vehicleRefCopy]() {
        auto vehicle = Vehicles::GetVehicle(vehicleRefCopy);
        if (!vehicle || !vehicle->trunk)
            return;

        auto playerActor = GetPlayerActor();
        if (!playerActor)
            return;

        auto position = GetPedPositionWithOffset(playerActor, CVector(0, 0, 10));

        int ped1Handle = CREATE_ACTOR_PEDTYPE(PedType::Special, 193, position.x, position.y, position.z);
        // "Apenas um ocupante": so 1 ped de preview (posicao principal)
        int ped2Handle = 0;
        if (vehicle->trunk->GetCapacity() > 1)
            ped2Handle = CREATE_ACTOR_PEDTYPE(PedType::Special, 193, position.x, position.y, position.z);

        // SEM WAIT: AddPedToTrunk no mesmo callback do LoadAll (modelos ja carregados)
        // Isso evita SIGSEGV em CleoFunctions::Update
        if (ped1Handle)
        {
            Peds::RegisterPed(ped1Handle);
            vehicle->trunk->AddPedToTrunk(ped1Handle);
        }
        if (ped2Handle)
        {
            Peds::RegisterPed(ped2Handle);
            vehicle->trunk->AddPedToTrunk(ped2Handle);
        }
    });
}

void Trunk::UpdatePreviewPeds()
{
    // Sem preview peds — nada a atualizar
    auto vehicle = Vehicles::GetVehicle(vehicleRef);
    if (!vehicle || !vehicle->trunk)
        return;
    // se no futuro houver peds, reposiciona com seguranca
    auto pedsInTrunk = vehicle->trunk->GetPedsInTrunk();
    if (pedsInTrunk.empty())
        return;
    std::vector<int> copy = pedsInTrunk;
    vehicle->trunk->RemoveAllPeds();
    for (auto pedRef : copy)
    {
        if (Peds::GetPed(pedRef) && ACTOR_DEFINED(pedRef))
            vehicle->trunk->AddPedToTrunk(pedRef);
    }
}

void Trunk::CheckForNulls()
{
    pedsInside.erase(
        std::remove_if(pedsInside.begin(), pedsInside.end(),
            [this](auto ref)
            {
                auto ped = Peds::GetPed(ref);
                bool bad = !Peds::IsValid(ped);
                if (bad)
                {
                    pedFixedOffsetX.erase(ref);
                    pedFixedSeatRot.erase(ref);
                }
                return bad;
            }),
        pedsInside.end()
    );
}


void Trunk::ApplySeatHeadings()
{
    // O turret sobrescreve heading todo frame — re-aplica via position do 0464
    // e SET_CHAR_HEADING como reforco. Nao remove/re-put todo frame (custa FPS).
    if (!CAR_DEFINED(vehicleRef)) return;
    auto vehicle = Vehicles::GetVehicle(vehicleRef);
    if (!vehicle) return;

    int modelId = vehicle->GetModelId();
    float baseRot = 0.0f;
    bool invert = false;
    CVector seatPosition = CVector(0.30f, -2.60f, 0.90f);
    if (vehicle->policeVehicleData)
    {
        baseRot = vehicle->policeVehicleData->trunkSeatRotation;
        invert = vehicle->policeVehicleData->trunkInvert;
        seatPosition = vehicle->policeVehicleData->trunkSeatPosition;
    }
    else if (PoliceVehicles::HasTrunkConfig(modelId))
    {
        baseRot = PoliceVehicles::trunkByModelId[modelId].trunkSeatRotation;
        invert = PoliceVehicles::trunkByModelId[modelId].trunkInvert;
        seatPosition = PoliceVehicles::trunkByModelId[modelId].trunkSeatPosition;
    }

    float carH = GET_CAR_Z_ANGLE(vehicleRef);

    for (size_t i = 0; i < pedsInside.size(); ++i)
    {
        int pedRef = pedsInside[i];
        if (!ACTOR_DEFINED(pedRef)) continue;

        // Usa rotacao FIXA gravada no Add (nao recalcula por indice)
        float seatRot = baseRot;
        auto itR = pedFixedSeatRot.find(pedRef);
        if (itR != pedFixedSeatRot.end())
            seatRot = itR->second;
        else if (invert && ((int)i % 2 == 1))
            seatRot += 180.0f;
        seatRot = Trunk_SnapRot30(seatRot);

        float finalH = Trunk_NormAng(carH + seatRot + Trunk_AnimHeadingBias(GetAnimName(), vehicleRef));
        SET_CHAR_HEADING(pedRef, finalH);
    }
}


void Trunk::EndTrunkEdit(int vehicleRef)
{
    g_trunkEditingVehicleRef = -1;
    auto vehicle = Vehicles::GetVehicle(vehicleRef);
    if (!vehicle) return;
    if (vehicle->trunkCheckpoint)
    {
        Checkpoints::DestroyCheckpoint(vehicle->trunkCheckpoint);
        vehicle->trunkCheckpoint = nullptr;
    }
    if (vehicle->trunk)
    {
        auto peds = vehicle->trunk->GetPedsInTrunk();
        vehicle->trunk->RemoveAllPeds();
        for (auto pedRef : peds)
        {
            auto ped = Peds::GetPed(pedRef);
            if (ped) ped->QueueDestroy();
        }
    }
}

void Trunk::OpenCustomizeMenu(int vehicleRef)
{
    if (!menuSZK) return;

    // Se ja estava editando outro veiculo, limpa marcacao/preview anterior
    if (g_trunkEditingVehicleRef != -1 && g_trunkEditingVehicleRef != vehicleRef)
    {
        auto prev = Vehicles::GetVehicle(g_trunkEditingVehicleRef);
        if (prev)
        {
            if (prev->trunkCheckpoint)
            {
                Checkpoints::DestroyCheckpoint(prev->trunkCheckpoint);
                prev->trunkCheckpoint = nullptr;
            }
            if (prev->trunk)
            {
                auto peds = prev->trunk->GetPedsInTrunk();
                prev->trunk->RemoveAllPeds();
                for (auto pedRef : peds)
                {
                    if (auto ped = Peds::GetPed(pedRef))
                        ped->QueueDestroy();
                }
            }
        }
        g_trunkEditingVehicleRef = -1;
    }

    auto vehicle = Vehicles::GetVehicle(vehicleRef);
    if (!vehicle) return;

    int modelId = vehicle->GetModelId();
    if (!PoliceVehicles::HasTrunkConfig(modelId))
        return; // so customiza se existir ini em trunks/

    auto data = vehicle->policeVehicleData;
    if (data == nullptr)
    {
        data = &PoliceVehicles::trunkByModelId[modelId];
        vehicle->policeVehicleData = data;
        vehicle->trunkOffset = data->trunkOffset;
    }

    // Como se estivesse carregando alguem: Vehicle::Update mostra o circulo vermelho
    vehicle->trunkOffset = data->trunkOffset;
    g_trunkEditingVehicleRef = vehicleRef;

    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_customize_trunk"), "");
    if (!window)
    {
        g_trunkEditingVehicleRef = -1;
        return;
    }

    // IWindow (MenuSZK V2) nao expoe callback de fechamento — limpeza so no botao Fechar abaixo
    // (e se criar nova edicao, zera a anterior no inicio desta funcao)

    {
        auto item = window->AddFloatOptions(GetTranslatedText("t_seat_x"), &data->trunkSeatPosition.x, -100000.0f, 100000.0f, 0.05f);
        if (!item) return;
        if (item) item->onValueChange->Add([vehicle]() {
            if (vehicle && vehicle->trunk)
                vehicle->trunk->UpdatePreviewPeds();
        });
    }
    {
        auto item = window->AddFloatOptions(GetTranslatedText("t_seat_y"), &data->trunkSeatPosition.y, -100000.0f, 100000.0f, 0.05f);
        if (item) 
        if (item) item->onValueChange->Add([vehicle]() {
            if (vehicle && vehicle->trunk)
                vehicle->trunk->UpdatePreviewPeds();
        });
    }
    {
        auto item = window->AddFloatOptions(GetTranslatedText("t_seat_z"), &data->trunkSeatPosition.z, -100000.0f, 100000.0f, 0.05f);
        if (item) 
        if (item) item->onValueChange->Add([vehicle]() {
            if (vehicle && vehicle->trunk)
                vehicle->trunk->UpdatePreviewPeds();
        });
    }

    // Marcacao vermelha (mesmo offset usado ao carregar alguem)
    {
        auto item = window->AddFloatOptions(GetTranslatedText("t_marker_x"), &data->trunkOffset.x, -100000.0f, 100000.0f, 0.2f);
        if (item) 
        if (item) item->onValueChange->Add([vehicle, data]() {
            if (vehicle && data)
                vehicle->trunkOffset = data->trunkOffset;
        });
    }
    {
        auto item = window->AddFloatOptions(GetTranslatedText("t_marker_y"), &data->trunkOffset.y, -100000.0f, 100000.0f, 0.2f);
        if (item) 
        if (item) item->onValueChange->Add([vehicle, data]() {
            if (vehicle && data)
                vehicle->trunkOffset = data->trunkOffset;
        });
    }
    {
        auto item = window->AddFloatOptions(GetTranslatedText("t_marker_z"), &data->trunkOffset.z, -100000.0f, 100000.0f, 0.2f);
        if (item) 
        if (item) item->onValueChange->Add([vehicle, data]() {
            if (vehicle && data)
                vehicle->trunkOffset = data->trunkOffset;
        });
    }

    // Rotacao: passo de 30 graus (0, 30, 60, ... 330). Turret usa o cardenal mais proximo.
    {
        auto opt = window->AddOptions(GetTranslatedText("t_trunk_rotation"));
        for (int d = 0; d < 360; d += 30)
            opt->AddOption(d, std::to_string(d));
        int cur = (int)Trunk_SnapRot30(data->trunkSeatRotation);
        int idx = cur / 30;
        if (idx < 0) idx = 0;
        if (idx > 11) idx = 11;
        opt->SetOptionIndex(idx);
        opt->onValueChange->Add([opt, data, vehicle]() {
            if (!data) return;
            int v = opt->GetCurrentOptionValue(); // 0, 30, 60, ... 330
            if (v < 0) v = 0;
            if (v >= 360) v = 0;
            data->trunkSeatRotation = Trunk_SnapRot30((float)v);
            if (vehicle && vehicle->trunk) {
                vehicle->trunk->UpdatePreviewPeds();
                vehicle->trunk->ApplySeatHeadings();
            }
        });
    }
    // Animacao do ocupante NESTA viatura (padrao = algemado na viatura)
    {
        static const std::vector<std::string> kAnims = { "algemadovtr", "paciente1" };
        std::vector<std::string> anims = kAnims;
        if (data->trunkAnim.empty()) data->trunkAnim = "algemadovtr";
        if (std::find(anims.begin(), anims.end(), data->trunkAnim) == anims.end())
            anims.push_back(data->trunkAnim); // anim customizada vinda do ini

        auto opt = window->AddOptions(GetTranslatedText("t_trunk_animation"));
        int curIdx = 0;
        for (int i = 0; i < (int)anims.size(); ++i)
        {
            opt->AddOption(i, i == 0 ? GetTranslatedText("t_trunk_anim_default") : anims[i]);
            if (anims[i] == data->trunkAnim) curIdx = i;
        }
        opt->SetOptionIndex(curIdx);
        opt->onValueChange->Add([opt, data, vehicle, anims]() {
            if (!data) return;
            int i = opt->GetCurrentOptionValue();
            if (i < 0 || i >= (int)anims.size()) i = 0;
            data->trunkAnim = anims[i];
            if (vehicle && vehicle->trunk)
            {
                // Aplica a nova animacao nos ocupantes de preview na hora
                vehicle->trunk->RefreshSeats();
            }
        });
    }
    // Apenas um ocupante: so a posicao principal (1 vaga)
    {
        auto opt = window->AddOptions(GetTranslatedText("t_trunk_one_occupant"));
        opt->AddOption(0, "OFF");
        opt->AddOption(1, "ON");
        opt->SetOptionIndex(data->trunkSingleOccupant ? 1 : 0);
        opt->onValueChange->Add([opt, data, vehicle, vehicleRef]() {
            if (!data) return;
            data->trunkSingleOccupant = (opt->GetCurrentOptionValue() != 0);
            if (data->trunkSingleOccupant)
                data->trunkInvert = false;
            // Refaz o preview: 1 ped na posicao principal (ON) ou 2 (OFF)
            if (vehicle && vehicle->trunk)
                vehicle->trunk->CreatePreviewPeds();
        });
    }
    // Inverter: 2o individuo olha lado oposto (sem efeito em "apenas um ocupante")
    {
        auto opt = window->AddOptions(GetTranslatedText("t_trunk_flip"));
        opt->AddOption(0, "OFF");
        opt->AddOption(1, "ON");
        opt->SetOptionIndex(data->trunkInvert ? 1 : 0);
        opt->onValueChange->Add([opt, data, vehicle]() {
            if (!data) return;
            data->trunkInvert = (opt->GetCurrentOptionValue() != 0);
            if (vehicle && vehicle->trunk) {
                vehicle->trunk->UpdatePreviewPeds();
                vehicle->trunk->ApplySeatHeadings();
            }
        });
    }

    {
        window->AddButton("~r~" + GetTranslatedText("close"), [window, data, vehicleRef]() {
            if (window) window->Close();
            auto vehicle = Vehicles::GetVehicle(vehicleRef);
            if (vehicle && data)
            {
                PoliceVehicles::SaveTrunkConfig(vehicle->GetModelId(), *data);
                vehicle->trunkOffset = data->trunkOffset;
            }
            // limpa circulo vermelho + peds de preview
            Trunk::EndTrunkEdit(vehicleRef);
        });
    }
}
