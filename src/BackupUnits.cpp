#include "BackupUnits.h"
#include "BoardComputer.h"   // V130: chat do computador de bordo responde aos pedidos de apoio

#include <cmath>
#include <algorithm>
#include "BottomMessage.h"
#include "CleoFunctions.h"
#include "ModelLoader.h"
#include "Vehicles.h"
#include "Peds.h"
#include "AIController.h"
#include "Criminals.h"
#include "AICop.h"
#include "AIMedic.h"
#include "ScriptTask.h"
#include "AIFireman.h"
#include "AIHelicopterCop.h"
#include "AudioCollection.h"
#include "RadioSounds.h"
#include "IniReaderWriter.hpp"
#include "DualPatrol.h"
#include "IMultiRemap.h"
extern IMultiRemap* multiRemap;

const float MAX_DISTANCE_TO_QTH = 300.0f;

bool g_hasInformedRadio = false;

CVector g_lastQTHPosition = CVector(0, 0, 0);
int g_spawnUnitTimer = 0;

std::vector<RoadName> g_roads;

// V223: fila de prioridade do QTH (unidades escolhidas no menu de testes saem primeiro)
static std::vector<PoliceVehicleData> g_qthPriorityQueue;

// V228: reforco imediato ao enviar QTH. ModelLoader so suporta UM LoadAll por vez (callback unico), entao as unidades
// saem em fila: uma, espera o modelo carregar, intervalo, proxima.
struct QthBurstItem { PoliceVehicleData unit; bool force; };
static std::vector<QthBurstItem> g_qthBurst;
static int g_qthBurstTimer = 0;
static int g_qthBurstBusyMs = 0;
static const int QTH_BURST_TOTAL = 3;          // quantidade de viaturas chamadas por QTH (as escolhidas no menu contam)
static const int QTH_BURST_MAX_ACTIVE = 5;     // limite de reforcos vivos (so p/ as sorteadas; escolhidas no menu ignoram)
static const int QTH_BURST_FIRST_DELAY_MS = 1500;
static const int QTH_BURST_INTERVAL_MS = 3500;

std::string BackupUnits::GetUnitKey(const PoliceVehicleData& unit)
{
    std::string path = unit.folderPath;
    while (!path.empty() && (path.back() == '/' || path.back() == '\\')) path.pop_back();
    auto pos = path.find_last_of("/\\");
    std::string key = (pos == std::string::npos) ? path : path.substr(pos + 1);
    if (key.empty()) key = unit.name;
    return key;
}

bool BackupUnits::IsQTHPriorityUnit(const PoliceVehicleData& unit)
{
    auto key = GetUnitKey(unit);
    for (auto& k : QTH_PRIORITY_UNITS)
        if (k == key) return true;
    return false;
}

void BackupUnits::SetQTHPriorityUnit(const PoliceVehicleData& unit, bool enabled)
{
    auto key = GetUnitKey(unit);
    auto it = std::find(QTH_PRIORITY_UNITS.begin(), QTH_PRIORITY_UNITS.end(), key);
    if (enabled)
    {
        if (it == QTH_PRIORITY_UNITS.end()) QTH_PRIORITY_UNITS.push_back(key);
    }
    else if (it != QTH_PRIORITY_UNITS.end())
    {
        QTH_PRIORITY_UNITS.erase(it);
    }
    modData->SaveSettings();
}

void BackupUnits::BuildQTHPriorityQueue()
{
    g_qthPriorityQueue.clear();
    if (QTH_PRIORITY_ENABLED != 1) return;

    // Ordem da selecao do jogador
    for (auto& key : QTH_PRIORITY_UNITS)
    {
        bool found = false;
        for (auto& u : PoliceVehicles::vehicles)
            if (GetUnitKey(u) == key) { g_qthPriorityQueue.push_back(u); found = true; break; }
        if (found) continue;
        for (auto& u : PoliceVehicles::helicopters)
            if (GetUnitKey(u) == key) { g_qthPriorityQueue.push_back(u); break; }
    }
}

std::vector<Vehicle*> BackupUnits::backupVehicles;

void BackupUnits::StartQTHBurst()
{
    g_qthBurst.clear();
    g_qthBurstTimer = QTH_BURST_FIRST_DELAY_MS;
    g_qthBurstBusyMs = 0;

    // 1) escolhidas no menu de testes (se "Prioridade no QTH" ligada) saem primeiro, na ordem da selecao
    BuildQTHPriorityQueue();
    for (auto& u : g_qthPriorityQueue)
    {
        if (u.vehicleModelId <= 0 || u.skinModelId <= 0) continue;
        if ((int)g_qthBurst.size() >= QTH_BURST_MAX_ACTIVE) break;
        g_qthBurst.push_back({ u, true });
    }
    g_qthPriorityQueue.clear();   // ja estao na fila do burst (nao saem 2x no reforco automatico)

    // 2) completa com viaturas aleatorias (por chance) ate QTH_BURST_TOTAL — vale com a prioridade ligada OU desligada
    int guard = 0;
    while ((int)g_qthBurst.size() < QTH_BURST_TOTAL && guard++ < 20 && !PoliceVehicles::vehicles.empty())
    {
        PoliceVehicleData* u = GetRandomUnitByChance(PoliceVehicles::vehicles);
        if (!u) u = &PoliceVehicles::vehicles[rand() % (int)PoliceVehicles::vehicles.size()];
        if (u->vehicleModelId <= 0 || u->skinModelId <= 0) continue;
        g_qthBurst.push_back({ *u, false });
    }

    fileLog->Log("BackupUnits: QTH burst com " + std::to_string(g_qthBurst.size()) + " unidade(s)");
}

void BackupUnits::UpdateQTHBurst()
{
    if (g_qthBurst.empty()) return;

    if (Criminals::GetCriminals()->size() == 0)
    {
        g_qthBurst.clear();
        return;
    }

    const int dt = menuSZK ? g_deltaTime : 50;
    g_qthBurstTimer -= dt;
    if (g_qthBurstTimer > 0) return;

    // espera o spawn anterior terminar (callback unico do ModelLoader); se travar por 10 s, desiste da fila
    if (ModelLoader::IsBusy())
    {
        g_qthBurstBusyMs += dt;
        if (g_qthBurstBusyMs > 10000)
        {
            fileLog->Error("BackupUnits: QTH burst cancelado (ModelLoader ocupado por mais de 10 s)");
            g_qthBurst.clear();
            g_qthBurstBusyMs = 0;
        }
        return;
    }
    g_qthBurstBusyMs = 0;

    QthBurstItem item = g_qthBurst.front();
    g_qthBurst.erase(g_qthBurst.begin());

    // sorteadas respeitam o limite de reforcos vivos; as escolhidas no menu sempre saem
    if (!item.force && (int)backupVehicles.size() >= QTH_BURST_MAX_ACTIVE)
    {
        g_qthBurst.erase(std::remove_if(g_qthBurst.begin(), g_qthBurst.end(),
                         [](const QthBurstItem& i) { return !i.force; }), g_qthBurst.end());
        return;
    }

    g_qthBurstTimer = QTH_BURST_INTERVAL_MS;
    SpawnBackupUnit(&item.unit);
}

void BackupUnits::Initialize()
{
    InitializeRoads();
}

