#include "Ped.h"

#include "CleoFunctions.h"
#include "Pullover.h"
#include "Peds.h"
#include "BottomMessage.h"
#include "Vehicles.h"
#include "WorldWidgets.h"
#include "Criminals.h"
#include "AIController.h"
#include "InventoryItemManager.h"
#include "Checkpoint.h"
#include "FriskWindow.h"
#include "Names.h"
#include "Escort.h"
#include "Partners.h"
#include "DualPatrol.h"

Ped::Ped(int ref, void* ptr)
{
    this->ref = ref;
    this->ptr = ptr;

    wasAlive = ACTOR_HEALTH(ref) > 0;

    bool isMale = IS_CHAR_MALE(ref);
    auto currentYear = getCurrentYear();

    rg = randomRG();
    cpf = randomCPF();
    birthDate = randomBirthDate(1970, 2000);
    name = Names::GetName(isMale);

    catHab = randomCatHab();
    cnhExpireDate = gerarValidadeCNH(currentYear - 3, currentYear + 10);

    if(calculateProbability(0.10))
    {
        catHab = "";
    }

    TryInitializeInventory();

    flags.wantedByJustice = calculateProbability(CHANCE_BEEING_WANTED_BY_JUSTICE);

    if(flags.wantedByJustice)
    {
        flags.willSurrender = calculateProbability(0.40);
    } else {
        flags.willSurrender = true;
    }

    if(flags.willSurrender == false)
    {
        flags.willKillCops = calculateProbability(CHANCE_CRIMINAL_KILL_COPS);
    }

    UpdateSeatPosition();
}

Ped::~Ped()
{
    // Este objeto sera apagado: nenhuma lista pode continuar apontando para ele
    // (Criminals::CheckIfCriminalsAreValid lia ped->ref de ponteiro ja apagado = crash).
    Criminals::OnPedDestroyed(this);
    AIController::DetachPed(this);

    if(widgetOptions)
    {
        widgetOptions->Destroy();
        widgetOptions = nullptr;
    }
    RemoveWorldWidgetsForPed(ref);
}

