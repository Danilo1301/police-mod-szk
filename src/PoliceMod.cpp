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

#ifdef AML64
void Credits64_Show();
void Credits64_OnMenuFrame();
#endif

void PoliceMod::OnModLoad()
{
    fileLog->Log("PoliceMod::OnModLoad: registrando eventos");
    menuSZK->onPedAdded->Add(
        [](int ref)
        {
            auto ptr = menuSZK->GetCPedFromRef(ref);
            Peds::AddPed(ref, ptr);
        });

    menuSZK->onPedRemoved->Add(
        [](int ref)
        {
            fileLog->Log("onPedRemoved()");

            Peds::RemovePed(ref);
        });

    menuSZK->onVehicleAdded->Add(
        [](int ref)
        {
            auto ptr = menuSZK->GetCVehicleFromRef(ref);
            Vehicles::AddVehicle(ref, ptr);
        });

    menuSZK->onVehicleRemoved->Add(
        [](int ref)
        {
            fileLog->Log("onVehicleRemoved()");

            g_onVehicleDestroy->Emit(ref);
            GasolineSystem::OnVehicleRemoved(ref);
            MotorSystem::OnVehicleRemoved(ref);

            Vehicles::RemoveVehicle(ref);
        });

    menuSZK->onGameUpdate->Add([this]() { OnGameUpdate(); });

    menuSZK->onGamePlayerReady->Add([this]() { OnPlayerReady(); });

#ifdef AML64
    // Creditos tambem na tela inicial: o loop do menu roda antes do jogo comecar
    menuSZK->onBeforeMenuUpdate->Add([]() { Credits64_OnMenuFrame(); });
#endif

#ifdef AML32
    fileLog->Log("We are 32");
#else
    fileLog->Log("We are 64");
#endif

    fileLog->Log("PoliceMod::OnModLoad: carregando texturas");

    // Loga antes e depois de cada textura: se o jogo crashar, a ultima linha do log mostra qual foi.
    // PNG que nao existe nao e carregado (LoadTexture de arquivo inexistente crasha).
    auto loadTexture = [](const std::string& path) -> void*
    {
        if (!file_exists(path))
        {
            fileLog->Error("textura NAO encontrada: " + path);
            return nullptr;
        }
        fileLog->Log("carregando textura: " + path);
        void* texture = menuSZK->LoadTexture(path);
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
                if (criminal && SHOW_BLIP_3D_CRIMINAL == 0) continue;
                if (emergency && SHOW_BLIP_3D_EMERGENCY == 0) continue;
                // cores neutras: mostra se qualquer categoria 3d ligada
                if (!criminal && !emergency && SHOW_BLIP_3D_CRIMINAL == 0 && SHOW_BLIP_3D_EMERGENCY == 0) continue;

                auto position = ped->GetPosition();
                position.z += 1.8f;

                menuSZK->DrawTextureOnWorld(textureBlip, position, ped->flags.blipColor, CVector2D(100, 100));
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

                menuSZK->DrawTextureOnWorld(textureBlip, position, vehicle->GetBlipColor(), CVector2D(100, 100));
            }

            PoliceBases::OnDraw();
            GasolineSystem::OnDraw();
            Hospital::OnDraw();
        });

    menuSZK->onBeforeMenuUpdate->Add([]() { UpdateWorldWidgets(); });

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

                menuSZK->DrawTextureOnRadar(textureCircle, position, ped->flags.blipColor, ApplyBlipSize(14.0f));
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

                menuSZK->DrawTextureOnRadar(textureCircle, position, vehicle->GetBlipColor(), ApplyBlipSize(20.0f));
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
                menuSZK->DrawTextureOnRadar(textureBigCircle, g_kidnapRegionPos, color, ApplyBlipSize(150.0f));
            }
        });
}

