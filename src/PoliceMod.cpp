#include "PoliceMod.h"

#include "Logger.h"
#include "Pullover.h"
#include "RadioWindow.h"
#include "Peds.h"
#include "Vehicles.h"
#include "CleoFunctions.h"
#include "Criminals.h"
#include "TestWindow.h"
#include "BottomMessage.h"
#include "DispatchPanel.h"
#include "FriskPanel.h"
#include "TopMessage.h"
#include "WorldWidgets.h"
#include "Chase.h"
#include "AIController.h"
#include "Escort.h"
#include "PoliceBases.h"
#include "Hospital.h"
#include "ATMSystem.h"
#include "Callouts.h"
#include "TrafficControl.h"
#include "Partners.h"
#include "GpsAutoRoute.h"
#include "PartnersWidgetSystem.h"
#include "BoardComputer.h"
#include "BackupUnits.h"
#include "DualPatrol.h"
#include "NearbyStolenSystem.h"
#include "RandomEventsSystem.h"
#include "CalloutVehicles.h"
#include "AudioCollection.h"
#include "AudioSequence.h"
#include "RadioSounds.h"
#include "InventoryItemManager.h"
#include "Names.h"
#include "GasolineSystem.h"
#include "SeatbeltSystem.h"
#include "ExtraFunc1System.h"
#include "LightsLockDoorSystem.h"
#include "MotorSystem.h"
#include "PanelBackgroundSystem.h"
#include "PoliceVehicles.h"
#include "Biqueiras.h"
#include "TicketWindow.h"
#include "Conversas.h"
#include "Bafometro.h"
#include <cstddef>

bool hasFirstUpdated = false;
bool g_partnersWaiting = false;

PoliceMod::PoliceMod()
{
}

void PoliceMod::OnModPreLoad()
{
}