void Ped::Update()
{
    auto pedPosition = GetPosition();
    auto playerPosition = *g_playerPosition;

    PerformAnims();

    if(flags.showBackCheckpoint)
    {
        auto checkpointPosition = GetPedPositionWithOffset(ref, CVector(0, -2, 0));;

        if(backCheckpoint == nullptr)
        {
            backCheckpoint = Checkpoints::CreateCheckpoint(checkpointPosition);
            backCheckpoint->onEnterCheckpoint = [this]() {
                OnEnterBackCheckpoint();
            };
        }

        if(backCheckpoint)
        {
            backCheckpoint->position = checkpointPosition;
            backCheckpoint->CheckEntered(playerPosition);
        }
    } else {
        if(backCheckpoint != nullptr)
        {
            Checkpoints::DestroyCheckpoint(backCheckpoint);
            backCheckpoint = nullptr;
        }
    }

    // Parceiros recrutados nao mostram widget de abordagem
    if (Partners::IsPartner(ref))
    {
        if (widgetOptions)
        {
            widgetOptions->SetVisible(false);
        }
        flags.showWidget = false;
    }
    else if(widgetOptions == nullptr)
    {
        auto widget = menuSZK->CreateWidget(
            200,
            200,
            100,
            modData->GetFileFromMenuSZK("assets/widget_background1.png"),
            modData->GetFile("assets/widgets/widget_pullover.png")
        );
        widget->SetVisible(false);

        WorldWidget w;
        w.widget = widget;
        w.attachToPed = ref;
        WorldWidgets.push_back(w);

        widget->onClick->Add([pedRef = this->ref]() {
            auto ped = Peds::GetPed(pedRef);
            if (!ped || !Peds::IsValid(ped) || !ACTOR_DEFINED(ped->ref))
                return;

            // Nunca abrir no proprio jogador
            int pa = GET_PLAYER_ACTOR(0);
            if (pedRef == pa || pedRef == GetPlayerActor())
                return;

            if (Partners::IsPartner(pedRef))
                return;

            if(Escort::IsPedBeeingCarried(ped))
            {
                Escort::OpenCarryingPedOptions(ped);
                return;
            }

            // Modo recrutar: menu so com Recrutar (nao o menu completo de abordagem)
            if (Partners::IsRecruitMode())
            {
                Partners::OpenRecruitPedMenu(ped);
                return;
            }

            Pullover::OpenPedMenu(ped);
        });

        widgetOptions = widget;
    }

    if(widgetOptions)
    {
        bool widgetVisible = false;

        // Nunca widget no proprio jogador
        const int playerActor = GET_PLAYER_ACTOR(0);
        const bool isPlayer = (ref == playerActor || ref == GetPlayerActor());

        if (!isPlayer && !Partners::IsPartner(ref) && distanceBetweenPoints(pedPosition, playerPosition) < 15.0f)
        {
            widgetVisible = flags.showWidget;
            // Modo recrutar: widgets nos outros NPCs (nao no player)
            if (Partners::IsRecruitMode())
                widgetVisible = true;
        }

        if (g_blockInteractions || Partners::IsPartner(ref) || isPlayer)
        {
            widgetVisible = false;
        }

        // V99: individuo ja colocado DENTRO da viatura (preso/escoltado e sentado no carro): sem widget de abordagem
        if (flags.beeingEscorted && IsInAnyCar())
            widgetVisible = false;

        widgetOptions->SetVisible(widgetVisible);
    }

    if(ACTOR_DEAD(ref) && wasAlive && CREATE_INJURED_PED)
    {
        wasAlive = false;
        flags.isInconcious = true;
        flags.isFleeing = false;
        // Mantem interacao no corpo se for criminoso
        if (Criminals::IsCriminal(this))
            flags.showWidget = true;

        if(CAR_DEFINED(vehicleOwned))
        {
            Vehicles::GetVehicle(vehicleOwned)->ValidateOwners();
        }

        if(CAR_DEFINED(previousVehicle))
        {
            Vehicles::GetVehicle(previousVehicle)->ValidateOwners();
        }

        auto ref = this->ref;

        WAIT(6000, [ref]() {

            if(ref == GetPlayerActor()) return;

            if(!ACTOR_DEFINED(ref)) return;

            auto ped = Peds::GetPed(ref);
            if (!ped || !Peds::IsValid(ped)) return;

            auto modelId = GET_ACTOR_MODEL(ref);
            auto position = ped->GetPosition();

            auto newPedRef = CREATE_ACTOR_PEDTYPE(PedType::CivMale, modelId, position.x, position.y, position.z);
            // O menu (onPedAdded) pode ja ter registrado o ped recem criado. Nesse caso RegisterPed
            // devolve NULL e antes o codigo abortava aqui, deixando um clone VIVO em pe ao lado do
            // corpo (o "ped morto que levanta"). Agora reaproveita o registro existente.
            auto newPed = Peds::RegisterPed(newPedRef);
            if (!newPed) newPed = Peds::GetPed(newPedRef);
            if (!newPed)
            {
                Peds::AddPed(newPedRef, GetPedFromRef(newPedRef));
                newPed = Peds::GetPed(newPedRef);
            }
            if (!newPed)
            {
                if (ACTOR_DEFINED(newPedRef)) DESTROY_ACTOR(newPedRef);
                return;
            }

            newPed->CopyFrom(*ped);

            if(Criminals::IsCriminal(ped))
            {
                Criminals::AddCriminal(newPed);
                Criminals::RemoveCriminal(ped);
            }

            newPed->flags.isInconcious = true;
            newPed->flags.keepDown = true;
            newPed->flags.keepDownTimer = 0;
            newPed->flags.hasSurrended = false;
            newPed->flags.isFleeing = false;
            // Inconsciente: sempre mostra o widget (como o mod original) para interagir
            newPed->flags.showWidget = true;
            newPed->flags.willSurrender = true;

            // Igual 1.1.0: UMA animacao de caido (mantem o ultimo frame), sem CLEAR e SEM congelar
            // a posicao (congelar no ar fazia o ped flutuar; assim a gravidade o deixa no chao).
            LOAD_ANIMATION("CRACK");
            FREEZE_CHAR_POSITION(newPedRef, false);
            CLEAR_ACTOR_TASK(newPedRef); // evita task de "levantar" do jogo
            PERFORM_ANIMATION_AS_ACTOR(newPedRef, "crckdeth2", "CRACK", 10.0f, 0, 0, 0, 1, -1);

            DESTROY_ACTOR(ref);
            Peds::RemovePed(ref);

            if (newPed->ptr)
            {
                auto cped = (CPed*)newPed->ptr;
                if (cped && cped->m_matrix)
                    cped->m_matrix->at = CVector(position.x, position.y, position.z - 0.3f);
            }

            // Reaplica a anim logo em seguida (o jogo costuma cancelar no primeiro frame)
            int newRef = newPedRef;
            WAIT(100, [newRef]() {
                if (!ACTOR_DEFINED(newRef)) return;
                if (!ACTOR_PERFORMING_ANIMATION(newRef, "crckdeth2")) {
                    LOAD_ANIMATION("CRACK");
                    PERFORM_ANIMATION_AS_ACTOR(newRef, "crckdeth2", "CRACK", 10.0f, 0, 0, 0, 1, -1);
                }
            });
            WAIT(400, [newRef]() {
                if (!ACTOR_DEFINED(newRef)) return;
                if (!ACTOR_PERFORMING_ANIMATION(newRef, "crckdeth2")) {
                    LOAD_ANIMATION("CRACK");
                    PERFORM_ANIMATION_AS_ACTOR(newRef, "crckdeth2", "CRACK", 10.0f, 0, 0, 0, 1, -1);
                }
            });
        });
    }

    // Mantem o ped inconsciente no chao (como 1.1.0): nao deixa levantar sozinho.
    // Reaplica anim periodicamente (o jogo/outros mods cancelam a task). Intervalo curto para nao ficar em pe.
    if (flags.keepDown && flags.isInconcious && !flags.isBeingTreated && !flags.isRescuePatient
        && ACTOR_DEFINED(ref) && !ACTOR_DEAD(ref) && ref != GetPlayerActor())
    {
        flags.keepDownTimer += g_deltaTime;
        // Confere a cada ~400ms e so reaplica se a anim sumiu (evita ficar em pe por 1-2s)
        if (flags.keepDownTimer >= 400)
        {
            flags.keepDownTimer = 0;
            if (!IsInAnyCar() && !Escort::IsPedBeeingCarried(this)
                && !ACTOR_PERFORMING_ANIMATION(ref, "crckdeth2"))
            {
                LOAD_ANIMATION("CRACK");
                PERFORM_ANIMATION_AS_ACTOR(ref, "crckdeth2", "CRACK", 10.0f, 0, 0, 0, 1, -1);
            }
        }
    }

    if(isLeavingCar)
    {
        bool isIn = IsInAnyCar();

        if(!isIn)
        {
            isLeavingCar = false;
            menuSZK->AddLogMessage("~y~Ped left the vehicle");

            // Algemado: fica parado na posicao com mao pra tras (bomber), sem andar
            if (flags.isHandcuffed && ACTOR_DEFINED(ref))
            {
                try {
                    CLEAR_ACTOR_TASK(ref);
                    flags.isFleeing = false;
                    SetAnim("bomber", "PED");
                    FREEZE_CHAR_POSITION(ref, true);
                } catch (...) {}
            }

            g_onPedLeaveVehicle.Emit(ref);
        }
    }

    if(isEnteringCar)
    {
        bool isIn = IsInAnyCar();

        if(isIn)
        {
            isEnteringCar = false;
            menuSZK->AddLogMessage("~y~Ped entered the vehicle");

            g_onPedEnterVehicle.Emit(ref);
        }
    }

    // FIX: NAO cancelar isFleeing por causa da animação atual.
    // Antes, se o ped ainda tinha handsup/IDLE_stance, a fuga era cancelada no mesmo frame
    // e ele ficava rendido mesmo com a mensagem "correu" aparecendo.

    // Rendicao pendente (apos dano): espera o tempo minimo e o ped estar de pe
    if (flags.pendingSurrenderMs > 0 && !flags.isHandcuffed && !flags.isInconcious)
    {
        int dtp = menuSZK ? g_deltaTime : 16;
        flags.pendingSurrenderWaitedMs += dtp;
        if (ACTOR_DEAD(ref) || ACTOR_HEALTH(ref) <= 0 || IsInAnyCar())
        {
            flags.pendingSurrenderMs = 0;
        }
        else
        {
            flags.pendingSurrenderMs -= dtp;
            if (flags.pendingSurrenderMs <= 0)
            {
                // caido / levantando: continua esperando (maximo 10 s)
                static const char* downAnims[] = { "KO_skid_front", "KO_skid_back", "KO_shot_front", "KO_shot_face",
                    "KO_shot_stom", "KO_spin_L", "KO_spin_R", "FLOOR_hit", "FLOOR_hit_f", "getup", "getup_front",
                    "BIKE_fall_off", "SHOT_partial", "crckdeth1", "crckdeth2" };
                bool down = false;
                for (auto a : downAnims)
                    if (ACTOR_PERFORMING_ANIMATION(ref, a)) { down = true; break; }
                if (down && flags.pendingSurrenderWaitedMs < 10000)
                {
                    flags.pendingSurrenderMs = 300;
                }
                else
                {
                    flags.pendingSurrenderMs = 0;
                    flags.isFleeing = false;
                    flags.hasSurrended = true;
                    flags.showWidget = true;
                    CLEAR_ACTOR_TASK(ref);
                    SetCanDoHandsup();
                    ShowBlip(COLOR_CRIMINAL);
                    Criminals::AddCriminal(this);
                    RUNSTOP_MSG("t_suspect_surrendered", 3000);
                }
            }
        }
    }

    // Dano enquanto foge: qualquer dano faz parar e se render.
    // EXCECAO: armado hostil (willKillCops) nao rende por dano.
    // Em perseguicao isFleeing=true com willSurrender=false — dano ainda rende.
    if (flags.isFleeing && !flags.isHandcuffed && !flags.isInconcious
        && !flags.willKillCops)
    {
        // Morto = nao se rende, deixa o fluxo normal de morte
        if (ACTOR_DEAD(ref) || ACTOR_HEALTH(ref) <= 0)
        {
            flags.isFleeing = false;
        }
        else
        {
            float hp = (float)ACTOR_HEALTH(ref);

            // Batida/queda (ex.: moto): o dano da propria queda nao rende.
            // Dentro do veiculo o dano so acompanha a vida; ao cair/descer, mais 3s de tolerancia.
            // So o dano causado DEPOIS disso (tiro, soco...) rende.
            bool damageIgnored = false;
            if (IsInAnyCar())
            {
                flags.damageGraceMs = 3000;
                damageIgnored = true;
            }
            else if (flags.damageGraceMs > 0)
            {
                flags.damageGraceMs -= (menuSZK ? g_deltaTime : 16);
                if (flags.damageGraceMs < 0) flags.damageGraceMs = 0;
                damageIgnored = true;
            }

            if (damageIgnored)
            {
                flags.healthWhenStartedFleeing = hp;
            }
            else if (flags.healthWhenStartedFleeing <= 0.0f)
                flags.healthWhenStartedFleeing = hp;
            else if (hp + 0.5f < flags.healthWhenStartedFleeing)
            {
                // Dano: para de correr e fica parado; so se rende depois de 1-2 s e depois de levantar
                // (atropelado nao se rende na hora).
                flags.healthWhenStartedFleeing = hp;
                flags.isFleeing = false;
                flags.pendingSurrenderMs = getRandomNumber(1000, 2000);
                flags.pendingSurrenderWaitedMs = 0;
                CLEAR_ACTOR_TASK(ref);
            }
            else
            {
                if (hp > flags.healthWhenStartedFleeing)
                    flags.healthWhenStartedFleeing = hp;
            }
        }
    }

    if(flags.isInconcious || flags.isFleeing)
    {
        auto distanceFromPlayer = distanceBetweenPoints(pedPosition, playerPosition);

        // Sumir longe do player (fuga / inconsciente / ocorrencia)
        // V198: criminoso (fugindo / inconsciente) NAO some por distancia
        if(false && distanceFromPlayer > 350.0f)
        {
            QueueDestroy();
            return;
        }
    }
}