void BackupUnits::InitializeRoads()
{
    std::string roadDataPath = modData->GetFileFromAssets("roads/roads.dat");

    std::ifstream file(roadDataPath);
    if (!file.is_open())
    {
        return;
    }

    std::string line;
    while (std::getline(file, line))
    {
        // Ignora linhas vazias ou comentários
        if (line.empty() || line[0] == '#')
            continue;

        std::istringstream ss(line);
        std::string audioFile;
        float x, y;

        // Faz o parsing: audioFile, posX, posY
        if (!(std::getline(ss, audioFile, ',') >> x))
        {
            // Se não conseguir ler corretamente, tenta com parsing mais robusto
            char comma;
            ss.clear();
            ss.str(line);
            if (!(std::getline(ss, audioFile, ',') && ss >> x >> comma >> y))
            {
                continue;
            }
        }
        else
        {
            // quando o primeiro getline dá certo, precisa ler os outros 2 valores
            char comma;
            ss >> comma >> y;
        }

        // Remove espaços em branco do nome do arquivo
        audioFile.erase(0, audioFile.find_first_not_of(" \t"));
        audioFile.erase(audioFile.find_last_not_of(" \t") + 1);

        // Cria o grupo de áudio
        auto group = AudioCollection::CreateGroup(audioFile);

        std::string fullAudioPath = modData->GetFileFromAssets("roads/audios/" + audioFile);
        group->LoadNewAudio(fullAudioPath);

        // Cria o objeto da rua
        RoadName road;
        road.audioGroup = group;
        road.position = CVector(x, y, 0.0f);

        g_roads.push_back(road);

        menuSZK->AddLogMessage("Road loaded: " + audioFile);
    }

    file.close();
}

// V224: "criminoso correndo" = existe criminoso vivo, fugindo, que NAO se rendeu, NAO esta algemado, NAO esta sendo
// conduzido/na viatura e NAO esta inconsciente. Parado, morto ou na viatura -> o Big Circle do QTH some.
static bool AnyCriminalRunning()
{
    auto* list = Criminals::GetCriminals();
    if (!list) return false;
    for (auto* ped : *list)
    {
        if (!ped || !Peds::IsValid(ped)) continue;
        auto& f = ped->flags;
        if (f.hasSurrended || f.isHandcuffed || f.beeingEscorted || f.isInconcious) continue;
        if (ped->IsInAnyCar() && !f.isFleeing) continue;
        if (ACTOR_DEAD(ped->ref)) continue;
        return true;
    }
    return false;
}

void BackupUnits::Update()
{
    UpdateStaticEmergencySirens();
    UpdateGiroflexOnlyCars();
    CheckIfVehiclesAreValid();
    UpdateQTHBurst();   // V228: reforco imediato do "Enviar QTH" (nao depende do Auto backup nem do criminoso estar correndo)

    auto criminalsCount = Criminals::GetCriminals()->size();
    
    // V224: antes so resetava com 0 criminosos; agora tambem quando nenhum esta correndo (parado/morto/na viatura)
    if(criminalsCount == 0 || !AnyCriminalRunning())
    {
        g_lastQTHPosition = CVector(0, 0, 0);
        g_hasInformedRadio = false;
        g_qthPriorityQueue.clear();
    }

    // Reforco automatico SO se o jogador mandou QTH de verdade (g_hasInformedRadio).
    // Antes: QTH em (0,0,0) fazia distance < 300 perto da origem do mapa e spawnava SOZINHO.
    if (AUTO_BACKUP_ENABLED != 1 || !g_hasInformedRadio)
    {
        g_spawnUnitTimer = 0;
        return;
    }

    auto distanceFromQTH = distanceBetweenPoints(GetPlayerPosition(), g_lastQTHPosition);

    if(distanceFromQTH < MAX_DISTANCE_TO_QTH)
    {
        if(criminalsCount > 0 && backupVehicles.size() < 5)
        {
            g_spawnUnitTimer += g_deltaTime;

            if(g_spawnUnitTimer >= 8000)
            {
                g_spawnUnitTimer = 0;

                SpawnRandomBackupUnit();
            }
        }
    }
}

void BackupUnits::OnPostDrawRadar()
{
    if (textureBigCircle == nullptr) return;
    // Circulo do QTH so depois de enviar QTH de verdade
    if (!g_hasInformedRadio) return;

    auto playerPosition = GetPlayerPosition();
    auto distance = distanceBetweenPoints(g_lastQTHPosition, playerPosition);

    const float fadeStart = MAX_DISTANCE_TO_QTH - 80.0f;
    const float fadeEnd = MAX_DISTANCE_TO_QTH;

    unsigned char alpha = 0;

    if (distance <= fadeStart)
    {
        alpha = 100; // totalmente visível até 200m
    }
    else if (distance >= fadeEnd)
    {
        alpha = 0; // invisível a partir de 300m
    }
    else
    {
        // interpolar suavemente entre 200 e 300
        float t = (distance - fadeStart) / (fadeEnd - fadeStart);
        alpha = static_cast<unsigned char>(100 * (1.0f - t));
    }

    auto color = COLOR_POLICE;
    color.a = alpha;

    ui::DrawTextureOnRadar(textureBigCircle, playerPosition, color, ApplyBlipSize(150.0f));
}

void BackupUnits::CheckIfVehiclesAreValid()
{
    backupVehicles.erase(
        std::remove_if(
            backupVehicles.begin(),
            backupVehicles.end(),
            [](Vehicle* vehicle) {
                // Remove se não for válido
                return !Vehicles::IsValid(vehicle);
            }
        ),
        backupVehicles.end()
    );
}

bool BackupUnits::SendQTH()
{
    fileLog->Log("BackupUnits: SendQTH");
    
    if(Criminals::GetCriminals()->size() == 0)
    {
        BottomMessage::SetMessage(GetTranslatedText("error_no_suspects_found"), 3000);
        return false;
    }

    g_lastQTHPosition = GetPlayerPosition();

    StartQTHBurst();   // V228: chama varias viaturas de reforco agora (com Auto backup ligado OU desligado)

    BoardComputer::OnPlayerBackupRequested(2);   // chat: Copom aciona e as unidades dizem que estao se deslocando

    BottomMessage::SetMessage(GetTranslatedText("location_updated"), 3000);
    
    if(g_hasInformedRadio == false)
    {
        auto audio = audioRequestBackup->GetRandomAudio();

        RadioSounds::PlayAudioNow(audio);

        // WaitForAudioFinish(audio, []() {
        //     PlayRoadName();
        // });
    } else {
        PlayRoadName();
    }

    g_hasInformedRadio = true;

    //SpawnBackupUnit();
    return true;
}

void BackupUnits::PlayRoadName()
{
    if (g_roads.empty())
        return;

    CVector myPosition = GetPlayerPosition();

    RoadName* nearestRoad = nullptr;
    float nearestDistance = FLT_MAX;

    for (auto& road : g_roads)
    {
        float dx = road.position.x - myPosition.x;
        float dy = road.position.y - myPosition.y;
        float dz = road.position.z - myPosition.z;

        float distance = std::sqrt(dx * dx + dy * dy + dz * dz);

        if (distance < nearestDistance)
        {
            nearestDistance = distance;
            nearestRoad = &road;
        }
    }

    if (nearestRoad && nearestRoad->audioGroup)
    {
        auto audio = nearestRoad->audioGroup->GetRandomAudio();

        RadioSounds::PlayAudioNow(audio);
    }
}