void PoliceMod::OnModLoad()
{
    fileLog->Log("PoliceMod::OnModLoad: registrando eventos");
    // g_deltaTime: registrados primeiro, para os demais ouvintes ja lerem o valor do frame
    menuSZK->onMenuProcess->Add([](unsigned int dt) { g_deltaTime = (int)dt; });
    menuSZK->onScriptProcess->Add([](unsigned int dt) { g_deltaTime = (int)dt; });

    menuSZK->onPedAdded->Add([](mszk::GameEntity e) { Peds::AddPed(e.ref, e.ptr); });

    menuSZK->onPedRemoved->Add(
        [](mszk::GameEntity e)
        {
            fileLog->Log("onPedRemoved()");

            Peds::RemovePed(e.ref);
        });

    menuSZK->onVehicleAdded->Add([](mszk::GameEntity e) { Vehicles::AddVehicle(e.ref, e.ptr); });

    menuSZK->onVehicleRemoved->Add(
        [](mszk::GameEntity e)
        {
            fileLog->Log("onVehicleRemoved()");

            g_onVehicleDestroy.Emit(e.ref);
            GasolineSystem::OnVehicleRemoved(e.ref);
            MotorSystem::OnVehicleRemoved(e.ref);

            Vehicles::RemoveVehicle(e.ref);
        });

    menuSZK->onScriptProcess->Add([this](unsigned int) { OnGameUpdate(); });

    menuSZK->onPlayerReady->Add([this]() { OnPlayerReady(); });

    fileLog->Log("PoliceMod::OnModLoad: carregando texturas");

    // Loga antes e depois de cada textura: se o jogo crashar, a ultima linha do log mostra qual foi.
    // PNG que nao existe nao e carregado (LoadTexture de arquivo inexistente crasha).
    auto loadTexture = [](const std::string& path) -> mszk::ITexture*
    {
        if (!file_exists(path))
        {
            fileLog->Error("textura NAO encontrada: " + path);
            return nullptr;
        }
        fileLog->Log("carregando textura: " + path);
        mszk::ITexture* texture = ui::LoadTexture(path);
        fileLog->Log(std::string(texture ? "textura ok: " : "LoadTexture retornou null: ") + path);
        return texture;
    };

    if (menuSZK == nullptr)
    {
        fileLog->Error("menuSZK is null!");
        return;
    }

    textureBlip = loadTexture(modData->GetFileFromMenuSZK("assets/blip.png"));
    textureCircle = loadTexture(modData->GetFileFromMenuSZK("assets/map/circle.png"));
    textureBigCircle = loadTexture(modData->GetFileFromAssets("map/big_circle.png"));
    texturePoliceDP = loadTexture(modData->GetFileFromAssets("map/police_dep.png"));
    textureHospitalDP = loadTexture(modData->GetFileFromAssets("map/hospital_dep.png"));

    fileLog->Log("PoliceMod::OnModLoad: texturas ok ");

    fileLog->Log("PoliceMod::OnModLoad: GasolineSystem::Initialize");
    GasolineSystem::Initialize();
    fileLog->Log("PoliceMod::OnModLoad: SeatbeltSystem::Initialize");
    SeatbeltSystem::Initialize();
    fileLog->Log("PoliceMod::OnModLoad: PartnersWidgetSystem::Initialize");
    PartnersWidgetSystem::Initialize();
    fileLog->Log("PoliceMod::OnModLoad: BoardComputer::Initialize");
    BoardComputer::Initialize();
    fileLog->Log("PoliceMod::OnModLoad: ExtraFunc1System::Initialize");
    ExtraFunc1System::Initialize();
    fileLog->Log("PoliceMod::OnModLoad: PanelBackgroundSystem::Initialize");
    PanelBackgroundSystem::Initialize();
    fileLog->Log("PoliceMod::OnModLoad: LightsLockDoorSystem::Initialize");
    LightsLockDoorSystem::Initialize();
    fileLog->Log("PoliceMod::OnModLoad: MotorSystem::Initialize");
    MotorSystem::Initialize();

    fileLog->Log("PoliceMod::OnModLoad: registrando eventos de desenho");
    menuSZK->onDrawBeforeMenu->Add(
        [](unsigned int)
        {
            auto peds = Peds::GetPedsMap();
            for (auto pair : peds)
            {
                auto ped = pair.second;

                if (!Peds::IsValid(ped)) continue;

                if (ped->flags.showBlip == false) continue;
                if (ped->IsInAnyCar()) continue;

                CRGBA bc = ped->flags.blipColor;
                bool criminal = (bc.r >= 200 && bc.g <= 80 && bc.b <= 80);
                bool emergency = (!criminal) && ((bc.b >= 120 && bc.r <= 100) || (bc.r >= 200 && bc.g >= 180 && bc.b <= 80));
                if (criminal && SHOW_BLIP_3D_CRIMINAL == 0) continue;
                if (emergency && SHOW_BLIP_3D_EMERGENCY == 0) continue;
                // cores neutras: mostra se qualquer categoria 3d ligada
                if (!criminal && !emergency && SHOW_BLIP_3D_CRIMINAL == 0 && SHOW_BLIP_3D_EMERGENCY == 0) continue;

                auto position = ped->GetPosition();
                position.z += 1.8f;

                ui::DrawTextureOnWorld(textureBlip, position, ped->flags.blipColor, CVector2D(100, 100));
            }

            auto vehicles = Vehicles::GetVehiclesMap();
            for (auto pair : vehicles)
            {
                auto vehicle = pair.second;

                if (!Vehicles::IsValid(vehicle)) continue;

                if (vehicle->flags.showBlip == false) continue;

                CRGBA bc = vehicle->GetBlipColor();
                bool criminal = (bc.r >= 200 && bc.g <= 80 && bc.b <= 80);
                bool emergency = (vehicle->policeVehicleData != nullptr) ||
                    (!criminal && ((bc.b >= 120 && bc.r <= 100) || (bc.r >= 200 && bc.g >= 180 && bc.b <= 80)));
                if (criminal && SHOW_BLIP_3D_CRIMINAL == 0) continue;
                if (emergency && SHOW_BLIP_3D_EMERGENCY == 0) continue;
                if (!criminal && !emergency && SHOW_BLIP_3D_CRIMINAL == 0 && SHOW_BLIP_3D_EMERGENCY == 0) continue;

                auto position = vehicle->GetPosition();
                position.z += 2.2f;

                ui::DrawTextureOnWorld(textureBlip, position, vehicle->GetBlipColor(), CVector2D(100, 100));
            }

            PoliceBases::OnDraw();
            GasolineSystem::OnDraw();
            Hospital::OnDraw();
        });

    menuSZK->onMenuProcess->Add([](unsigned int) { UpdateWorldWidgets(); });

    menuSZK->onPostDrawRadar->Add(
        []()
        {
            auto peds = Peds::GetPedsMap();
            for (auto pair : peds)
            {
                auto ped = pair.second;

                if (!Peds::IsValid(ped)) continue;

                if (ped->flags.showBlip == false) continue;
                if (ped->IsInAnyCar()) continue;

                CRGBA bc = ped->flags.blipColor;
                bool criminal = (bc.r >= 200 && bc.g <= 80 && bc.b <= 80);
                bool emergency = (!criminal) && ((bc.b >= 120 && bc.r <= 100) || (bc.r >= 200 && bc.g >= 180 && bc.b <= 80));
                if (criminal && SHOW_BLIP_RADAR_CRIMINAL == 0) continue;
                if (emergency && SHOW_BLIP_RADAR_EMERGENCY == 0) continue;
                if (!criminal && !emergency && SHOW_BLIP_RADAR_CRIMINAL == 0 && SHOW_BLIP_RADAR_EMERGENCY == 0) continue;

                auto position = ped->GetPosition();

                ui::DrawTextureOnRadar(textureCircle, position, ped->flags.blipColor, ApplyBlipSize(14.0f));
            }

            auto vehicles = Vehicles::GetVehiclesMap();
            for (auto pair : vehicles)
            {
                auto vehicle = pair.second;

                if (!Vehicles::IsValid(vehicle)) continue;

                if (vehicle->flags.showBlip == false) continue;

                CRGBA bc = vehicle->GetBlipColor();
                bool criminal = (bc.r >= 200 && bc.g <= 80 && bc.b <= 80);
                bool emergency = (vehicle->policeVehicleData != nullptr) ||
                    (!criminal && ((bc.b >= 120 && bc.r <= 100) || (bc.r >= 200 && bc.g >= 180 && bc.b <= 80)));
                if (criminal && SHOW_BLIP_RADAR_CRIMINAL == 0) continue;
                if (emergency && SHOW_BLIP_RADAR_EMERGENCY == 0) continue;
                if (!criminal && !emergency && SHOW_BLIP_RADAR_CRIMINAL == 0 && SHOW_BLIP_RADAR_EMERGENCY == 0) continue;

                auto position = vehicle->GetPosition();

                ui::DrawTextureOnRadar(textureCircle, position, vehicle->GetBlipColor(), ApplyBlipSize(20.0f));
            }

            PoliceBases::OnPostDrawRadar();
            Hospital::OnPostDrawRadar();
            GasolineSystem::OnPostDrawRadar();
            BackupUnits::OnPostDrawRadar();

            // Sequestro: mesmo blip grande do QTH (textureBigCircle, size 150), vermelho, posicao FIXA
            if (g_kidnapRegionActive && textureBigCircle != nullptr)
            {
                auto color = COLOR_CRIMINAL;
                color.a = 100;
                ui::DrawTextureOnRadar(textureBigCircle, g_kidnapRegionPos, color, ApplyBlipSize(150.0f));
            }
        });
}