void Ped::SetCanDoHandsup()
{
    SetAnim("handsup", "PED");

    PerformAnims();
}

void Ped::PerformAnims()
{
    if(isLeavingCar) return;
    if(isEnteringCar) return;

    if(flags.isInconcious) return;

    if(currentAnim.length() == 0) return;

    if(!IsPerformingAnimation(currentAnim))
    {
        CLEAR_ACTOR_TASK(ref);
        // IDLE_stance precisa de loop=1 para ficar na postura parada natural
        bool isIdleStance = (currentAnim == "IDLE_stance" || currentAnim == "idle_stance"
                          || currentAnim == "IDLE_armed" || currentAnim == "idle_armed");
        if (isIdleStance)
            PERFORM_ANIMATION_AS_ACTOR(ref, currentAnim.c_str(), currentAnimGroup.c_str(), 4.0f, 1, 0, 0, 0, -1);
        else
            PERFORM_ANIMATION_AS_ACTOR(ref, currentAnim.c_str(), currentAnimGroup.c_str(), 4.0f, 0, 0, 0, 1, -1);
    }
}

bool Ped::IsPerformingAnimation(const std::string& animName)
{
    return ACTOR_PERFORMING_ANIMATION(ref, animName.c_str());
}

void Ped::ShowBlip(CRGBA color)
{
    flags.showBlip = true;
    flags.blipColor = color;
}