void BackupUnits::SpawnBackupUnit(PoliceVehicleData* unit)
{
    fileLog->Log("BackupUnits: SpawnBackupUnit");

    if (!unit)
    {
        fileLog->Error("BackupUnits: SpawnBackupUnit unit=null");
        BottomMessage::SetMessage(GetTranslatedText("t_invalid_backup_unit"), 2500);
        return;
    }

    if(Criminals::GetCriminals()->size() == 0)
    {
        BottomMessage::SetMessage(GetTranslatedText("error_no_suspects_found"), 3000);
        return;
    }

    // Copia por VALOR — evita use-after-free quando o menu passa &unitCopy
    // e o LoadAll roda depois do lambda do clique ter sido destruido
    const int vehicleModelId = unit->vehicleModelId;
    const int skinModelId = unit->skinModelId;
    int occupants = unit->occupants;
    if (occupants < 1) occupants = 1;
    if (occupants > 4) occupants = 4;
    std::vector<std::string> remaps = unit->remaps;

    bool isHelicopter = IsModelAPoliceHelicopter(vehicleModelId);

    auto closePosition = GetPedPositionWithOffset(GetPlayerActor(), CVector(0, 120, 0));

    auto spawnPosition = GET_CLOSEST_CAR_NODE(closePosition.x, closePosition.y, closePosition.z);

    if(isHelicopter)
    {
        spawnPosition.z += 100.0f;
    }

    ModelLoader::AddModelToLoad(vehicleModelId);
    ModelLoader::AddModelToLoad(skinModelId, true); // reforco: permite especiais (288 etc)
    ModelLoader::LoadAll([vehicleModelId, skinModelId, occupants, remaps, spawnPosition, isHelicopter]() {
        if (!HAS_MODEL_LOADED(vehicleModelId))
        {
            REQUEST_MODEL(vehicleModelId);
            LOAD_REQUESTED_MODELS();
        }
        if (!HAS_MODEL_LOADED(vehicleModelId))
        {
            fileLog->Error("BackupUnits: modelo " + std::to_string(vehicleModelId) + " nao carregou (CColModel crash evitado)");
            BottomMessage::SetMessage(GetTranslatedText("t_backup_model_not_loaded"), 3000);
            return;
        }
        if (!HAS_MODEL_LOADED(skinModelId))
        {
            REQUEST_MODEL(skinModelId);
            LOAD_REQUESTED_MODELS();
        }
        // skin que nao existe no jogo (adicionada por outro mod) derrubava o jogo ao criar o ped
        if (!HAS_MODEL_LOADED(skinModelId))
        {
            fileLog->Error("BackupUnits: skin " + std::to_string(skinModelId) + " nao carregou");
            BottomMessage::SetMessage(GetTranslatedText("t_backup_model_not_loaded"), 3000);
            return;
        }

        auto carRef = CREATE_CAR_AT(vehicleModelId, spawnPosition.x, spawnPosition.y, spawnPosition.z);
        if (!CAR_DEFINED(carRef))
        {
            fileLog->Error("BackupUnits: CREATE_CAR_AT falhou model=" + std::to_string(vehicleModelId));
            BottomMessage::SetMessage(GetTranslatedText("t_failed_to_create_backup_car"), 2500);
            return;
        }
        auto car = Vehicles::RegisterVehicle(carRef);
        if (!car)
        {
            fileLog->Error("BackupUnits: RegisterVehicle falhou model=" + std::to_string(vehicleModelId));
            return;
        }
        car->flags.isBackup = true;

        // Remap MultiRemap: sorteia um da lista do backup.ini (sem lag — so 1 chamada)
        PoliceVehicles::ApplyUnitRemap(carRef, remaps);   // V228

        auto driverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(carRef, PedType::Special, skinModelId);
        Peds::RegisterPed(driverRef);

        // nunca criar mais passageiros do que bancos do carro (handle invalido -1 derrubava o jogo)
        int numOfPassengers = occupants - 1;
        const int maxPassengers = CAR_MAX_PASSENGERS(carRef);
        if (numOfPassengers > maxPassengers) numOfPassengers = maxPassengers;

        for (int i = 0; i < numOfPassengers; i++)
        {
            auto passengerRef = CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT(carRef, PedType::Special, skinModelId, i);
            if (passengerRef <= 0 || !ACTOR_DEFINED(passengerRef)) continue;
            Peds::RegisterPed(passengerRef);
        }

        if(isHelicopter)
        {
            SET_HELICOPTER_INSTANT_ROTOR_START(carRef);
            SET_CAR_ENGINE_OPERATION(carRef, true);
        }

        AddVehicleAsBackup(car, false);

        BoardComputer::OnBackupUnitArrived(isHelicopter ? 1 : 0);   // chat: "no local, cobrindo sua posicao"
    });
}

void BackupUnits::SpawnRandomBackupUnit()
{
    fileLog->Log("BackupUnits: SpawnRandomBackupUnit");

    // V223: primeiro as unidades de prioridade do QTH (se ativado no menu de testes)
    if (!g_qthPriorityQueue.empty())
    {
        PoliceVehicleData priorityUnit = g_qthPriorityQueue.front();
        g_qthPriorityQueue.erase(g_qthPriorityQueue.begin());
        SpawnBackupUnit(&priorityUnit);
        return;
    }

    auto unit = GetRandomUnitByChance(PoliceVehicles::vehicles);

    SpawnBackupUnit(unit);
}

void BackupUnits::SpawnHelicopterBackup()
{
    fileLog->Log("BackupUnits: SpawnHelicopterBackup");
    
    auto unit = GetRandomUnitByChance(PoliceVehicles::helicopters);

    SpawnBackupUnit(unit);
}

void BackupUnits::AddVehicleAsBackup(Vehicle* vehicle, bool recreatePeds)
{
    fileLog->Log("BackupUnits: AddVehicleAsBackup");

    //REMOVE_REFERENCES_TO_CAR(vehicle->ref);

    if(recreatePeds)
    {
        auto oldDriverRef = vehicle->GetCurrentDriver();

        if(oldDriverRef > 0)
        {
            auto oldDriver = Peds::GetPed(oldDriverRef);

            if(oldDriver)
            {
                auto driverModelId = GET_ACTOR_MODEL(oldDriver->ref);
                
                oldDriver->DestroyImmediate();

                auto newDriverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(vehicle->ref, PedType::Special, driverModelId);
                Peds::RegisterPed(newDriverRef);
            }
        }
    }

    fileLog->Log("Setup occupants");

    bool isHelicopter = IsModelAPoliceHelicopter(vehicle->GetModelId());

    auto occupants = vehicle->GetCurrentOccupants();
    for(auto pedRef : occupants)
    {
        auto cop = Peds::GetPed(pedRef);
        if (!cop) continue;   // ocupante nao registrado: sem IA

        ModelLoader::AddModelToLoad(346);
        ModelLoader::LoadAll([pedRef]() {
            GIVE_ACTOR_WEAPON(pedRef, 22, 100);
        });

        //cop->ShowBlip(COLOR_POLICE);

        if(isHelicopter)
        {
            auto ai = new AIHelicopterCop();
            AIController::AddAIToPed(cop, ai);
            ai->Start();
        } else {
            auto ai = new AICop();
            AIController::AddAIToPed(cop, ai);
            ai->Start();
        }
    }

    vehicle->SetOwners();
    vehicle->ShowBlip(COLOR_POLICE);

    backupVehicles.push_back(vehicle);
}