#ifdef AML64
// ---------------------------------------------------------------------------
// Creditos do mod (somente 64 bits): texto fixo no lado esquerdo, no meio da tela.
// Na tela de login do jogo (antes de entrar) ficam FIXOS, sem sumir. Ao entrar no
// jogo valem CREDITS_TIME_MS (10 s) e depois somem.
// Titulos em amarelo, nomes em vermelho. Para ajustar, mude so as constantes abaixo.
// ---------------------------------------------------------------------------
namespace
{
const float CREDITS_X = 20.0f;        // distancia da borda esquerda
const float CREDITS_LINE_H = 34.0f;   // altura de cada linha
const float CREDITS_FONT_SIZE = 1.6f; // tamanho da letra
const int CREDITS_TIME_MS = 10000;    // tempo na tela (milissegundos)

const CRGBA CREDITS_COLOR_TITLE = CRGBA(255, 255, 0, 255); // amarelo
const CRGBA CREDITS_COLOR_NAME = CRGBA(255, 0, 0, 255);    // vermelho

std::vector<IContainer*> g_creditsLines;
int g_creditsElapsed = 0;
bool g_creditsHidden = true;
bool g_creditsTitleShown = false;
bool g_creditsInGame = false; // so conta os 10 s depois que o jogo comecou

struct CreditsLine
{
    const char* text;
    bool isName;
};

void Credits64_Create()
{
    if (!g_creditsLines.empty()) return;

    const CreditsLine lines[] = { { "PoliceModSZK 64 bits", false },
        { "Author:", false },
        { "DaniloSZK", true },
        { "Editores:", false },
        { "CapTwilight007", true },
        { "SAPMMODS", true },
        { "CORINGAHACKERTVOFICIAL", true },
        { "mglmagalhaesyt", true } };
    const int count = (int)(sizeof(lines) / sizeof(lines[0]));

    auto root = menuSZK->GetRootContainer();
    if (!root) return;

    for (int i = 0; i < count; i++)
    {
        auto c = menuSZK->CreateContainer(std::string("creditsLine") + std::to_string(i));
        c->horizontalAlign = HorizontalAlign::Left;
        c->verticalAlign = VerticalAlign::Middle;
        c->size = CVector2D(600, CREDITS_LINE_H);
        // centraliza o bloco inteiro na altura do meio da tela
        c->localOffset = CVector2D(CREDITS_X, (i - (count - 1) / 2.0f) * CREDITS_LINE_H);
        c->clickThroughMode = ClickThroughMode::ClickThroughThisAndChildren;
        c->drawBackground = false;

        c->text = lines[i].text;
        c->textHorizontalAlign = HorizontalAlign::Left;
        c->textVerticalAlign = VerticalAlign::Middle;
        c->textFont.fontSize = CREDITS_FONT_SIZE;
        c->textFont.align = eFontAlignment::ALIGN_LEFT;
        c->textFont.style = eFontStyle::FONT_SUBTITLES; // letra normal (legendas do jogo)
        c->textFont.color = lines[i].isName ? CREDITS_COLOR_NAME : CREDITS_COLOR_TITLE;

        root->AddChild(c);
        g_creditsLines.push_back(c);
    }
}
} // namespace

// Chamado ao entrar no jogo: (re)comeca a contar CREDITS_TIME_MS
void Credits64_Show()
{
    Credits64_Create();
    if (g_creditsLines.empty()) return;

    g_creditsInGame = true;
    g_creditsElapsed = 0;
    g_creditsHidden = false;
    for (auto c : g_creditsLines) c->isVisible = true;
}

// roda todo frame do menu (inclusive na tela inicial)
void Credits64_OnMenuFrame()
{
    // Tela de login: mostra fixo, sem tempo
    if (!g_creditsTitleShown && !g_creditsInGame)
    {
        Credits64_Create();
        if (g_creditsLines.empty()) return;
        g_creditsTitleShown = true;
        g_creditsHidden = false;
        for (auto c : g_creditsLines) c->isVisible = true;
    }

    // Antes de o jogo comecar nao conta tempo
    if (!g_creditsInGame || g_creditsHidden || g_creditsLines.empty()) return;

    g_creditsElapsed += (int)menuSZK->deltaTime;
    if (g_creditsElapsed >= CREDITS_TIME_MS)
    {
        for (auto c : g_creditsLines) c->isVisible = false;
        g_creditsHidden = true;
    }
}
#endif

void PoliceMod::OnGameUpdate()
{
    fileLog->debugEnabled = menuSZK->debug->enabled;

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

    if (menuSZK->debug->enabled)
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
    DualPatrol::Update(menuSZK->deltaTime);

    DeepLog("Update systems [4]");

    AIController::Update();
    Escort::Update();

    DeepLog("Update systems [5]");

    PoliceBases::Update();
    Hospital::Update();
    GasolineSystem::Update((float)menuSZK->deltaTime);
    SeatbeltSystem::Update((float)menuSZK->deltaTime);
    ExtraFunc1System::Update((float)menuSZK->deltaTime);
    PanelBackgroundSystem::Update((float)menuSZK->deltaTime);
    LightsLockDoorSystem::Update((float)menuSZK->deltaTime);
    MotorSystem::Update((float)menuSZK->deltaTime);
    Checkpoints::Update();

    DeepLog("Update systems [6]");

    Callouts::Update();
    NearbyStolenSystem::Update();
    RandomEventsSystem::Update();
    TrafficControl::Update();
    Partners::Update();
    GpsAutoRoute::Update(menuSZK ? menuSZK->deltaTime : 50);
    PartnersWidgetSystem::Update(menuSZK ? menuSZK->deltaTime : 50);
    BoardComputer::Update(menuSZK ? (float)menuSZK->deltaTime : 50.0f);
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

    CleoFunctions::Update(menuSZK->deltaTime);

    DeepLog("Finished updating cleo functions");
}

void PoliceMod::OnFirstUpdate()
{
    menuDebug->AddLine("mod polica: first update");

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
#ifdef AML64
    Credits64_Show();
#endif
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
            widget->Close();

            g_onService = true; // liga servico (ocorrencias) - sessao apenas
            TestWindow::TestEquip();

            // Atraso de 1 tick: evita crash se clicar no radio imediatamente apos o colete
            WAIT(0, [this]() { CreateWidgets(); });
        });
}

static IWidget* s_widgetPullover = nullptr;
static IWidget* s_widgetRadio = nullptr;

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
        s_widgetPullover->Close();
        s_widgetPullover = nullptr;
    }
    if (s_widgetRadio)
    {
        s_widgetRadio->Close();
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