void Ped::HideBlip()
{
    flags.showBlip = false;
}

CVector Ped::GetPosition()
{
    if (ref <= 0 || !ACTOR_DEFINED(ref))
        return CVector(0, 0, 0);
    return GetPedPosition(ref);
}

void Ped::SetPosition(CVector position)
{
    auto cped = (CPed*)ptr;
    auto matrix = SZK_GetMatrix(cped);

    matrix->pos = position;
}

bool Ped::IsInAnyCar()
{
    if (ref <= 0 || !ACTOR_DEFINED(ref))
        return false;
    return IS_CHAR_IN_ANY_CAR(ref);
}

int Ped::GetCurrentCar()
{
    return GetVehiclePedIsUsing(ref);
}

bool Ped::IsDriver()
{
    auto car = GetCurrentCar();

    if(car < 0) return false;

    return GET_DRIVER_OF_CAR(car) == ref;
}

void Ped::LeaveCar()
{
    if(!IsInAnyCar()) return;
    if (!ACTOR_DEFINED(ref)) return;

    UpdateSeatPosition();
    isLeavingCar = true;

    CLEAR_ACTOR_TASK(ref);

    if (!ACTOR_DEFINED(ref)) return;
    EXIT_CAR_AS_ACTOR(ref);
}

void Ped::UpdateSeatPosition()
{
    previousVehicle = -1;

    if(!IsInAnyCar())
    {
        prevSeatId = -1;
        return;
    } 

    auto carRef = GetCurrentCar();

    previousVehicle = carRef;
    prevSeatId = Vehicle::GetCurrentSeatOfPed(carRef, ref);
}