PoliceVehicleData* BackupUnits::GetRandomUnitByChance(std::vector<PoliceVehicleData>& units)
{
    if (units.empty())
        return nullptr;

    // Calcula o total de chances (somatório)
    float totalChance = 0.0f;
    for (auto& unit : units)
        totalChance += unit.chance; // supondo que BackupUnit tenha 'float chance'

    if (totalChance <= 0.0f)
        return nullptr;

    // Gera um número aleatório entre 0 e totalChance
    static std::random_device rd;
    static std::mt19937 gen(rd());
    std::uniform_real_distribution<float> dist(0.0f, totalChance);

    float randomValue = dist(gen);

    // Escolhe a unit com base nas chances acumuladas
    float cumulative = 0.0f;
    for (auto& unit : units)
    {
        cumulative += unit.chance;
        if (randomValue <= cumulative)
            return &unit;
    }

    // fallback (em teoria nunca chega aqui)
    return &units.back();
}

void BackupUnits::OpenSpawnBackupMenu()
{
    // V223: primeiro escolhe a categoria (Viatura / Aereo), depois a lista so dessa categoria
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_spawn_backup"), "");

    window->AddButton(GetTranslatedText("t_backup_police_cars"), [window]() {
        window->Close();
        OpenSpawnBackupList(false);
    });

    window->AddButton(GetTranslatedText("t_backup_air_units"), [window]() {
        window->Close();
        OpenSpawnBackupList(true);
    });

    window->AddButton("~y~" + GetTranslatedText("close"), [window]() {
        window->Close();
    });
}

void BackupUnits::OpenSpawnBackupList(bool aerial)
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText(aerial ? "t_backup_air_units" : "t_backup_police_cars"), "");

    // LAÇO DINÂMICO - VIATURAS TERRESTRES (so quando a categoria e Viaturas)
    if (!aerial)
    for (auto& unit : PoliceVehicles::vehicles)
    {
        PoliceVehicleData unitCopy = unit;

        window->AddButton(unit.name, [window, unitCopy]() mutable {
            window->Close();
            BoardComputer::OnPlayerBackupRequested(0);   // chat

            IniReaderWriter ini;
            ini.LoadFromFile(unitCopy.iniPath);
            std::string audioPrefix = ini.Get("backup", "audio_prefix", "");

            if (!audioPrefix.empty())
            {
                std::string som1 = audioPrefix + "_1";
                std::string som2 = audioPrefix + "_2";
                std::string som3 = audioPrefix + "_3";
                std::string som4 = audioPrefix + "_4";

                auto g1 = AudioCollection::GetGroup(som1); if (!g1) { g1 = AudioCollection::CreateGroup(som1); g1->LoadNewAudio(modData->GetFileFromAssets("audios/backup/" + som1 + ".wav")); }
                auto g2 = AudioCollection::GetGroup(som2); if (!g2) { g2 = AudioCollection::CreateGroup(som2); g2->LoadNewAudio(modData->GetFileFromAssets("audios/backup/" + som2 + ".wav")); }
                auto g3 = AudioCollection::GetGroup(som3); if (!g3) { g3 = AudioCollection::CreateGroup(som3); g3->LoadNewAudio(modData->GetFileFromAssets("audios/backup/" + som3 + ".wav")); }
                auto g4 = AudioCollection::GetGroup(som4); if (!g4) { g4 = AudioCollection::CreateGroup(som4); g4->LoadNewAudio(modData->GetFileFromAssets("audios/backup/" + som4 + ".wav")); }

                auto a1 = g1 ? g1->GetRandomAudio() : nullptr;
                auto a2 = g2 ? g2->GetRandomAudio() : nullptr;
                auto a3 = g3 ? g3->GetRandomAudio() : nullptr;
                auto a4 = g4 ? g4->GetRandomAudio() : nullptr;

                if (a1)
                {
                    // Toca o Áudio 1
                    RadioSounds::PlayAudioNowDontAttach(a1);

                    // Quando o 1 terminar, toca o 2
                    WaitForAudioFinish(a1, [a2, a3, a4, unitCopy]() mutable {
                        if (a2)
                        {
                            RadioSounds::PlayAudioNowDontAttach(a2);

                            // Quando o 2 terminar, toca o 3
                            WaitForAudioFinish(a2, [a3, a4, unitCopy]() mutable {
                                if (a3)
                                {
                                    RadioSounds::PlayAudioNowDontAttach(a3);

                                    // Quando o 3 terminar, toca o 4
                                    WaitForAudioFinish(a3, [a4, unitCopy]() mutable {
                                        if (a4)
                                        {
                                            RadioSounds::PlayAudioNowDontAttach(a4);

                                            // Quando o 4 terminar, spawna a viatura
                                            WaitForAudioFinish(a4, [unitCopy]() mutable {
                                                SpawnBackupUnit(&unitCopy);
                                            });
                                        }
                                        else
                                        {
                                            SpawnBackupUnit(&unitCopy);
                                        }
                                    });
                                }
                                else
                                {
                                    SpawnBackupUnit(&unitCopy);
                                }
                            });
                        }
                        else
                        {
                            SpawnBackupUnit(&unitCopy);
                        }
                    });
                    return;
                }
            }

            // Fallback caso não possua áudio configurado
            SpawnBackupUnit(&unitCopy);
        });
    }

    // LAÇO DINÂMICO - AEREOS (todos os helicopteros da lista)
    if (aerial)
    for (auto& unit : PoliceVehicles::helicopters)
    {
        PoliceVehicleData unitCopy = unit;

        window->AddButton(unit.name, [window, unitCopy]() mutable {
            window->Close();
            BoardComputer::OnPlayerBackupRequested(1);   // chat (Aguia)

            IniReaderWriter ini;
            ini.LoadFromFile(unitCopy.iniPath);
            std::string audioPrefix = ini.Get("backup", "audio_prefix", "");

            if (!audioPrefix.empty())
            {
                std::string som1 = audioPrefix + "_1";
                auto g1 = AudioCollection::GetGroup(som1); if (!g1) { g1 = AudioCollection::CreateGroup(som1); g1->LoadNewAudio(modData->GetFileFromAssets("audios/backup/" + som1 + ".wav")); }
                
                auto a1 = g1 ? g1->GetRandomAudio() : nullptr;
                if (a1)
                {
                    RadioSounds::PlayAudioNowDontAttach(a1);
                    WaitForAudioFinish(a1, [unitCopy]() mutable {
                        SpawnBackupUnit(&unitCopy);
                    });
                    return;
                }
            }

            SpawnBackupUnit(&unitCopy);
        });
    }

    window->AddButton("~y~" + GetTranslatedText("t_back"), [window]() {
        window->Close();
        OpenSpawnBackupMenu();
    });

    window->AddButton("~y~" + GetTranslatedText("close"), [window]() {
        window->Close();
    });
}