void PoliceMod::OnGameUpdate()
{
    fileLog->debugEnabled = g_debugEnabled;

    // check

    BackupUnits::CheckIfVehiclesAreValid();
    Criminals::CheckIfCriminalsAreValid();

    //

    auto ppos = GetPlayerPosition();
    // (antes: new CVector a cada frame = vazamento de memoria + alocacao por frame)
    if (!g_playerPosition)
        g_playerPosition = new CVector(ppos);
    else
        *g_playerPosition = ppos;

    //

    auto vehicleUsing = GetVehiclePedIsUsing(GetPlayerActor());
    if (vehicleUsing > 0) g_lastPlayerVehicle = vehicleUsing;

    if (!CAR_DEFINED(g_lastPlayerVehicle)) g_lastPlayerVehicle = -1;

    //

    if (!hasFirstUpdated)
    {
        hasFirstUpdated = true;
        OnFirstUpdate();
    }

    if (g_debugEnabled)
    {
        if (PLAYER_DEFINED(0))
        {
            auto playerActor = GetPlayerActor();

            if (ACTOR_HEALTH(playerActor) < 20) { SET_ACTOR_HEALTH(playerActor, 100); }
        }
    }

    DeepLog("Update systems [1]");

    Peds::Update();
    Vehicles::Update();
    Pullover::Update();
    Criminals::Update();

    DeepLog("Update systems [2]");

    BottomMessage::Update();
    DispatchPanel::Update();
    FriskPanel::Update();
    TopMessage::Update();

    DeepLog("Update systems [3]");

    Chase::Update();
    BackupUnits::Update();
    DualPatrol::Update(g_deltaTime);

    DeepLog("Update systems [4]");

    AIController::Update();
    Escort::Update();

    DeepLog("Update systems [5]");

    PoliceBases::Update();
    Hospital::Update();
    GasolineSystem::Update((float)g_deltaTime);
    SeatbeltSystem::Update((float)g_deltaTime);
    ExtraFunc1System::Update((float)g_deltaTime);
    PanelBackgroundSystem::Update((float)g_deltaTime);
    LightsLockDoorSystem::Update((float)g_deltaTime);
    MotorSystem::Update((float)g_deltaTime);
    Checkpoints::Update();

    DeepLog("Update systems [6]");

    Callouts::Update();
    NearbyStolenSystem::Update();
    RandomEventsSystem::Update();
    TrafficControl::Update();
    Partners::Update();
    GpsAutoRoute::Update(menuSZK ? g_deltaTime : 50);
    PartnersWidgetSystem::Update(menuSZK ? g_deltaTime : 50);
    BoardComputer::Update(menuSZK ? (float)g_deltaTime : 50.0f);
    AudioSequence::ProcessAudios();
    RadioSounds::Update();

    for (auto pedRef : g_pedsToDestroy)
    {
        if (!ACTOR_DEFINED(pedRef)) continue;

        DESTROY_ACTOR(pedRef);
        Peds::RemovePed(pedRef);
    }
    g_pedsToDestroy.clear();

    for (auto carRef : g_vehiclesToDestroy)
    {
        if (!CAR_DEFINED(carRef)) continue;

        DESTROY_CAR(carRef);
        Vehicles::RemoveVehicle(carRef);
    }
    g_vehiclesToDestroy.clear();

    DeepLog("Finished updating systems");

    CleoFunctions::Update(g_deltaTime);

    DeepLog("Finished updating cleo functions");
}