void Ped::EnterVehicle(int vehicleRef, int seatId)
{
    previousVehicle = vehicleRef;
    prevSeatId = seatId;

    if(!CAR_DEFINED(vehicleRef)) return;

    if(IsInAnyCar())
    {
        menuSZK->AddLogMessage("~r~cant enter vehicle: already in one");
        return;
    }

    if(seatId < 0)
    {
        menuSZK->AddLogMessage("~r~cant enter vehicle: seat is NONE");
        return;
    }

    ClearAnim();
    CLEAR_ACTOR_TASK(ref);

    isEnteringCar = true;

    auto ped = this;
    auto vehicle = Vehicles::GetVehicle(vehicleRef);
    if(!vehicle) { isEnteringCar = false; return; } // veiculo nao registrado / removido
    auto vehiclePos = vehicle->GetPosition();

    TASK_GO_STRAIGHT_TO_COORD(ref, vehiclePos.x, vehiclePos.y, vehiclePos.z, 6, -1);

    CleoFunctions::AddWaitForFunction("fn", [ped, vehicle]() {
        if(!Peds::IsValid(ped)) return true;
        if(!Vehicles::IsValid(vehicle)) return true;

        auto distance = distanceBetweenPoints(ped->GetPosition(), vehicle->GetPosition());

        if(distance < 10) return true;

        return false;
    }, [ped, vehicle, seatId]() {
        if(!Peds::IsValid(ped)) return;
        if(!Vehicles::IsValid(vehicle)) return;

        SET_CHAR_STAY_IN_CAR_WHEN_JACKED(ped->ref, true);
        
        if(seatId == 0)
        {
            ENTER_CAR_AS_DRIVER_AS_ACTOR(ped->ref, vehicle->ref, 10000);
        } else if(seatId >= 1)
        {
            ACTOR_ENTER_CAR_PASSENGER_SEAT(ped->ref, vehicle->ref, 10000, seatId - 1);
        }
    });
}

void Ped::EnterPreviousVehicle()
{
    menuSZK->AddLogMessage("enter previous vehicle");

    auto vehicle = Vehicles::GetVehicle(previousVehicle);
    if(!vehicle)
    {
        menuSZK->AddLogMessage("~r~no valid vehicle");
        return;
    }

    vehicle->ValidateOwners();

    int seatId;

    if(!vehicle->GetSeatThatPedBelongs(ref, seatId))
    {
        menuSZK->AddLogMessage("~r~ped does not belong to vehicle");
        return;
    }

    EnterVehicle(previousVehicle, seatId);
}