void BackupUnits::SpawnMedicUnit(CVector position)
{
    BoardComputer::OnPlayerBackupRequested(3);   // chat: SAMU
    auto vehicleModelId = 416;
    auto pedModelId = 274;

    auto spawnPosition = GET_CLOSEST_CAR_NODE(position.x + 120, position.y, position.z);

    ModelLoader::AddModelToLoad(vehicleModelId);
    ModelLoader::AddModelToLoad(pedModelId, true);
    ModelLoader::LoadAll([vehicleModelId, pedModelId, spawnPosition, position]() {

        auto carRef = CREATE_CAR_AT(vehicleModelId, spawnPosition.x, spawnPosition.y, spawnPosition.z);
        auto car = Vehicles::RegisterVehicle(carRef);

        auto driverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(carRef, PedType::Special, pedModelId);
        Peds::RegisterPed(driverRef);

        auto passengerRef = CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT(carRef, PedType::Special, pedModelId, 0);
        Peds::RegisterPed(passengerRef);

        car->SetOwners();
        car->ShowBlip(COLOR_YELLOW);

        for(auto pedRef : car->GetCurrentOccupants())
        {
            auto medic = Peds::GetPed(pedRef);

            auto ai = new AIMedic();
            AIController::AddAIToPed(medic, ai);
            ai->targetPosition = position;
            ai->Start();
        }
    });
}

void BackupUnits::OpenIMLSelectMenu()
{
    auto window = menuSZK->CreateWindow(g_defaultMenuPosition.x, g_defaultMenuPosition.y, 800, GetTranslatedText("window_call_morgue"), "");

    if (PoliceVehicles::imlVehicles.empty())
    {
        window->AddItem(GetTranslatedText("t_no_coroner_vehicle_in_folder"));
    }
    else
    {
        for (size_t i = 0; i < PoliceVehicles::imlVehicles.size(); i++)
        {
            PoliceVehicleData* unit = &PoliceVehicles::imlVehicles[i];
            window->AddButton(unit->name.empty() ? ("IML " + std::to_string(unit->vehicleModelId)) : unit->name, [window, unit]() {
                window->Close();
                // Audio opcional
                if (audioRequestIML)
                {
                    auto a = audioRequestIML->GetRandomAudio();
                    if (a)
                    {
                        RadioSounds::PlayAudioNowDontAttach(a);
                        WaitForAudioFinish(a, [unit]() {
                            BackupUnits::SpawnIMLUnit(GetPlayerPosition(), unit);
                        });
                        return;
                    }
                }
                BackupUnits::SpawnIMLUnit(GetPlayerPosition(), unit);
            });
        }
    }

    window->AddButton("~y~" + GetTranslatedText("close"), [window]() { window->Close(); });
}

void BackupUnits::SpawnIMLUnit(CVector position)
{
    // Compat: usa primeiro da lista ou default 442
    if (!PoliceVehicles::imlVehicles.empty())
        SpawnIMLUnit(position, &PoliceVehicles::imlVehicles[0]);
    else
    {
        static PoliceVehicleData def;
        def.vehicleModelId = 442;
        def.skinModelId = 70;
        def.occupants = 2;
        def.name = "S10 fechada";
        SpawnIMLUnit(position, &def);
    }
}

void BackupUnits::SpawnIMLUnit(CVector position, PoliceVehicleData* unit)
{
    BoardComputer::OnPlayerBackupRequested(4);   // chat: IML
    if (!unit) return;

    int vehicleModelId = unit->vehicleModelId;
    int pedModelId = unit->skinModelId;
    int occupants = unit->occupants;
    if (occupants < 1) occupants = 1;
    if (occupants > 4) occupants = 4;
    std::vector<std::string> remaps = unit->remaps;

    auto spawnPosition = GET_CLOSEST_CAR_NODE(position.x + 120, position.y, position.z);

    ModelLoader::AddModelToLoad(vehicleModelId);
    ModelLoader::AddModelToLoad(pedModelId, true);
    ModelLoader::AddModelToLoad(367); // camera
    ModelLoader::LoadAll([vehicleModelId, pedModelId, occupants, remaps, spawnPosition, position]() {
        if (!HAS_MODEL_LOADED(vehicleModelId))
        {
            REQUEST_MODEL(vehicleModelId);
            LOAD_REQUESTED_MODELS();
        }
        if (!HAS_MODEL_LOADED(vehicleModelId))
        {
            BottomMessage::SetMessage(GetTranslatedText("t_coroner_model_not_loaded"), 3000);
            return;
        }

        auto carRef = CREATE_CAR_AT(vehicleModelId, spawnPosition.x, spawnPosition.y, spawnPosition.z);
        if (!CAR_DEFINED(carRef)) return;
        auto car = Vehicles::RegisterVehicle(carRef);
        if (!car) return;   // V219

        PoliceVehicles::ApplyUnitRemap(carRef, remaps);   // V228

        auto driverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(carRef, PedType::Special, pedModelId);
        Peds::RegisterPed(driverRef);
        // V219: nao cria mais passageiros do que bancos do carro (handle invalido -1 derrubava o jogo no GET_CHAR_HEALTH)
        int nPass = occupants - 1;
        int maxPass = CAR_MAX_PASSENGERS(carRef);
        if (maxPass >= 0 && nPass > maxPass) nPass = maxPass;
        for (int i = 0; i < nPass; i++)
        {
            auto passengerRef = CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT(carRef, PedType::Special, pedModelId, i);
            if (passengerRef <= 0 || !ACTOR_DEFINED(passengerRef)) continue;
            Peds::RegisterPed(passengerRef);
        }

        // V196: so da a camera se o modelo 367 carregou e o ped existe de verdade (antes: crash em CPed::GiveWeapon com ped nulo)
        const bool camReady = HAS_MODEL_LOADED(367);
        for (auto pedRef : car->GetCurrentOccupants())
        {
            if (pedRef <= 0 || !ACTOR_DEFINED(pedRef)) continue;
            if (camReady)
            {
                GIVE_ACTOR_WEAPON(pedRef, 43, 100);
                SET_CURRENT_ACTOR_WEAPON(pedRef, 43);
            }
        }

        car->SetOwners();
        car->ShowBlip(COLOR_YELLOW);
        ENABLE_CAR_SIREN(carRef, true);
        SET_CAR_ENGINE_OPERATION(carRef, true);

        for (auto pedRef : car->GetCurrentOccupants())
        {
            if (pedRef <= 0 || !ACTOR_DEFINED(pedRef)) continue;   // V196
            auto medic = Peds::GetPed(pedRef);
            if (!medic) continue;                                  // V196: ped nao registrado
            auto ai = new AIMedic();
            ai->isIML = true;
            AIController::AddAIToPed(medic, ai);
            ai->targetPosition = position;
            ai->Start();
        }
    });
}