void PoliceMod::OnFirstUpdate()
{
    menuSZK->AddLogMessage("mod polica: first update");

    LOAD_ANIMATION("GANGS");
    LOAD_ANIMATION("POLICE");
    LOAD_ANIMATION("MEDIC");
    LOAD_ANIMATION("CRACK");

    InventoryItemManager::Initialize();
    PoliceVehicles::Initialize();
    PoliceBases::Initialize();
    Hospital::Initialize();

    Biqueiras::Initialize();
    RadioSounds::Initialize();
    AudioCollection::Initialize();
    BottomMessage::Initialize();
    DispatchPanel::Initialize();
    FriskPanel::Initialize();
    TopMessage::Initialize();

    RadioWindow::Initialize();
    BackupUnits::Initialize();
    DualPatrol::Initialize();
    Names::Initialize();
    TicketWindow::LoadFines();
    Conversas::Initialize();
    Bafometro::Initialize();

    Callouts::Initialize();
    NearbyStolenSystem::Initialize();
    RandomEventsSystem::Initialize();
    CalloutVehicles::Initialize();
    ATMSystem::Initialize();
}

void PoliceMod::OnPlayerReady()
{
    // O widget de abastecimento usa o frontend do MenuSZK. Criá-lo aqui,
    // em vez de OnModLoad(), evita SIGSEGV durante a inicialização.
    GasolineSystem::OnPlayerReady();
    SeatbeltSystem::OnPlayerReady();
    ExtraFunc1System::OnPlayerReady();
    PanelBackgroundSystem::OnPlayerReady();
    LightsLockDoorSystem::OnPlayerReady();
    MotorSystem::OnPlayerReady();
    BoardComputer::OnPlayerReady();

    auto widgetStartPosition = g_widgetsStartPosition;

    auto widget = menuSZK->CreateWidget(widgetStartPosition.x + 170 + 170,
        widgetStartPosition.y,
        150,
        modData->GetFileFromMenuSZK("assets/widget_background1.png"),
        modData->GetFile("assets/widgets/widget_vest.png"));

    widget->onClick->Add(
        [this, widget]()
        {
            widget->Destroy();

            g_onService = true; // liga servico (ocorrencias) - sessao apenas
            TestWindow::TestEquip();

            // Atraso de 1 tick: evita crash se clicar no radio imediatamente apos o colete
            WAIT(0, [this]() { CreateWidgets(); });
        });
}

