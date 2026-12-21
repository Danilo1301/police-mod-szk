#include "AbandonedCarCallout.h"
#include "../AudioCollection.h"

#include "../BottomMessage.h"
#include "../ScriptTask.h"
#include "../CleoFunctions.h"
#include "../ModelLoader.h"
#include "../Callouts.h"
#include "../Vehicles.h"

extern bool g_calloutReached;
extern bool g_onACallout;
extern bool g_spawnedCriminals;
extern int g_calloutEndGraceMs;

std::string AbandonedCarCallout::GetBroadcastMessage()
{
    return GetTranslatedText("callout_abandoned_car");
}

AudioVariationGroup* AbandonedCarCallout::GetBroadcastAudio()
{
    // Audio opcional: se o WAV nao existir, o grupo fica vazio e o sistema toca sem voz, sem crash.
    return audioCalloutAbandonedCar;
}

void AbandonedCarCallout::OnAccept()
{
    BottomMessage::SetMessage(
        GetTranslatedText("t_go_to_the_abandoned_vehicle_on_map"),
        3000
    );

    const float CALLOUT_DISTANCE = 800.0f;

    auto playerActor = GET_PLAYER_ACTOR(0);
    auto distX = getRandomNumber(-CALLOUT_DISTANCE, CALLOUT_DISTANCE);
    auto distY = getRandomNumber(-CALLOUT_DISTANCE, CALLOUT_DISTANCE);

    float x = 0.0f, y = 0.0f, z = 0.0f;
    STORE_COORDS_FROM_ACTOR_WITH_OFFSET(
        playerActor,
        (float)distX,
        (float)distY,
        0.0f,
        &x,
        &y,
        &z
    );

    auto carNodePosition = GET_CLOSEST_CAR_NODE(x, y, z);

    int marker = CreateMarker(
        carNodePosition.x,
        carNodePosition.y,
        carNodePosition.z,
        0,
        3,
        3
    );

    ScriptTask* taskApproach = new ScriptTask("approach_abandoned_vehicle");

    taskApproach->onBegin = []() {
    };

    taskApproach->onExecute = [carNodePosition]() {
        auto playerPosition = GetPlayerPosition();
        auto distance = distanceBetweenPoints(playerPosition, carNodePosition);

        // Era 150 m: o carro nascia longe e, liberado pro jogo logo depois (REMOVE_REFERENCES_TO_CAR),
        // podia ser apagado antes do jogador chegar. A ocorrencia de carro roubado usa 60 m.
        if (distance > 70.0f)
            return SCRIPT_KEEP_GOING;

        return SCRIPT_SUCCESS;
    };

    taskApproach->onComplete = [marker, carNodePosition]() {
        g_calloutReached = true;

        DISABLE_MARKER(marker);

        BottomMessage::SetMessage(
            GetTranslatedText("t_abandoned_vehicle_found_check_it"),
            4000
        );

        // Veiculos civis que podem aparecer abandonados.
        const std::vector<int> abandonedVehicles = {
            400, 401, 404, 405, 410, 418, 421, 426, 445, 466,
            467, 474, 478, 489, 490, 492, 507, 516, 529, 540,
            542, 546, 547, 549, 550, 551, 560, 561, 562, 565
        };

        int vehicleModel = abandonedVehicles[
            getRandomNumber(0, (int)abandonedVehicles.size() - 1)
        ];

        ModelLoader::AddModelToLoad(vehicleModel);
        ModelLoader::LoadAll([vehicleModel, carNodePosition]() {
            int carRef = CREATE_CAR_AT(
                vehicleModel,
                carNodePosition.x,
                carNodePosition.y,
                carNodePosition.z
            );

            fileLog->Log("AbandonedCar: criou carro ref=" + std::to_string(carRef) + " modelo=" + std::to_string(vehicleModel)
                         + " pos=" + std::to_string(carNodePosition.x) + "," + std::to_string(carNodePosition.y) + "," + std::to_string(carNodePosition.z));

            if (carRef <= 0 || !CAR_DEFINED(carRef))
            {
                fileLog->Error("AbandonedCar: carro NAO foi criado (modelo nao carregou?) ref=" + std::to_string(carRef));
                // V224: antes a ocorrencia ficava pendurada sem veiculo; agora encerra e libera o radio
                g_onACallout = false;
                g_calloutReached = false;
                g_spawnedCriminals = false;
                g_calloutEndGraceMs = 0;
                BottomMessage::AddMessage("Nenhum veiculo encontrado. Ocorrencia encerrada", 3500);
                return;
            }

            auto car = Vehicles::RegisterVehicle(carRef);
            if (!car) car = Vehicles::GetVehicle(carRef); // RegisterVehicle devolve NULL se ja registrado
            if (!car)
            {
                fileLog->Error("AbandonedCar: nao foi possivel registrar o carro ref=" + std::to_string(carRef));
                return;
            }

            // Nao e marcado como roubado: trata-se de um veiculo abandonado.
            car->originalDoc.isStolen = false;
            car->currentDoc.isStolen = false;

            car->ShowBlip(COLOR_CRIMINAL);

            // V224: NAO libera mais a referencia aqui. Liberado (REMOVE_REFERENCES) o carro virava "aleatorio" e o jogo
            // apagava na hora (fora da tela / parado) -> o jogador chegava e nao achava veiculo nenhum. Agora fica
            // preso ate o fim da ocorrencia (liberado em abandoned_car_watch -> onComplete).
            SET_CAR_ENGINE_OPERATION(carRef, false);

            // --- Encerramento da ocorrencia ---
            // Esta ocorrencia nao cria criminoso, e o laco de Callouts::Update so encerra quando existiu um
            // criminoso e depois nao sobra nenhum. Resultado: a ocorrencia nunca terminava e o radio nao
            // chamava mais nenhuma. Agora ela termina quando o carro some (guincho levou / foi apagado) ou
            // depois de 20 minutos.
            {
                int* elapsed = new int(0);
                ScriptTask* watch = new ScriptTask("abandoned_car_watch");
                watch->onBegin = []() {};
                watch->onExecute = [carRef, elapsed]() {
                    if (!Callouts::IsInCallout()) { delete elapsed; return SCRIPT_CANCEL; }
                    *elapsed += (menuSZK ? menuSZK->deltaTime : 50);
                    if (*elapsed < 8000) return SCRIPT_KEEP_GOING; // carencia logo apos criar o carro
                    auto v = Vehicles::GetVehicle(carRef);
                    bool gone = !v || !Vehicles::IsValid(v);
                    if (gone || *elapsed > 20 * 60 * 1000) { delete elapsed; return SCRIPT_SUCCESS; }
                    return SCRIPT_KEEP_GOING;
                };
                watch->onComplete = [carRef]() {
                    auto v = Vehicles::GetVehicle(carRef);
                    if (v && Vehicles::IsValid(v)) v->HideBlip();
                    if (CAR_DEFINED(carRef)) REMOVE_REFERENCES_TO_CAR(carRef);   // V224: solta o carro so no fim
                    g_onACallout = false;
                    g_calloutReached = false;
                    g_spawnedCriminals = false;
                    g_calloutEndGraceMs = 0;
                    BottomMessage::AddMessage("Ocorrencia encerrada", 3000);
                };
                watch->Start();
            }
        });
    };

    taskApproach->Start();
}