void BackupUnits::SpawnFiremenUnit(CVector position)
{
    BoardComputer::OnPlayerBackupRequested(5);   // chat: bombeiros
    // Caminhão de bombeiro 407 + skin 277, 2 ocupantes, sirene ligada
    auto vehicleModelId = 407;
    auto pedModelId = 277;

    auto spawnPosition = GET_CLOSEST_CAR_NODE(position.x + 120, position.y, position.z);

    ModelLoader::AddModelToLoad(vehicleModelId);
    ModelLoader::AddModelToLoad(pedModelId, true);
    ModelLoader::LoadAll([vehicleModelId, pedModelId, spawnPosition, position]() {

        auto carRef = CREATE_CAR_AT(vehicleModelId, spawnPosition.x, spawnPosition.y, spawnPosition.z);
        auto car = Vehicles::RegisterVehicle(carRef);

        auto driverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(carRef, PedType::Special, pedModelId);
        Peds::RegisterPed(driverRef);

        auto passengerRef = CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT(carRef, PedType::Special, pedModelId, 0);
        Peds::RegisterPed(passengerRef);

        car->SetOwners();
        car->ShowBlip(COLOR_YELLOW);

        ENABLE_CAR_SIREN(carRef, true);

        for (auto pedRef : car->GetCurrentOccupants())
        {
            auto ped = Peds::GetPed(pedRef);
            auto ai = new AIFireman();
            AIController::AddAIToPed(ped, ai);
            ai->targetPosition = position;
            ai->Start();
        }
    });
}

// Veiculos estaticos de emergencia (ambulancia/policia no local da vitima)
static std::vector<int> g_staticEmergencyCars;

static void DestroyStaticEmergencyCar(int carRef)
{
    if (!CAR_DEFINED(carRef)) return;
    auto* car = Vehicles::GetVehicle(carRef);
    if (car)
    {
        car->HideBlip();
        car->QueueDestroy(true);
    }
    BackupUnits::backupVehicles.erase(
        std::remove_if(BackupUnits::backupVehicles.begin(), BackupUnits::backupVehicles.end(),
            [carRef](Vehicle* v) { return !v || v->ref == carRef; }),
        BackupUnits::backupVehicles.end());
}

// Liga so o flag de luzes/giroflex no veiculo (sem forcar sirene de audio a cada frame)
static void SetVehicleGiroflexOnly(Vehicle* car, int carRef, bool withSiren)
{
    if (!CAR_DEFINED(carRef)) return;
    SET_CAR_ENGINE_OPERATION(carRef, true);
    // Sirene so se pedido (guincho pode ser so luz). Bit de luz sempre.
    ENABLE_CAR_SIREN(carRef, withSiren);
    if (car && car->ptr)
    {
        uint8_t* flags = (uint8_t*)((uintptr_t)car->ptr + 0x42D + 4);
        *flags |= 0x80;
    }
}

void BackupUnits::UpdateStaticEmergencySirens()
{
    if (g_staticEmergencyCars.empty()) return;

    auto playerPos = GetPlayerPosition();
    std::vector<int> keep;
    keep.reserve(g_staticEmergencyCars.size());

    for (int carRef : g_staticEmergencyCars)
    {
        if (!CAR_DEFINED(carRef))
            continue;

        auto* car = Vehicles::GetVehicle(carRef);
        CVector carPos = car ? car->GetPosition() : GetCarPositionWithOffset(carRef, CVector(0, 0, 0));
        if (distanceBetweenPoints(playerPos, carPos) > 200.0f)
        {
            DestroyStaticEmergencyCar(carRef);
            continue;
        }

        SetVehicleGiroflexOnly(car, carRef, true);
        keep.push_back(carRef);
    }
    g_staticEmergencyCars.swap(keep);
}

static std::vector<int> g_giroflexOnlyCars;
static std::vector<char> g_giroflexOnlySiren; // paralelo: 1=sirene, 0=so luz


// Guincho etc.: giroflex ligado e SEM sirene. O bit de luzes e reaplicado todo frame (so o spawn nao bastava:
// o jogo/GiroflexVSL zerava o bit e o guincho vinha com as luzes apagadas).
void BackupUnits::AddGiroflexOnlyCar(int carRef)
{
    // Compat: usa TOW_TRUCK_SIREN (padrao true = sirene+luz)
    BackupUnits::AddGiroflexOnlyCar(carRef, TOW_TRUCK_SIREN);
}

void BackupUnits::AddGiroflexOnlyCar(int carRef, bool withSiren)
{
    if (carRef <= 0 || !CAR_DEFINED(carRef)) return;
    SetVehicleGiroflexOnly(Vehicles::GetVehicle(carRef), carRef, withSiren);
    for (size_t i = 0; i < g_giroflexOnlyCars.size(); i++)
        if (g_giroflexOnlyCars[i] == carRef)
        {
            if (i < g_giroflexOnlySiren.size()) g_giroflexOnlySiren[i] = withSiren ? 1 : 0;
            return;
        }
    g_giroflexOnlyCars.push_back(carRef);
    g_giroflexOnlySiren.push_back(withSiren ? 1 : 0);
}

void BackupUnits::UpdateGiroflexOnlyCars()
{
    if (g_giroflexOnlyCars.empty()) return;
    // Nao todo frame: ~4x/s basta pro GiroflexVSL nao zerar o bit (menos custo de FPS)
    static int s_acc = 0;
    int dt = menuSZK ? g_deltaTime : 50;
    s_acc += dt;
    if (s_acc < 250) return;
    s_acc = 0;

    size_t w = 0;
    for (size_t i = 0; i < g_giroflexOnlyCars.size(); i++)
    {
        int carRef = g_giroflexOnlyCars[i];
        if (!CAR_DEFINED(carRef)) continue;
        bool siren = (i < g_giroflexOnlySiren.size()) ? (g_giroflexOnlySiren[i] != 0) : TOW_TRUCK_SIREN;
        SetVehicleGiroflexOnly(Vehicles::GetVehicle(carRef), carRef, siren);
        if (w < g_giroflexOnlySiren.size())
            g_giroflexOnlySiren[w] = siren ? 1 : 0;
        else
            g_giroflexOnlySiren.push_back(siren ? 1 : 0);
        g_giroflexOnlyCars[w++] = carRef;

    }
    g_giroflexOnlyCars.resize(w);
    if (g_giroflexOnlySiren.size() > w) g_giroflexOnlySiren.resize(w);
}


int BackupUnits::GetStaticEmergencyVehicles(int* outHandles, int* outModels, int maxCount)
{
    if (!outHandles || maxCount <= 0) return 0;
    int n = 0;
    for (int carRef : g_staticEmergencyCars)
    {
        if (n >= maxCount) break;
        if (!CAR_DEFINED(carRef)) continue;
        outHandles[n] = carRef;
        if (outModels)
        {
            auto* v = Vehicles::GetVehicle(carRef);
            outModels[n] = v ? v->GetModelId() : 0;
        }
        n++;
    }
    return n;
}

void BackupUnits::SpawnStaticEmergencyNearVictim()
{
    CVector victimPos = GetPlayerPosition();
    float bestDist = 120.0f;
    for (auto& pair : Peds::GetPedsMap())
    {
        Ped* p = pair.second;
        if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(p->ref)) continue;
        if (!p->flags.isRescuePatient) continue;
        float d = distanceBetweenPoints(GetPlayerPosition(), p->GetPosition());
        if (d < bestDist)
        {
            bestDist = d;
            victimPos = p->GetPosition();
        }
    }
    SpawnStaticEmergencyNearVictim(victimPos);
}