static mszk::IWidget* s_widgetPullover = nullptr;
static mszk::IWidget* s_widgetRadio = nullptr;

void PoliceMod::CreateWidgets()
{
    // Se ja existem, so reposiciona
    if (s_widgetPullover || s_widgetRadio)
    {
        RecreateWidgets();
        return;
    }

    const std::string bg = modData->GetFileFromMenuSZK("assets/widget_background1.png");

    s_widgetPullover = menuSZK->CreateWidget(
        WIDGET_PULLOVER_X, WIDGET_PULLOVER_Y, WIDGET_PULLOVER_SIZE, bg, modData->GetFile("assets/widgets/widget_pullover.png"));
    if (s_widgetPullover)
    {
        s_widgetPullover->onClick->Add([]() { Pullover::OnClickWidget(); });
    }

    s_widgetRadio =
        menuSZK->CreateWidget(WIDGET_RADIO_X, WIDGET_RADIO_Y, WIDGET_RADIO_SIZE, bg, modData->GetFile("assets/widgets/widget_radio.png"));
    if (s_widgetRadio)
    {
        s_widgetRadio->onClick->Add([]() { RadioWindow::Toggle(); });
    }

    PartnersWidgetSystem::RecreateWidget();
}

void PoliceMod::RecreateWidgets()
{
    if (!menuSZK) return;
    const std::string bg = modData->GetFileFromMenuSZK("assets/widget_background1.png");

    if (s_widgetPullover)
    {
        s_widgetPullover->Destroy();
        s_widgetPullover = nullptr;
    }
    if (s_widgetRadio)
    {
        s_widgetRadio->Destroy();
        s_widgetRadio = nullptr;
    }

    s_widgetPullover = menuSZK->CreateWidget(
        WIDGET_PULLOVER_X, WIDGET_PULLOVER_Y, WIDGET_PULLOVER_SIZE, bg, modData->GetFile("assets/widgets/widget_pullover.png"));
    if (s_widgetPullover)
    {
        s_widgetPullover->onClick->Add([]() { Pullover::OnClickWidget(); });
    }

    s_widgetRadio =
        menuSZK->CreateWidget(WIDGET_RADIO_X, WIDGET_RADIO_Y, WIDGET_RADIO_SIZE, bg, modData->GetFile("assets/widgets/widget_radio.png"));
    if (s_widgetRadio)
    {
        s_widgetRadio->onClick->Add([]() { RadioWindow::Toggle(); });
    }

    PartnersWidgetSystem::RecreateWidget();
}

PoliceMod* policeMod = new PoliceMod();