void Ped::StartDrivingRandomly()
{
    if(!IsInAnyCar()) return;
    if(!IsDriver()) return;

    auto car = GetCurrentCar();

    REMOVE_REFERENCES_TO_CAR(car);
    SET_CAR_ENGINE_OPERATION(car, true);
    SET_CAR_TRAFFIC_BEHAVIOUR(car, DrivingMode::StopForCars);
    SET_CAR_TO_PSYCHO_DRIVER(car);
    SET_CAR_MAX_SPEED(car, 20.0f);
}

void Ped::SetAnim(std::string anim, std::string animGroup)
{
    currentAnim = anim;
    currentAnimGroup = animGroup;
}

void Ped::ClearAnim()
{
    currentAnim = "";
    currentAnimGroup = "";
    ClearPedAnimations(ref);
}

void Ped::InitializeOnVehicle(int vehicleRef)
{
    auto vehicle = Vehicles::GetVehicle(vehicleRef);

    if(IsVehicleIrregular(vehicle))
    {
        auto occupants = vehicle->GetCurrentOccupants();

        // chance_of_suspect_running_away_when_vehicle_is_irregular = chance de FUGIR
        // willSurrender=true para; false = foge. Estava invertido (roll de fuga setava willSurrender=true).
        float fc = CHANCE_FLEE_WHEN_IRREGULAR;
        if (fc < 0.0f) fc = 0.0f;
        if (fc > 1.0f) fc = 1.0f;
        bool willFlee = (fc >= 0.999f) ? true : (fc <= 0.001f ? false : calculateProbability(fc));
        bool willSurrender = !willFlee;
        bool willKillCops = false;

        if(!willSurrender)
        {
            willKillCops = calculateProbability(CHANCE_CRIMINAL_KILL_COPS);
        }

        for(auto pedRef : occupants)
        {
            auto ped = Peds::GetPed(pedRef);
            if(!ped) continue;

            ped->flags.willSurrender = willSurrender;
            ped->flags.willKillCops = willKillCops;
        }
    }

    // if(menuSZK->debug->enabled)
    // {
    //     if(flags.willSurrender == false && flags.showBlip == false)
    //     {
    //         ShowBlip(CRGBA(80, 0, 0));
    //     }
    // }
}

void Ped::CopyFrom(const Ped& other)
{
    int oldRef = ref;
    void* oldPtr = ptr;

    *this = other; // reutiliza o operador=

    ref = oldRef;
    ptr = oldPtr;
    widgetOptions = nullptr;

    if (vehicleOwned > 0)
    {
        auto vehicle = Vehicles::GetVehicle(vehicleOwned);

        if (!vehicle)
            return;

        // 🚮 Remove o ped antigo da lista de passageiros (se existir)
        auto& passengers = vehicle->ownerPassengers;
        passengers.erase(
            std::remove(passengers.begin(), passengers.end(), oldRef),
            passengers.end()
        );

        // 🚗 Atualiza o novo dono conforme a posição no veículo
        if (prevSeatId == 0)
        {
            vehicle->ownerDriver = ref;
        }
        else if (prevSeatId > 0)
        {
            passengers.push_back(ref);
        }
    }
}

void Ped::Reanimate()
{
    ClearAnim();
    flags.isInconcious = false;
    flags.keepDown = false;
    flags.isBeingTreated = false;
    flags.isFleeing = false;
    // Volta a ficar CONSCIENTE e "vivo" para o detector de morte: o clone caido herdava wasAlive=false e,
    // na segunda morte, o ped nunca virava inconsciente (ficava como vivo, so que morto no chao).
    wasAlive = !(ACTOR_DEFINED(ref) && ACTOR_DEAD(ref));
    if (ACTOR_DEFINED(ref))
        FREEZE_CHAR_POSITION(ref, false);
    
    if(Criminals::IsCriminal(this))
    {
        // Apos reanimar: so se rende, nunca foge / atira
        flags.hasSurrended = true;
        flags.isFleeing = false;
        flags.willSurrender = true;
        flags.willKillCops = false;
        flags.showWidget = true; // icone da mao apos reanimar
        if (ACTOR_DEFINED(ref))
        {
            CLEAR_ACTOR_TASK(ref);
            FREEZE_CHAR_POSITION(ref, false);
        }
        SetCanDoHandsup();
        ShowBlip(COLOR_CRIMINAL);
    }
    else if (flags.isRescuePatient)
    {
        flags.showWidget = true;
        ShowBlip(CRGBA(50, 200, 50));
        ClearAnim();
        // Nao morre de novo por explosao/fogo; fica em pe normal (sem maos pra cima)
        if (ACTOR_DEFINED(ref))
        {
            // Vida alta pra nao morrer de novo com explosao/fogo do carro
            SET_ACTOR_HEALTH(ref, 1000.0f);
            FREEZE_CHAR_POSITION(ref, false);
            CLEAR_ACTOR_TASK(ref);
            SetAnim("", "");
        }
    }
    else {
        HideBlip();
        flags.showWidget = false;

        REMOVE_REFERENCES_TO_ACTOR(ref);
    }
}