void BackupUnits::SpawnStaticEmergencyNearVictim(CVector victimPos)
{
    // Limpa spawns anteriores
    for (int carRef : std::vector<int>(g_staticEmergencyCars))
        DestroyStaticEmergencyCar(carRef);
    g_staticEmergencyCars.clear();

    BottomMessage::SetMessage(GetTranslatedText("t_emergency_vehicles_on_scene"), 3500);
    fileLog->Log("SpawnStaticEmergencyNearVictim vic=" + std::to_string(victimPos.x) + "," + std::to_string(victimPos.y) + "," + std::to_string(victimPos.z));

    // Posicoes em lados OPOSTOS (estilo no de carro igual SpawnMedicUnit)
    // Ambulancia: offset +X / Policia: offset -X+Y — nunca o mesmo no
    CVector posAmbulance = GET_CLOSEST_CAR_NODE(victimPos.x + 14.0f, victimPos.y + 4.0f, victimPos.z);
    CVector posPolice = GET_CLOSEST_CAR_NODE(victimPos.x - 14.0f, victimPos.y - 6.0f, victimPos.z);

    // Se o no ficou invalido ou colado, forca offset no chao da vitima
    auto fixPos = [victimPos](CVector node, float ox, float oy) -> CVector {
        float d = distanceBetweenPoints(node, victimPos);
        if (node.z < -50.0f || d < 5.0f || d > 40.0f)
        {
            CVector fb;
            fb.x = victimPos.x + ox;
            fb.y = victimPos.y + oy;
            fb.z = victimPos.z;
            auto n2 = GET_CLOSEST_CAR_NODE(fb.x, fb.y, fb.z);
            if (n2.z > -50.0f && distanceBetweenPoints(n2, victimPos) >= 5.0f)
                return n2;
            return fb;
        }
        return node;
    };
    posAmbulance = fixPos(posAmbulance, 14.0f, 4.0f);
    posPolice = fixPos(posPolice, -14.0f, -6.0f);

    // Garante distancia minima entre as duas
    if (distanceBetweenPoints(posAmbulance, posPolice) < 10.0f)
    {
        posPolice.x = victimPos.x - 16.0f;
        posPolice.y = victimPos.y + 10.0f;
        posPolice.z = victimPos.z;
        auto n = GET_CLOSEST_CAR_NODE(posPolice.x, posPolice.y, posPolice.z);
        if (n.z > -50.0f) posPolice = n;
    }

    fileLog->Log("Emergency posA=" + std::to_string(posAmbulance.x) + "," + std::to_string(posAmbulance.y)
        + " posP=" + std::to_string(posPolice.x) + "," + std::to_string(posPolice.y));

    // Mesmo padrao do SpawnMedicUnit / SpawnBackupUnit: modelo + motorista DENTRO
    auto spawnParkedUnit = [](int vehicleModelId, int skinModelId, CVector spawnPos, CVector lookAt, CRGBA blipColor, const char* label) {
        ModelLoader::AddModelToLoad(vehicleModelId);
        ModelLoader::AddModelToLoad(skinModelId, true);
        ModelLoader::LoadAll([vehicleModelId, skinModelId, spawnPos, lookAt, blipColor, label]() {
            if (!HAS_MODEL_LOADED(vehicleModelId))
            {
                REQUEST_MODEL(vehicleModelId);
                LOAD_REQUESTED_MODELS();
            }
            if (!HAS_MODEL_LOADED(vehicleModelId))
            {
                fileLog->Error(std::string("Emergency FAIL model ") + label + " id=" + std::to_string(vehicleModelId));
                BottomMessage::SetMessage(std::string(GetTranslatedText("t_model_not_loaded_label")) + label + " (" + std::to_string(vehicleModelId) + ")", 4000);
                return;
            }
            if (!HAS_MODEL_LOADED(skinModelId))
            {
                REQUEST_MODEL(skinModelId);
                LOAD_REQUESTED_MODELS();
            }

            auto carRef = CREATE_CAR_AT(vehicleModelId, spawnPos.x, spawnPos.y, spawnPos.z);
            if (!CAR_DEFINED(carRef))
            {
                fileLog->Error(std::string("Emergency FAIL CREATE_CAR ") + label);
                BottomMessage::SetMessage(std::string(GetTranslatedText("t_create_car_failed")) + label, 3000);
                return;
            }

            auto car = Vehicles::RegisterVehicle(carRef);
            if (!car)
            {
                fileLog->Error(std::string("Emergency FAIL RegisterVehicle ") + label);
                return;
            }
            car->flags.isBackup = true;

            float dx = lookAt.x - spawnPos.x;
            float dy = lookAt.y - spawnPos.y;
            float heading = atan2f(-dx, dy) * 57.2957795f;
            SET_CAR_Z_ANGLE(carRef, heading);

            // Motorista dentro; apos 3s desce (igual reforco no local)
            auto driverRef = CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(carRef, PedType::Special, skinModelId);
            if (ACTOR_DEFINED(driverRef))
            {
                auto ped = Peds::RegisterPed(driverRef);
                if (ped)
                {
                    ped->flags.showWidget = false;
                    CLEAR_ACTOR_TASK(driverRef);
                }
            }

            car->SetOwners();
            car->ShowBlip(blipColor);

            // Giroflex ligado (mantem depois que descem; sirene some sozinha ao sair)
            SET_CAR_ENGINE_OPERATION(carRef, true);
            ENABLE_CAR_SIREN(carRef, true);
            WAIT(100, [carRef]() {
                if (!CAR_DEFINED(carRef)) return;
                auto* v = Vehicles::GetVehicle(carRef);
                if (v && v->ptr)
                {
                    uint8_t* flags = (uint8_t*)((uintptr_t)v->ptr + 0x42D + 4);
                    *flags |= 0x80;
                }
            });

            g_staticEmergencyCars.push_back(carRef);
            BackupUnits::backupVehicles.push_back(car);

            BottomMessage::SetMessage(std::string("~g~") + label + GetTranslatedText("t_on_scene_suffix"), 2000);
            fileLog->Log(std::string("Emergency OK ") + label + " ref=" + std::to_string(carRef));

            // Apos 3s: ocupantes saem e ficam parados perto (giroflex do carro permanece)
            WAIT(3000, [carRef]() {
                if (!CAR_DEFINED(carRef)) return;
                auto* veh = Vehicles::GetVehicle(carRef);
                if (!veh || !Vehicles::IsValid(veh)) return;

                veh->MakeAllOccupantsLeaveReliable();

                CleoFunctions::AddWaitForFunction(
                    "emergency_exit_freeze",
                    [carRef]() {
                        if (!CAR_DEFINED(carRef)) return true;
                        auto* v = Vehicles::GetVehicle(carRef);
                        if (!v) return true;
                        for (auto r : v->GetOwners())
                        {
                            auto p = Peds::GetPed(r);
                            if (p && Peds::IsValid(p) && ACTOR_DEFINED(p->ref) && IS_CHAR_IN_ANY_CAR(p->ref))
                                return false;
                        }
                        return true;
                    },
                    [carRef]() {
                        if (!CAR_DEFINED(carRef)) return;
                        auto* v = Vehicles::GetVehicle(carRef);
                        if (!v) return;
                        for (auto r : v->GetOwners())
                        {
                            auto p = Peds::GetPed(r);
                            if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(p->ref)) continue;
                            CLEAR_ACTOR_TASK(p->ref);
                            FREEZE_CHAR_POSITION(p->ref, true);
                            p->flags.showWidget = false;
                        }
                        // Reaplica giroflex no carro parado
                        SET_CAR_ENGINE_OPERATION(carRef, true);
                        if (v->ptr)
                        {
                            uint8_t* flags = (uint8_t*)((uintptr_t)v->ptr + 0x42D + 4);
                            *flags |= 0x80;
                        }
                    }
                );
            });
        });
    };

    // Ambulancia IGUAL SpawnMedicUnit (416 + 274)
    if (RESCUE_SPAWN_AMBULANCE == 1)
        spawnParkedUnit(416, 274, posAmbulance, victimPos, COLOR_YELLOW, "Ambulancia");

    // Policia lado oposto
    int policeModels[] = { 596, 597, 598 };
    int vehId = policeModels[getRandomNumber(0, 2)];
    spawnParkedUnit(vehId, 280, posPolice, victimPos, COLOR_POLICE, "Policia");
}


void BackupUnits::RegisterStaticGiroflexCar(int carRef)
{
    if (carRef <= 0 || !CAR_DEFINED(carRef)) return;
    // sem sirene - so bit de luzes/giroflex
    ENABLE_CAR_SIREN(carRef, false);
    SET_CAR_ENGINE_OPERATION(carRef, true);
    auto* car = Vehicles::GetVehicle(carRef);
    if (car && car->ptr)
    {
        uint8_t* flags = (uint8_t*)((uintptr_t)car->ptr + 0x42D + 4);
        *flags |= 0x80;
    }
    for (int c : g_staticEmergencyCars)
        if (c == carRef) return;
    g_staticEmergencyCars.push_back(carRef);
}

void BackupUnits::DismissStaticEmergency()
{
    // Policiais/socorristas ENTRAM na viatura e saem DIRIGINDO (nao somem).
    // Se ja estao fazendo isso sozinhos, o fluxo e o mesmo (so reforca se travarem).
    if (g_staticEmergencyCars.empty()) return;

    for (int carRef : std::vector<int>(g_staticEmergencyCars))
    {
        if (!CAR_DEFINED(carRef)) continue;
        auto v = Vehicles::GetVehicle(carRef);
        if (!v || !Vehicles::IsValid(v)) continue;

        ENABLE_CAR_SIREN(carRef, false);
        SET_CAR_ENGINE_OPERATION(carRef, true);
        v->HideBlip();

        // Antes ficavam congelados (FREEZE_CHAR_POSITION) e nunca conseguiam entrar
        for (auto r : v->GetOwners())
        {
            auto p = Peds::GetPed(r);
            if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(p->ref)) continue;
            FREEZE_CHAR_POSITION(p->ref, false);
        }
        v->lastMakeOwnersEnterMs = 0; // ignora o limite de 1x/s so nesta primeira ordem
        v->MakeOwnersEnter();

        auto elapsed = std::make_shared<int>(0);
        auto retryTimer = std::make_shared<int>(0);
        auto warped = std::make_shared<bool>(false);

        CleoFunctions::AddWaitForFunction("static_emergency_leave",
            [carRef, elapsed, retryTimer, warped]() -> bool {
                if (!CAR_DEFINED(carRef)) return true;
                auto* veh = Vehicles::GetVehicle(carRef);
                if (!veh || !Vehicles::IsValid(veh)) return true;

                int dt = menuSZK ? g_deltaTime : 50;
                *elapsed += dt;
                *retryTimer += dt;

                if (veh->IsAllOwnersInside()) return true;

                // A cada 3s reenvia a ordem de entrar (caso tenha travado / sido cancelada)
                if (*retryTimer >= 3000 && !veh->IsAnyOwnersLeavingOrEnteringCar())
                {
                    *retryTimer = 0;
                    for (auto r : veh->GetOwners())
                    {
                        auto p = Peds::GetPed(r);
                        if (p && Peds::IsValid(p) && ACTOR_DEFINED(p->ref))
                            FREEZE_CHAR_POSITION(p->ref, false);
                    }
                    veh->lastMakeOwnersEnterMs = 0;
                    veh->MakeOwnersEnter();
                }

                // Ultimo recurso (15s): coloca quem nao conseguiu entrar dentro do carro
                if (*elapsed >= 15000 && !*warped)
                {
                    *warped = true;
                    for (auto r : veh->GetOwners())
                    {
                        auto p = Peds::GetPed(r);
                        if (!p || !Peds::IsValid(p) || !ACTOR_DEFINED(p->ref)) continue;
                        if (IS_CHAR_IN_ANY_CAR(p->ref)) continue;
                        int seatId = -1;
                        veh->GetSeatThatPedBelongs(r, seatId);
                        if (seatId < 0) seatId = 0;
                        CLEAR_ACTOR_TASK(p->ref);
                        WARP_CHAR_INTO_CAR_AS_PASSENGER(p->ref, carRef, seatId - 1); // -1 = motorista
                    }
                    return true;
                }
                return false;
            },
            [carRef]() {
                if (!CAR_DEFINED(carRef)) return;
                auto* veh = Vehicles::GetVehicle(carRef);
                if (!veh || !Vehicles::IsValid(veh)) return;

                ENABLE_CAR_SIREN(carRef, false);
                SET_CAR_ENGINE_OPERATION(carRef, true);
                for (auto r : veh->GetOwners())
                {
                    auto p = Peds::GetPed(r);
                    if (p && Peds::IsValid(p) && ACTOR_DEFINED(p->ref))
                        FREEZE_CHAR_POSITION(p->ref, false);
                }
                // Sai dirigindo; so e removido do mundo se estiver longe do player
                ScriptTask::DriveAwayFast(carRef, 30000);
            }
        );
    }
    g_staticEmergencyCars.clear();
    BottomMessage::SetMessage(GetTranslatedText("t_police_cars_leaving"), 3000);
}


void BackupUnits::DismissBackupAfterTow()
{
    // Todas as viaturas de reforco: entram, desligam sirene e vao embora
    for (auto* vehicle : backupVehicles)
    {
        if (!vehicle || !Vehicles::IsValid(vehicle) || !CAR_DEFINED(vehicle->ref))
            continue;

        vehicle->HideBlip();
        vehicle->MakeOwnersEnter();

        Vehicle* veh = vehicle;
        CleoFunctions::AddWaitForFunction("backup_leave_after_tow", [veh]() {
            if (!Vehicles::IsValid(veh) || !CAR_DEFINED(veh->ref)) return true;
            return veh->IsAllOwnersInside();
        }, [veh]() {
            if (!Vehicles::IsValid(veh) || !CAR_DEFINED(veh->ref)) return;
            ENABLE_CAR_SIREN(veh->ref, false);
            SET_CAR_ENGINE_OPERATION(veh->ref, true);
            auto driverRef = veh->GetCurrentDriver();
            if (driverRef > 0)
            {
                auto driver = Peds::GetPed(driverRef);
                if (driver) driver->StartDrivingRandomly();
            }
            else
            {
                ScriptTask::MakeVehicleLeave(veh->ref);
            }
            veh->QueueDestroy(true);
        });
    }
}