void Ped::DestroyImmediate()
{
    if(!ACTOR_DEFINED(ref)) return;

    DESTROY_ACTOR(ref);
    Peds::RemovePed(ref);
}

void Ped::QueueDestroy()
{
    QueueDestroyPed(ref);
}

bool Ped::IsDeadOrInconcious()
{
    if(!ACTOR_DEFINED(ref)) return true;
    if(ACTOR_DEAD(ref)) return true;
    if(flags.isInconcious) return true;
    return false;
}

void Ped::TryInitializeInventory()
{
    if(inventory.HasInitialized()) return;

    inventory.MarkAsInitialized();

    for(const auto& pair : InventoryItemManager::itemDefinitions)
    {
        auto id = pair.first;
        auto def = pair.second;

        if(!ItemDefinitionContainFlag(*def, "can_spawn_on_any_ped"))
            continue;
    
        if(calculateProbability(def->chance))
        {
            auto amount = getRandomNumber(1, def->maxAmount);

            inventory.AddItem(id, amount);
        }
    }
}

void Ped::OnEnterBackCheckpoint()
{
    menuSZK->AddLogMessage("entrou no checkpoint");

    flags.showBackCheckpoint = false;

    if(flags.canShowFriskMenu)
    {
        auto playerActor = GetPlayerActor();

        // Parceiros saem do grupo para NAO teleportar junto
        for (auto* partner : Partners::GetPartners())
        {
            if (!partner || !Peds::IsValid(partner) || !ACTOR_DEFINED(partner->ref))
                continue;
            REMOVE_ACTOR_FROM_GROUP(partner->ref);
            Partners::SuspendAutoFollow(partner->ref, 12000);
        }

        Partners::OnFriskStarted(0, ref);

        WAIT(100, [this, playerActor]() {
            if (!ACTOR_DEFINED(ref) || !ACTOR_DEFINED(playerActor))
                return;
            auto heading = GET_CHAR_HEADING(ref);
            auto newPos = GetPedPositionWithOffset(ref, CVector(0, -1, 0));
            newPos.z -= 1.0f;
            SET_CHAR_COORDINATES(playerActor, newPos.x, newPos.y, newPos.z);
            SET_CHAR_HEADING(playerActor, heading);
            FREEZE_CHAR_POSITION(playerActor, true);
            PERFORM_ANIMATION_AS_ACTOR(playerActor, "hndshkfa_swt", "gangs", 2.0f, 0, 0, 0, 0, -1);
            FriskWindow::TakeWeaponFromHand(this);   // arma sai da mao do NPC ja no comeco da revista
        });

        WAIT(3000, [this, playerActor]() {
            if (ACTOR_DEFINED(playerActor))
                FREEZE_CHAR_POSITION(playerActor, false);
            if (Peds::IsValid(this) && ACTOR_DEFINED(ref))
                FriskWindow::OpenForPed(this);
            WAIT(500, []() {
                auto playerActor = GET_PLAYER_ACTOR(0);
                auto playerGroup = GET_PLAYER_GROUP(0);
                for (auto* partner : Partners::GetPartners())
                {
                    if (!partner || !Peds::IsValid(partner) || !ACTOR_DEFINED(partner->ref))
                        continue;
                    if (IS_CHAR_IN_ANY_CAR(partner->ref))
                        continue;
                    PUT_ACTOR_IN_GROUP_AS_LEADER(partner->ref, playerActor);
                    PUT_ACTOR_IN_GROUP(playerGroup, partner->ref);
                }
            });
        });

        return;
    }
}