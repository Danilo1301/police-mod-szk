#pragma once
#include <unistd.h>
#include <stdint.h>
#include <stddef.h>

#include "pch.h"

// ---------------------------------------------------------------------------
// Execucao de opcodes: 32 bits usa o SAUtils (CLEO); 64 bits usa o chamador
// nativo (mesmo do PoliceMod 64), pois nao existe CLEO/SAUtils.ScriptCommand.
// As funcoes deste arquivo (LOAD_MODEL, etc.) continuam iguais nas duas builds.
// ---------------------------------------------------------------------------
#ifdef AML64
#include "OpcodeCaller_fixed.h"

inline bool SZK_CommandByID0(uint16_t opcode)
{
    OpcodeCaller::Reset();
    memcpy(OpcodeCaller::g_ScriptBuffer, &opcode, sizeof(opcode));
    OpcodeCaller::g_nBufferPos = 2;
    OpcodeCaller::ExecuteScriptBuf();
    return OpcodeCaller::g_Script.m_bCondResult;
}

template <typename... Args>
inline int SZK_ScriptCommand(const SCRIPT_COMMAND* cmd, Args... args)
{
    if constexpr (sizeof...(Args) == 0) { return SZK_CommandByID0(cmd->opCode) ? 1 : 0; }
    else { return CommandByID(cmd->opCode, args...) ? 1 : 0; }
}
#else
template <typename... Args>
inline int SZK_ScriptCommand(const SCRIPT_COMMAND* cmd, Args... args)
{
    return sautils->ScriptCommand(cmd, args...);
}
#endif

enum WAIT_FN_STATE {
    WAIT_FN_NONE,
    WAIT_FN_COMPLETED,
    WAIT_FN_CANCELLED
};

struct WaitFunction {
    int timePassed = 0;
    int time = 0;
    std::string name = "function";
    WAIT_FN_STATE state = WAIT_FN_STATE::WAIT_FN_NONE;
    std::function<void()> onComplete;
    std::function<void()> onCancel;
    
    bool isTestFunction = false;
    std::function<bool()> testFn;

    bool isConditionFunction = false;
    std::function<void(std::function<void()>, std::function<void()>)> conditionFn;
};

enum class PedType : int
{
    Player1       = 0,
    Player2       = 1,
    PlayerNetwork = 2,
    PlayerUnused  = 3,
    CivMale       = 4,
    CivFemale     = 5,
    Cop           = 6,
    Gang1         = 7,
    Gang2         = 8,
    Gang3         = 9,
    Gang4         = 10,
    Gang5         = 11,
    Gang6         = 12,
    Gang7         = 13,
    Gang8         = 14,
    Gang9         = 15,
    Gang10        = 16,
    Dealer        = 17,
    Emergency     = 18,
    Fireman       = 19,
    Criminal      = 20,
    Bum           = 21,
    Prostitute    = 22,
    Special       = 23,
    Mission1      = 24,
    Mission2      = 25,
    Mission3      = 26,
    Mission4      = 27,
    Mission5      = 28,
    Mission6      = 29,
    Mission7      = 30,
    Mission8      = 31
};

class CleoFunctions {
public:
    static void Update(int dt);

    static WaitFunction* AddWaitFunction(int time, std::function<void()> callback);
    static void RemoveWaitFunction(WaitFunction* waitFunction);

    static WaitFunction* AddWaitForFunction(std::string name, std::function<bool()> testFn, std::function<void()> callback);
    static WaitFunction* AddCondition(std::function<void(std::function<void()>, std::function<void()>)> fn, std::function<void()> onComplete, std::function<void()> onCancel);
};

// --------------------------------------------

template <typename... Args>
inline int CallScriptCommand(const SCRIPT_COMMAND* cmd, Args... args)
{
    return SZK_ScriptCommand(cmd, args...);
}

template <typename... Args>
inline int CallScriptCommand_NoLog(const SCRIPT_COMMAND* cmd, Args... args)
{
    return SZK_ScriptCommand(cmd, args...);
}

//0247: load_model 110
static DEFOPCODE(0247, LOAD_MODEL, i);
inline void LOAD_MODEL(int modelId)
{
    CallScriptCommand(&scm_LOAD_MODEL, modelId);
}

//01F5: $PLAYER_ACTOR = get_player_actor $PLAYER_CHAR 
static DEFOPCODE(01F5, GET_PLAYER_ACTOR, iv);
inline int GET_PLAYER_ACTOR(int player)
{
    int playerActor = 0;
    CallScriptCommand_NoLog(&scm_GET_PLAYER_ACTOR, 0, &playerActor);
    return playerActor;
}

//07AF: 6@ = player $PLAYER_CHAR group
static DEFOPCODE(07AF, GET_PLAYER_GROUP, iv);
inline int GET_PLAYER_GROUP(int player)
{
    int group = 0;
    SZK_ScriptCommand(&scm_GET_PLAYER_GROUP, player, &group);
    return group;
}

//0630: put_actor $PLAYER_ACTOR in_group 4@ as_leader
// 092B: get_group_member
static DEFOPCODE(092B, GET_GROUP_MEMBER, iiv);
inline int GET_GROUP_MEMBER(int group, int slot)
{
    int member = -1;
    SZK_ScriptCommand(&scm_GET_GROUP_MEMBER, group, slot, &member);
    return member;
}

static DEFOPCODE(0630, PUT_ACTOR_IN_GROUP_AS_LEADER, ii);
inline void PUT_ACTOR_IN_GROUP_AS_LEADER(int group, int _char)
{
    SZK_ScriptCommand(&scm_PUT_ACTOR_IN_GROUP_AS_LEADER, group, _char);
}

//0631: put_actor 4@ in_group 6@
static DEFOPCODE(0631, PUT_ACTOR_IN_GROUP, ii);
inline void PUT_ACTOR_IN_GROUP(int group, int _char)
{
    SZK_ScriptCommand(&scm_PUT_ACTOR_IN_GROUP, group, _char);
}

//06C9: remove_actor 3@ from_group
static DEFOPCODE(06C9, REMOVE_ACTOR_FROM_GROUP, i);
inline void REMOVE_ACTOR_FROM_GROUP(int _char)
{
    SZK_ScriptCommand(&scm_REMOVE_ACTOR_FROM_GROUP, _char);
}

//051A: is_actor_in_players_group
static DEFOPCODE(051A, IS_CHAR_IN_PLAYERS_GROUP, i);
inline bool IS_CHAR_IN_PLAYERS_GROUP(int _char)
{
    return CallScriptCommand(&scm_IS_CHAR_IN_PLAYERS_GROUP, _char);
}


//0457: player $PLAYER_CHAR aiming_at_actor 0@
static DEFOPCODE(0457, PLAYER_AIMING_AT_ACTOR, ii);
inline bool PLAYER_AIMING_AT_ACTOR(int player, int _char)
{
    bool result = CallScriptCommand_NoLog(&scm_PLAYER_AIMING_AT_ACTOR, player, _char);
    return result;
}

//02C1: store_to 127@ 128@ 129@ car_path_coords_closest_to 124@ 125@ 126@
static DEFOPCODE(02C1, GET_CLOSEST_CAR_NODE, fffvvv);
inline CVector GET_CLOSEST_CAR_NODE(float x, float y, float z)
{
    CVector result;
    CallScriptCommand_NoLog(&scm_GET_CLOSEST_CAR_NODE, x, y, z, &result.x, &result.y, &result.z);
    return result;
}

// 0683: attach_car 216@ to_car 196@ with_offset 0.0 -4.6 0.65 rotation 15.0 0.0 0.0 
static DEFOPCODE(0683, ATTACH_CAR_TO_CAR, iiffffff);
inline void ATTACH_CAR_TO_CAR(int car, int toCar, float offsetX, float offsetY, float offsetZ, float rotX, float rotY, float rotZ)
{
    CallScriptCommand(&scm_ATTACH_CAR_TO_CAR, car, toCar, offsetX, offsetY, offsetZ, rotX, rotY, rotZ);
}

// Garante que o modelo esta mesmo na memoria antes de criar ped/carro (clump NULL = crash no CCivilianPed)
inline bool SZK_EnsureModelReady(int modelId);
inline bool CAR_DEFINED(int car);

//00A5: 6@ = create_car #COPCARLA at 3@ 4@ 5@
static DEFOPCODE(00A5, CREATE_CAR_AT, ifffv);
inline int CREATE_CAR_AT(int modelId, float x, float y, float z)
{
    if (!SZK_EnsureModelReady(modelId)) return -1;
    int car = 0;
    CallScriptCommand(&scm_CREATE_CAR_AT, modelId, x, y, z, &car);
    return car;
}

//01C8: $P2 = create_actor_pedtype 23 model 280 in_car $POLICE_CAR passenger_seat 0 
static DEFOPCODE(01C8, CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT, iiiiv);
inline int CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT(int vehicle, PedType pedType, int modelId, int seatId)
{
    if (!CAR_DEFINED(vehicle) || !SZK_EnsureModelReady(modelId)) return -1;
    int ped = 0;
    CallScriptCommand(&scm_CREATE_ACTOR_PEDTYPE_IN_CAR_PASSENGER_SEAT, vehicle, (int)pedType, modelId, seatId, &ped);
    return ped;
}

//02D4: car 3@ turn_off_engine 
static DEFOPCODE(02D4, CAR_TURN_OFF_ENGINE, i);
inline void CAR_TURN_OFF_ENGINE(int car)
{
    CallScriptCommand(&scm_CAR_TURN_OFF_ENGINE, car);
}

//02C0: store_to 3@ 4@ 5@ ped_path_coords_closest_to 0@ 1@ 2@
static DEFOPCODE(02C0, STORE_PED_PATH_COORDS_CLOSEST_TO, fffvvv);
inline CVector STORE_PED_PATH_COORDS_CLOSEST_TO(float x, float y, float z)
{
    CVector result = CVector(0, 0, 0);
    CallScriptCommand(&scm_STORE_PED_PATH_COORDS_CLOSEST_TO, x, y, z, &result.x, &result.y, &result.z);
    return result;
}

static DEFOPCODE(0129, CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT, iiiv); //0129: 10@ = create_actor_pedtype 23 model #LAPD1 in_car 6@ driverseat
inline int CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT(int car, PedType pedType, int modelId)
{
    if (!CAR_DEFINED(car) || !SZK_EnsureModelReady(modelId)) return -1;
    int _char = 0;
    CallScriptCommand(&scm_CREATE_ACTOR_PEDTYPE_IN_CAR_DRIVERSEAT, car, (int)pedType, modelId, &_char);
    return _char;
}

//009B: destroy_actor 4@ 
static DEFOPCODE(009B, DESTROY_ACTOR, i);
inline void DESTROY_ACTOR(int actor)
{
    CallScriptCommand(&scm_DESTROY_ACTOR, actor);
}

//00A6: destroy_car 7@
static DEFOPCODE(00A6, DESTROY_CAR, i);
inline void DESTROY_CAR(int car)
{
    SZK_ScriptCommand(&scm_DESTROY_CAR, car);
}

//0186: $60 = create_marker_above_car $59 
static DEFOPCODE(0186, ADD_BLIP_FOR_CAR, iv);
inline int ADD_BLIP_FOR_CAR(int car)
{
    int blip = 0;
    CallScriptCommand(&scm_ADD_BLIP_FOR_CAR, car, &blip);
    return blip;
}

//0165: set_marker 9@ color_to 2
static DEFOPCODE(0165, SET_MARKER_COLOR_TO, ii);
inline void SET_MARKER_COLOR_TO(int blip, int color)
{
    SZK_ScriptCommand(&scm_SET_MARKER_COLOR_TO, blip, color);
}

// 044B: actor %1d male
static DEFOPCODE(044B, ACTOR_MALE, i);
inline bool ACTOR_MALE(int actor)
{
    return CallScriptCommand_NoLog(&scm_ACTOR_MALE, actor);
}

// 044C: actor %1d driving
static DEFOPCODE(044C, ACTOR_DRIVING, i);
inline bool ACTOR_DRIVING(int actor)
{
    return CallScriptCommand_NoLog(&scm_ACTOR_DRIVING, actor);
}

//01B2: give_actor 3@ weapon 22 ammo 10000
static DEFOPCODE(01B2, GIVE_ACTOR_WEAPON, iii);
inline bool ACTOR_DEFINED(int actor);
inline void GIVE_ACTOR_WEAPON(int _char, int weaponType, int ammo)
{
    // V196: ped invalido (-1 / removido) chegava aqui e o CPed::GiveWeapon quebrava com this = NULL (crash ao chamar o IML)
    if (_char <= 0 || !ACTOR_DEFINED(_char)) return;
    CallScriptCommand(&scm_GIVE_ACTOR_WEAPON, _char, weaponType, ammo);
}

// 01B9: set_actor armed_weapon_to
static DEFOPCODE(01B9, SET_CURRENT_ACTOR_WEAPON, ii);
inline void SET_CURRENT_ACTOR_WEAPON(int _char, int weaponType)
{
    if (_char <= 0 || !ACTOR_DEFINED(_char)) return;   // V196
    CallScriptCommand(&scm_SET_CURRENT_ACTOR_WEAPON, _char, weaponType);
}

// 02E3: car %1d speed
static DEFOPCODE(02E3, CAR_SPEED, iv);
inline float CAR_SPEED(int vehicle)
{
    float speed = 0.0f;
    CallScriptCommand_NoLog(&scm_CAR_SPEED, vehicle, &speed);
    return speed;
}

// 0227: 5@ = car 23@ health 
static DEFOPCODE(0227, GET_CAR_HEALTH, iv);
inline int GET_CAR_HEALTH(int vehicle)
{
    int result = 0;
    CallScriptCommand_NoLog(&scm_GET_CAR_HEALTH, vehicle, &result);
    return result;
}

// 0224: set_car $2868 health_to 1000 
static DEFOPCODE(0224, SET_CAR_HEALTH, ii);
inline void SET_CAR_HEALTH(int vehicle, int health)
{
    CallScriptCommand(&scm_SET_CAR_HEALTH, vehicle, health);
}

// 020B: explode_car
static DEFOPCODE(020B, EXPLODE_CAR, i);
inline void EXPLODE_CAR(int vehicle)
{
    CallScriptCommand(&scm_EXPLODE_CAR, vehicle);
}


// 01BD: put_car_at %1d x %2f y %3f z %4f
static DEFOPCODE(01BD, PUT_CAR_AT, ifff);
inline void PUT_CAR_AT(int vehicle, float x, float y, float z)
{
    CallScriptCommand(&scm_PUT_CAR_AT, vehicle, x, y, z);
}

// 0174: get_car_z_angle
static DEFOPCODE(0174, GET_CAR_Z_ANGLE, iv);
inline float GET_CAR_Z_ANGLE(int vehicle)
{
    float result;
    CallScriptCommand(&scm_GET_CAR_Z_ANGLE, vehicle, &result);
    return result;
}

// 0175: set_car_z_angle %1d to %2f
static DEFOPCODE(0175, SET_CAR_Z_ANGLE, if);
inline void SET_CAR_Z_ANGLE(int vehicle, float heading)
{
    CallScriptCommand(&scm_SET_CAR_Z_ANGLE, vehicle, heading);
}

// 0173
static DEFOPCODE(0173, SET_CHAR_HEADING, if);
inline void SET_CHAR_HEADING(int handle, float heading)
{
    CallScriptCommand(&scm_SET_CHAR_HEADING, handle, heading);
}

// 0172
static DEFOPCODE(0172, GET_CHAR_HEADING, iv);
inline float GET_CHAR_HEADING(int handle)
{
    float result;
    CallScriptCommand(&scm_GET_CHAR_HEADING, handle, &result);
    return result;
}

// 017A: set_car_immunities %1d BP %2d FP %3d EP %4d CP %5d MP %6d
static DEFOPCODE(017A, SET_CAR_IMMUNITIES, iiiiii);
inline void SET_CAR_IMMUNITIES(int vehicle, bool BP, bool FP, bool EP, bool CP, bool MP)
{
    CallScriptCommand(&scm_SET_CAR_IMMUNITIES, vehicle, BP ? 1 : 0, FP ? 1 : 0, EP ? 1 : 0, CP ? 1 : 0, MP ? 1 : 0);
}

// 03AC: load_requested_models
static DEFOPCODE(03AC, LOAD_REQUESTED_MODELS, );
inline void LOAD_REQUESTED_MODELS()
{
    CallScriptCommand(&scm_LOAD_REQUESTED_MODELS);
}

// 038B: load_requested_anims
static DEFOPCODE(038B, LOAD_REQUESTED_ANIMS, );
inline void LOAD_REQUESTED_ANIMS()
{
    CallScriptCommand(&scm_LOAD_REQUESTED_ANIMS);
}

// 0247: request_model %1d
static DEFOPCODE(0247, REQUEST_MODEL, i);
inline void REQUEST_MODEL(int modelId)
{
    CallScriptCommand(&scm_REQUEST_MODEL, modelId);
}

// 0249: release_model %1d
static DEFOPCODE(0249, RELEASE_MODEL, i);
inline void RELEASE_MODEL(int modelId)
{
    CallScriptCommand(&scm_RELEASE_MODEL, modelId);
}

//09C7: change_player 0 model_to 280
static DEFOPCODE(09C7, CHANGE_PLAYER_MODEL_TO, ii);
inline void CHANGE_PLAYER_MODEL_TO(int player, int modelId)
{
    CallScriptCommand(&scm_CHANGE_PLAYER_MODEL_TO, player, modelId);
}

//04EE: animation "GANGS" loaded 
static DEFOPCODE(04EE, HAS_ANIMATION_LOADED, s);
inline bool HAS_ANIMATION_LOADED(const char* animationFile)
{
    bool result = CallScriptCommand_NoLog(&scm_HAS_ANIMATION_LOADED, animationFile);
    return result;
}

//03A3
static DEFOPCODE(03A3, IS_CHAR_MALE, i);
inline bool IS_CHAR_MALE(int handle)
{
    bool result = CallScriptCommand_NoLog(&scm_IS_CHAR_MALE, handle);
    return result;
}

//04D7
static DEFOPCODE(04D7, FREEZE_CHAR_POSITION, ib);
inline void FREEZE_CHAR_POSITION(int handle, bool state)
{
    CallScriptCommand(&scm_FREEZE_CHAR_POSITION, handle, state);
}

// 02AC: set_car_proofs %1d BP %2d FP %3d EP %4d CP %5d MP %6d
// (opcode correto do GTA SA — o 017A de SET_CAR_IMMUNITIES acima NAO existe no SA e nao faz nada)
static DEFOPCODE(02AC, SET_CAR_PROOFS, iiiiii);
inline void SET_CAR_PROOFS(int vehicle, bool BP, bool FP, bool EP, bool CP, bool MP)
{
    CallScriptCommand(&scm_SET_CAR_PROOFS, vehicle, BP ? 1 : 0, FP ? 1 : 0, EP ? 1 : 0, CP ? 1 : 0, MP ? 1 : 0);
}

// 02AB: set_char_proofs (antes estava 02A9, que nao e o opcode de proofs)
static DEFOPCODE(02AB, SET_CHAR_PROOFS, iiiiii);
inline void SET_CHAR_PROOFS(int _char, bool bullet, bool fire, bool explosion, bool collision, bool melee)
{
    CallScriptCommand(&scm_SET_CHAR_PROOFS, _char, bullet ? 1 : 0, fire ? 1 : 0, explosion ? 1 : 0, collision ? 1 : 0, melee ? 1 : 0);
}

//0519: set_car %1d% frozen %2b%
static DEFOPCODE(0519, FREEZE_CAR_POSITION, ib);
inline void FREEZE_CAR_POSITION(int car, bool state)
{
    CallScriptCommand(&scm_FREEZE_CAR_POSITION, car, state);
}

//00A1
static DEFOPCODE(00A1, SET_CHAR_COORDINATES, ifff);
inline void SET_CHAR_COORDINATES(int handle, float x, float y, float z)
{
    CallScriptCommand(&scm_SET_CHAR_COORDINATES, handle, x, y, z);
}

//02CE: get_ground_z_for_3d_coord %1d% %2d% %3d% store_to %4d%
static DEFOPCODE(02CE, GET_GROUND_Z_FOR_3D_COORD, fffv);
inline float GET_GROUND_Z_FOR_3D_COORD(float x, float y, float z)
{
    float result = 0.0f;
    CallScriptCommand(&scm_GET_GROUND_Z_FOR_3D_COORD, x, y, z, &result);
    return result;
}

//04ED: load_animation "GANGS"
static DEFOPCODE(04ED, LOAD_ANIMATION, s);
inline void LOAD_ANIMATION(const char* animationFile)
{
    CallScriptCommand(&scm_LOAD_ANIMATION, animationFile);
}

//0256: player $PLAYER_CHAR defined 
static DEFOPCODE(0256, PLAYER_DEFINED, i);
inline bool PLAYER_DEFINED(int player)
{
    bool result = CallScriptCommand_NoLog(&scm_PLAYER_DEFINED, 0);
    return result;
}

// V224: handle (indice<<8 | id) com indice fora do pool fazia DOES_CHAR_EXIST / DOES_CAR_EXIST ler memoria invalida
// (crash SIGSEGV em ProcessCommands1300To1399, opcode 0x56D, ao entregar o criminoso). Valida antes de chamar o opcode.
inline bool SZK_HandleInPool(int handle, void** ppPool)
{
    if (handle <= 0) return false;
    int index = handle >> 8;
    int size = 0;
    // CPool::m_nSize: 64 bits = +0x10, 32 bits = +0x8 (V238: antes lia +16 nas duas; agora que o pool e achado, isso quebraria o 32 bits)
#if defined(__LP64__) || defined(__aarch64__)
    const size_t kSizeOff = 0x10;
#else
    const size_t kSizeOff = 0x8;
#endif
    if (ppPool && *ppPool) size = *(int*)((char*)(*ppPool) + kSizeOff);
    if (size <= 0 || size > 100000) size = 8192;                       // sem o pool: limite fixo seguro
    return index >= 0 && index < size;
}

static DEFOPCODE(056E, CAR_DEFINED, i); //056E: car 3@ defined
inline bool CAR_DEFINED(int car)
{
    if (!SZK_HandleInPool(car, g_ppVehiclePool)) return false;
    bool result = SZK_ScriptCommand(&scm_CAR_DEFINED, car);
    return result;
}

static DEFOPCODE(056D, ACTOR_DEFINED, i); //056D:   actor 0@ defined 
inline bool ACTOR_DEFINED(int actor)
{
    bool result = false;
    if (!SZK_HandleInPool(actor, g_ppPedPool)) return false;   // V224
    result = SZK_ScriptCommand(&scm_ACTOR_DEFINED, actor);
    return result;
}

// 0248: model %1d available
static DEFOPCODE(0248, HAS_MODEL_LOADED, i);
inline bool HAS_MODEL_LOADED(int modelId)
{
    return CallScriptCommand_NoLog(&scm_HAS_MODEL_LOADED, modelId);
}

inline bool SZK_EnsureModelReady(int modelId)
{
    if (modelId <= 0) return false;
    if (HAS_MODEL_LOADED(modelId)) return true;
    REQUEST_MODEL(modelId);
    LOAD_REQUESTED_MODELS();
    if (HAS_MODEL_LOADED(modelId)) return true;
    if (fileLog) fileLog->Error("SZK_EnsureModelReady: modelo " + std::to_string(modelId) + " nao carregou; criacao cancelada");
    return false;
}

// 02F6: actor %1d in_zone %2s
static DEFOPCODE(02F6, ACTOR_IN_ZONE, is);
inline bool ACTOR_IN_ZONE(int actor, const char* zoneName)
{
    return CallScriptCommand_NoLog(&scm_ACTOR_IN_ZONE, actor, zoneName);
}

// 0107: player %1d money += %2d
static DEFOPCODE(0107, ADD_PLAYER_MONEY, ii);
inline void ADD_PLAYER_MONEY(int player, int amount)
{
    CallScriptCommand(&scm_ADD_PLAYER_MONEY, player, amount);
}

// 0109: player %1d money = %2d
static DEFOPCODE(0109, SET_PLAYER_MONEY, ii);
inline void SET_PLAYER_MONEY(int player, int amount)
{
    CallScriptCommand(&scm_SET_PLAYER_MONEY, player, amount);
}

// 0108: player %1d money
static DEFOPCODE(0108, GET_PLAYER_MONEY, iI);
inline int GET_PLAYER_MONEY(int player)
{
    int money = 0;
    CallScriptCommand(&scm_GET_PLAYER_MONEY, player, &money);
    return money;
}

// 01C2: remove_references_to_actor %1d
static DEFOPCODE(01C2, REMOVE_REFERENCES_TO_ACTOR, i);
inline void REMOVE_REFERENCES_TO_ACTOR(int actor)
{
    CallScriptCommand(&scm_REMOVE_REFERENCES_TO_ACTOR, actor);
}

// 01C3: remove_references_to_car %1d
static DEFOPCODE(01C3, REMOVE_REFERENCES_TO_CAR, i);
inline void REMOVE_REFERENCES_TO_CAR(int vehicle)
{
    CallScriptCommand(&scm_REMOVE_REFERENCES_TO_CAR, vehicle);
}

static DEFOPCODE(01EA, CAR_MAX_PASSENGERS, iv); //01EA: 68@ = car 67@ max_passengers 
inline int CAR_MAX_PASSENGERS(int car)
{
    int maxPassengers = 0;
    if (car <= 0 || !CAR_DEFINED(car)) return 0;   // handle morto/invalido: nao chama o opcode
    CallScriptCommand_NoLog(&scm_CAR_MAX_PASSENGERS, car, &maxPassengers);
    return maxPassengers;
}

//0432: 19@ = get_actor_handle_from_car $47 passenger_seat 0 
static DEFOPCODE(0432, GET_ACTOR_HANDLE_FROM_CAR_PASSENGER_SEAT, iiv);
// ---------------------------------------------------------------------------------------------------------------------
// VERIFICACAO DO 0432 (crash ProcessCommands1000To1099 / opcode 0x432 ao parceiro entrar/fechar a porta).
// O jogo le m_apPassengers[banco] da viatura e converte o ponteiro em handle (CPools::GetPedRef). Se o ponteiro daquele banco
// nao for um ped valido do pool (banco fora da faixa, viatura em transicao, ponteiro velho), a conversao le fora do pool e o
// jogo cai com SIGSEGV. Antes de chamar o opcode conferimos: carro existe, banco 0..7 e < max de passageiros e, em 64 bits,
// o ponteiro do ocupante (leitura segura) e legivel e esta alinhado ao pool de peds (multiplo do slot do pool = sizeof(CCopPed)=0x9C8, V227).
// Se algo nao bate devolve 0 (= ninguem), em vez de derrubar o jogo.
// ---------------------------------------------------------------------------------------------------------------------
inline int g_szkSafePipe[2] = { -1, -1 };
inline bool SZK_SafeRead(const void* addr, void* out, size_t n)
{
    if (!addr || !out || n == 0 || n > 64) return false;
    if (g_szkSafePipe[0] < 0 && pipe(g_szkSafePipe) != 0) { g_szkSafePipe[0] = g_szkSafePipe[1] = -1; return false; }
    const ssize_t w = write(g_szkSafePipe[1], addr, n);
    if (w != (ssize_t)n)
    {
        if (w > 0) { char tmp[64]; (void)!read(g_szkSafePipe[0], tmp, (size_t)w); }
        return false;
    }
    return read(g_szkSafePipe[0], out, n) == (ssize_t)n;
}

inline int GET_ACTOR_HANDLE_FROM_CAR_PASSENGER_SEAT(int car, int seatId)
{
    int _char = 0;
    if (car <= 0 || seatId < 0 || seatId >= 8 || !CAR_DEFINED(car)) return 0;
    const int maxPass = CAR_MAX_PASSENGERS(car);
    if (maxPass <= 0 || seatId >= maxPass) return 0;

#if defined(__LP64__) || defined(__aarch64__)
    if (menuSZK)
    {
        void* veh = menuSZK->GetCVehicleFromRef(car);
        if (!veh) return 0;
        const size_t kPassengersOff = 0x5A8;          // CVehicle::pPassengers[8] (libGTASA_64_imodisa.h)
        // V227: o pool de peds e CPool<CPed,CCopPed> => cada slot tem sizeof(CCopPed)=0x9C8 (nao sizeof(CPed)=0x988).
        // Com 0x988 TODO passageiro (menos o que cai num multiplo comum) era rejeitado e lido como "ninguem":
        // o mod so enxergava o motorista (passageiro do IML/resgate/reforco/conduzir nunca descia nem recebia IA).
        const uintptr_t kPedSize = 0x9C8;             // sizeof(CCopPed) 64 bits = tamanho do slot do pool de peds
        const uintptr_t kPedSizeAlt = 0x988;          // compat: outra build com slot = sizeof(CPed)
        uintptr_t occ = 0;
        if (!SZK_SafeRead((const char*)veh + kPassengersOff + (size_t)seatId * 8, &occ, sizeof(occ))) return 0;
        if (occ == 0) return 0;                       // banco vazio: nao precisa chamar o opcode
        uintptr_t vt = 0;
        if (!SZK_SafeRead((const void*)occ, &vt, sizeof(vt)) || vt == 0) return 0;   // ponteiro invalido/liberado
        // Mesmo pool de peds => diferenca para o ped do jogador e multiplo exato de sizeof(CPed) e fica perto dele
        const int pl = GET_PLAYER_ACTOR(0);
        void* plPed = (pl > 0) ? menuSZK->GetCPedFromRef(pl) : nullptr;
        if (plPed)
        {
            const intptr_t diff = (intptr_t)occ - (intptr_t)(uintptr_t)plPed;
            const intptr_t absDiff = diff < 0 ? -diff : diff;
            if (absDiff > (intptr_t)(kPedSize * 16384)) return 0;
            if ((absDiff % (intptr_t)kPedSize) != 0 && (absDiff % (intptr_t)kPedSizeAlt) != 0) return 0;
        }
    }
#endif

    CallScriptCommand_NoLog(&scm_GET_ACTOR_HANDLE_FROM_CAR_PASSENGER_SEAT, car, seatId, &_char);
    return _char;
}

//0665: get_actor 0@ model_to 7@
static DEFOPCODE(0665, GET_ACTOR_MODEL, iv);
inline int GET_ACTOR_MODEL(int _char)
{
    int modelId = 0;
    CallScriptCommand_NoLog(&scm_GET_ACTOR_MODEL, _char, &modelId);
    return modelId;
}

//0441: 7@ = car $47 model 
static DEFOPCODE(0441, GET_CAR_MODEL, iv);
inline int GET_CAR_MODEL(int car)
{
    int modelId = 0;
    SZK_ScriptCommand(&scm_GET_CAR_MODEL, car, &modelId);
    return modelId;
}

//09C9: disembark_actor $132 from_car 44@ and_freeze_actor_position 
static DEFOPCODE(09C9, REMOVE_CHAR_FROM_CAR_MAINTAIN_POSITION, ii);
inline void REMOVE_CHAR_FROM_CAR_MAINTAIN_POSITION(int actor, int car)
{
    CallScriptCommand(&scm_REMOVE_CHAR_FROM_CAR_MAINTAIN_POSITION, actor, car);
}

//0431: car $47 passenger_seat_free 0
static DEFOPCODE(0431, CAR_PASSENGER_SEAT_FREE, ii);
inline bool CAR_PASSENGER_SEAT_FREE(int car, int seatId)
{
    bool result = false;
    // Verificacao: carro precisa existir e o banco estar na faixa 0..7 (o array de passageiros do jogo tem 8 posicoes).
    // Invalido => devolve false ("nao esta livre"), que e o lado seguro para quem usa (ninguem tenta sentar).
    if (car <= 0 || seatId < 0 || seatId >= 8 || !CAR_DEFINED(car)) return false;
    result = CallScriptCommand_NoLog(&scm_CAR_PASSENGER_SEAT_FREE, car, seatId);
    return result;
}

static DEFOPCODE(00A7, CAR_DRIVE_TO, ifff); //00A7: car 7@ drive_to 0@ 1@ 2@
inline void CAR_DRIVE_TO(int car, float x, float y, float z)
{
    CallScriptCommand(&scm_CAR_DRIVE_TO, car, x, y, z);
}

// 01C4: remove_references_to_object %1d
static DEFOPCODE(01C4, REMOVE_REFERENCES_TO_OBJECT, i);
inline void REMOVE_REFERENCES_TO_OBJECT(int obj)
{
    CallScriptCommand(&scm_REMOVE_REFERENCES_TO_OBJECT, obj);
}

// 01C7: remove_references_to_car %1d
static DEFOPCODE(01C7, REMOVE_REFERENCES_TO_HELI, i);
inline void REMOVE_REFERENCES_TO_HELI(int heli)
{
    CallScriptCommand(&scm_REMOVE_REFERENCES_TO_HELI, heli);
}

// 01C8: remove_references_to_pickup %1d
static DEFOPCODE(01C8, REMOVE_REFERENCES_TO_PICKUP, i);
inline void REMOVE_REFERENCES_TO_PICKUP(int pickup)
{
    CallScriptCommand(&scm_REMOVE_REFERENCES_TO_PICKUP, pickup);
}

//04C4: store_coords_to 4@ 5@ 6@ from_actor $PLAYER_ACTOR with_offset 1.0 2.0 0.0 
static DEFOPCODE(04C4, STORE_COORDS_FROM_ACTOR_WITH_OFFSET, ifffvvv);
inline void STORE_COORDS_FROM_ACTOR_WITH_OFFSET(int _char, float offsetX, float offsetY, float offsetZ, float* x, float* y, float* z)
{
    CallScriptCommand(&scm_STORE_COORDS_FROM_ACTOR_WITH_OFFSET, _char, offsetX, offsetY, offsetZ, x, y, z);
}

//00DF: actor $PLAYER_ACTOR driving 
static DEFOPCODE(00DF, IS_CHAR_IN_ANY_CAR, i);
inline bool IS_CHAR_IN_ANY_CAR(int _char)
{
    bool result = CallScriptCommand_NoLog(&scm_IS_CHAR_IN_ANY_CAR, _char);
    return result;
}

// V159: 09DE: is_char_getting_in_to_a_car (personagem esta abrindo a porta / entrando em um veiculo)
static DEFOPCODE(09DE, IS_CHAR_GETTING_IN_TO_A_CAR, i);
inline bool IS_CHAR_GETTING_IN_TO_A_CAR(int _char)
{
    bool result = CallScriptCommand_NoLog(&scm_IS_CHAR_GETTING_IN_TO_A_CAR, _char);
    return result;
}

//0811: $47 = actor $PLAYER_ACTOR used_car 
static DEFOPCODE(0811, ACTOR_USED_CAR, iv);
inline int ACTOR_USED_CAR(int _char)
{
    int car = 0;
    CallScriptCommand_NoLog(&scm_ACTOR_USED_CAR, _char, &car);
    return car;
}

//0407: store_coords_to 128@ 138@ 148@ from_car 551@ with_offset -0.337 1.566 0.657 
static DEFOPCODE(0407, STORE_COORDS_FROM_CAR_WITH_OFFSET, ifffvvv);
inline void STORE_COORDS_FROM_CAR_WITH_OFFSET(int car, float offsetX, float offsetY, float offsetZ, float* x, float* y, float* z)
{
    CallScriptCommand(&scm_STORE_COORDS_FROM_CAR_WITH_OFFSET, car, offsetX, offsetY, offsetZ, x, y, z);
}

//0812: AS_actor 0@ perform_animation "handsup" IFP "PED" framedelta 4.0 loopA 0 lockX 0 lockY 0 lockF 1 time -1
static DEFOPCODE(0812, PERFORM_ANIMATION_AS_ACTOR, issfbbbbi);
inline void PERFORM_ANIMATION_AS_ACTOR(int _char, const char* animationName, const char* animationFile, float frameDelta, bool loop, bool lockX, bool lockY, bool lockF, int time)
{
    CallScriptCommand(&scm_PERFORM_ANIMATION_AS_ACTOR, _char, animationName, animationFile, frameDelta, loop, lockX, lockY, lockF, time);
}

//0464: put_actor $PED into_turret_on_car $CAR at_car_offset 0.0 0.0 0.0 position 0 shooting_angle_limit 0.0 with_weapon 0
static DEFOPCODE(0464, PUT_ACTOR_INTO_TURRET_ON_CAR, iifffifi);
inline void PUT_ACTOR_INTO_TURRET_ON_CAR(int _char, int vehicle, float offsetX, float offsetY, float offsetZ, int position, float angleLimit, int weaponType)
{
    SZK_ScriptCommand(&scm_PUT_ACTOR_INTO_TURRET_ON_CAR, _char, vehicle, offsetX, offsetY, offsetZ, position, angleLimit, weaponType);
}

//0465: remove_actor $PED from_turret_mode
static DEFOPCODE(0465, REMOVE_ACTOR_FROM_TURRET_MODE, i);
inline void REMOVE_ACTOR_FROM_TURRET_MODE(int _char)
{
    SZK_ScriptCommand(&scm_REMOVE_ACTOR_FROM_TURRET_MODE, _char);
}


//0850: AS_actor 105@ follow_actor $PLAYER_ACTOR 
static DEFOPCODE(0850, TASK_FOLLOW_FOOTSTEPS, ii);
inline void TASK_FOLLOW_FOOTSTEPS(int handle, int target)
{
    SZK_ScriptCommand(&scm_TASK_FOLLOW_FOOTSTEPS, handle, target);
}

//009A: 6@ = create_actor_pedtype 20 model #DNFYLC at 3@ 4@ 5@
static DEFOPCODE(009A, CREATE_ACTOR_PEDTYPE, iifffv);
inline int CREATE_ACTOR_PEDTYPE(PedType pedType, int modelId, float x, float y, float z)
{
    if (!SZK_EnsureModelReady(modelId)) return -1;
    int _char = 0;
    CallScriptCommand(&scm_CREATE_ACTOR_PEDTYPE, (int)pedType, modelId, x, y, z, &_char);
    return _char;
}

//0726: heli 3@ follow_actor -1 follow_car 5@ radius 15.0
static DEFOPCODE(0726, HELI_FOLLOW, iiif);
inline void HELI_FOLLOW(int heli, int _char, int vehicle, float radius)
{
    SZK_ScriptCommand(&scm_HELI_FOLLOW, heli, _char, vehicle, radius);
}

//0743: heli 45@ fly_to -2244.48 129.14 34.56 altitude 0.0 0.0 
static DEFOPCODE(0743, HELI_FLY_TO, ifffff);
inline void HELI_FLY_TO(int heli, float x, float y, float z, float minAltitude, float maxAltitude)
{
    SZK_ScriptCommand(&scm_HELI_FLY_TO, heli, x, y, z, minAltitude, maxAltitude);
}

//0687: clear_actor $PLAYER_ACTOR task
static DEFOPCODE(0687, CLEAR_ACTOR_TASK, i);
inline void CLEAR_ACTOR_TASK(int _char)
{
    CallScriptCommand(&scm_CLEAR_ACTOR_TASK, _char);
}

//0611: actor 2@ performing_animation "LRGIRL_IDLE_TO_L0"
static DEFOPCODE(0611, ACTOR_PERFORMING_ANIMATION, is);
inline bool ACTOR_PERFORMING_ANIMATION(int _char, const char* animationName)
{
    bool result = CallScriptCommand(&scm_ACTOR_PERFORMING_ANIMATION, _char, animationName);
    return result;
}

//0603: AS_actor @3 goto_point_any_means 2493.82 -1669.91 12.8 mode 7 use_car -1 
static DEFOPCODE(0603, TASK_GO_TO_COORD_ANY_MEANS, ifffib);
inline void TASK_GO_TO_COORD_ANY_MEANS(int actor, float x, float y, float z, int mode, bool useCar)
{
    CallScriptCommand(&scm_TASK_GO_TO_COORD_ANY_MEANS, actor, x, y, z, mode, useCar ? 1 : 0);
}

//0918: set_car 3@ engine_operation 1 
static DEFOPCODE(0918, SET_CAR_ENGINE_OPERATION, ib);
inline void SET_CAR_ENGINE_OPERATION(int car, bool state)
{
    CallScriptCommand(&scm_SET_CAR_ENGINE_OPERATION, car, state);
}

// 067F: force_car_lights %1d% to %2d%
// Modes: 0 = normal/default, 1 = force off, 2 = force on.
static DEFOPCODE(067F, FORCE_CAR_LIGHTS, ii);
inline void FORCE_CAR_LIGHTS(int car, int mode)
{
    CallScriptCommand(&scm_FORCE_CAR_LIGHTS, car, mode);
}

// 0919: set_car_lights_on %1d% to %2h%
static DEFOPCODE(0919, SET_CAR_LIGHTS_ON, ib);
inline void SET_CAR_LIGHTS_ON(int car, bool state)
{
    CallScriptCommand(&scm_SET_CAR_LIGHTS_ON, car, state);
}

// 020A: lock_car_doors %1d% mode %2d%
static DEFOPCODE(020A, LOCK_CAR_DOORS, ii);
inline void LOCK_CAR_DOORS(int car, int mode)
{
    CallScriptCommand(&scm_LOCK_CAR_DOORS, car, mode);
}

//0825: set_helicopter 3@ instant_rotor_start
static DEFOPCODE(0825, SET_HELICOPTER_INSTANT_ROTOR_START, i);
inline void SET_HELICOPTER_INSTANT_ROTOR_START(int heli)
{
    SZK_ScriptCommand(&scm_SET_HELICOPTER_INSTANT_ROTOR_START, heli);
}

enum DrivingMode
{
   StopForCars = 0,
   SlowDownForCars = 1,
   AvoidCars = 2,
   PloughThrough = 3,
   StopForCarsIgnoreLights = 4,
   AvoidCarsObeyLights = 5,
   AvoidCarsStopForPedsObeyLights = 6
};

//00AE: set_car 3@ traffic_behaviour_to 2
static DEFOPCODE(00AE, SET_CAR_TRAFFIC_BEHAVIOUR, ii);
inline void SET_CAR_TRAFFIC_BEHAVIOUR(int car, DrivingMode drivingStyle)
{
    CallScriptCommand(&scm_SET_CAR_TRAFFIC_BEHAVIOUR, car, (int)drivingStyle);
}

//0397: enable_car 6@ siren 1
static DEFOPCODE(0397, ENABLE_CAR_SIREN, ib);
inline void ENABLE_CAR_SIREN(int car, bool state)
{
    SZK_ScriptCommand(&scm_ENABLE_CAR_SIREN, car, state);
}

//0635: AS_actor -1 aim_at_actor $PLAYER_ACTOR 2000 ms 
static DEFOPCODE(0635, AIM_AT_ACTOR, iii);
inline void AIM_AT_ACTOR(int _char, int target, int time)
{
    SZK_ScriptCommand(&scm_AIM_AT_ACTOR, _char, target, time);
}

//05DD: AS_actor 7@ flee_from_actor 6@ from_origin_radius 1000.0 timelimit -1
static DEFOPCODE(05DD, FLEE_FROM_ACTOR, iifi);
inline void FLEE_FROM_ACTOR(int _char, int threat, float radius, int time)
{
    SZK_ScriptCommand(&scm_FLEE_FROM_ACTOR, _char, threat, radius, time);
}

//00A8: set_car 52@ to_psycho_driver 
static DEFOPCODE(00A8, SET_CAR_TO_PSYCHO_DRIVER, i);
inline void SET_CAR_TO_PSYCHO_DRIVER(int car)
{
    CallScriptCommand(&scm_SET_CAR_TO_PSYCHO_DRIVER, car);
}

//00A9: set_car to_normal_driver
static DEFOPCODE(00A9, SET_CAR_TO_NORMAL_DRIVER, i);
inline void SET_CAR_TO_NORMAL_DRIVER(int car)
{
    CallScriptCommand(&scm_SET_CAR_TO_NORMAL_DRIVER, car);
}

//00AD: set_car 3@ max_speed_to 50.0
static DEFOPCODE(00AD, SET_CAR_MAX_SPEED, if);
inline void SET_CAR_MAX_SPEED(int car, float maxSpeed)
{
    CallScriptCommand(&scm_SET_CAR_MAX_SPEED, car, maxSpeed);
}

//04BA: set_car 3@ speed_instantly 1.39   (m/s, V198 - Reduzir velocidade do transito)
static DEFOPCODE(04BA, SET_CAR_FORWARD_SPEED, if);
inline void SET_CAR_FORWARD_SPEED(int car, float speed)
{
    CallScriptCommand(&scm_SET_CAR_FORWARD_SPEED, car, speed);
}

//073B: set_car 3@ can_go_against_traffic 0   (false = o carro NAO pode ir na contramao)
static DEFOPCODE(073B, SET_CAR_CAN_GO_AGAINST_TRAFFIC, ib);
inline void SET_CAR_CAN_GO_AGAINST_TRAFFIC(int car, bool canGo)
{
    CallScriptCommand(&scm_SET_CAR_CAN_GO_AGAINST_TRAFFIC, car, canGo);
}

//0714: set_car 3@ stay_in_slow_lane 1   (true = fica na faixa lenta, sem trocar de faixa para ultrapassar)
static DEFOPCODE(0714, SET_CAR_STAY_IN_SLOW_LANE, ib);
inline void SET_CAR_STAY_IN_SLOW_LANE(int car, bool stay)
{
    CallScriptCommand(&scm_SET_CAR_STAY_IN_SLOW_LANE, car, stay);
}

//07F8: car 6@ follow_car 8@ radius 8.0
static DEFOPCODE(07F8, CAR_FOLLOW_CAR, iif);
inline void CAR_FOLLOW_CAR(int car, int followCar, float radius)
{
    SZK_ScriptCommand(&scm_CAR_FOLLOW_CAR, car, followCar, radius);
}

//046C: 133@ = car 50@ driver 
static DEFOPCODE(046C, GET_DRIVER_OF_CAR, iv);
inline int GET_DRIVER_OF_CAR(int car)
{
    int _char = 0;
    CallScriptCommand_NoLog(&scm_GET_DRIVER_OF_CAR, car, &_char);
    return _char;
}

//03BC: 7@ = create_sphere_at 1536.1325 -1671.2093 13.3828 radius 3.0 
static DEFOPCODE(03BC, CREATE_SPHERE, ffffv);
inline int CREATE_SPHERE(float x, float y, float z, float radius)
{
    int sphere = 0;
    SZK_ScriptCommand(&scm_CREATE_SPHERE, x, y, z, radius, &sphere);
    return sphere;
}

//03BD: destroy_sphere 7@
static DEFOPCODE(03BD, DESTROY_SPHERE, i);
inline void DESTROY_SPHERE(int sphere)
{
    SZK_ScriptCommand(&scm_DESTROY_SPHERE, sphere);
}

//0633: AS_actor 4@ exit_car
static DEFOPCODE(0633, EXIT_CAR_AS_ACTOR, i);
inline void EXIT_CAR_AS_ACTOR(int _actor)
{
    CallScriptCommand(&scm_EXIT_CAR_AS_ACTOR, _actor);
}

//05CB: AS_actor 21@ enter_car 0@ as_driver 20000 ms
static DEFOPCODE(05CB, ENTER_CAR_AS_DRIVER_AS_ACTOR, iii);
inline void ENTER_CAR_AS_DRIVER_AS_ACTOR(int _char, int vehicle, int time)
{
    CallScriptCommand(&scm_ENTER_CAR_AS_DRIVER_AS_ACTOR, _char, vehicle, time);
}

//05CA: AS_actor 3@ enter_car 7@ passenger_seat 1 time 10000
static DEFOPCODE(05CA, ACTOR_ENTER_CAR_PASSENGER_SEAT, iiii);
inline void ACTOR_ENTER_CAR_PASSENGER_SEAT(int _char, int vehicle, int time, int seatId)
{
    CallScriptCommand(&scm_ACTOR_ENTER_CAR_PASSENGER_SEAT, _char, vehicle, time, seatId);
}

//04B8: get_weapon_data_from_actor $PLAYER_ACTOR slot 2 weapon 404@ ammo 405@ model 405@ 
static DEFOPCODE(04B8, GET_WEAPON_DATA_FROM_ACTOR, iivvv);
inline void GET_WEAPON_DATA_FROM_ACTOR(int _char, int weaponSlotId, int* weaponType, int* weaponAmmo, int* weaponModel)
{
    SZK_ScriptCommand(&scm_GET_WEAPON_DATA_FROM_ACTOR, _char, weaponSlotId, weaponType, weaponAmmo, weaponModel);
}

//0187: 47@ = create_marker_above_actor 75@ 
static DEFOPCODE(0187, ADD_BLIP_FOR_CHAR, iv);
inline int ADD_BLIP_FOR_CHAR(int _char)
{
    int blip = 0;
    CallScriptCommand(&scm_ADD_BLIP_FOR_CHAR, _char, &blip);
    return blip;
}

//01F0: set_max_wanted_level_to 0 
static DEFOPCODE(01F0, SET_MAX_WANTED_LEVEL_TO, i);
inline void SET_MAX_WANTED_LEVEL_TO(int wantedLevel)
{
    SZK_ScriptCommand(&scm_SET_MAX_WANTED_LEVEL_TO, wantedLevel);
}

//010D: set_player $PLAYER_CHAR wanted_level_to 0
static DEFOPCODE(010D, SET_PLAYER_WANTED_LEVEL, ii);
inline void SET_PLAYER_WANTED_LEVEL(int player, int wantedLevel)
{
    SZK_ScriptCommand(&scm_SET_PLAYER_WANTED_LEVEL, player, wantedLevel);
}

// 0526
static DEFOPCODE(0526, SET_CHAR_STAY_IN_CAR_WHEN_JACKED, ib);
inline void SET_CHAR_STAY_IN_CAR_WHEN_JACKED(int ped, bool state)
{
    SZK_ScriptCommand(&scm_SET_CHAR_STAY_IN_CAR_WHEN_JACKED, ped, state);
}

//0107: $OBJ1 = create_object 1459 at 4@ 5@ 6@
static DEFOPCODE(0107, CREATE_OBJECT, ifffv);
inline int CREATE_OBJECT(int modelId, float x, float y, float z)
{
    int object = 0;
    SZK_ScriptCommand(&scm_CREATE_OBJECT, modelId, x, y, z, &object);
    return object;
}

//0177: set_object $OBJ1 Z_angle_to $ANGLE
static DEFOPCODE(0177, SET_OBJECT_Z_ANGLE, if);
inline void SET_OBJECT_Z_ANGLE(int object, float heading)
{
    SZK_ScriptCommand(&scm_SET_OBJECT_Z_ANGLE, object, heading);
}

//0164: disable_marker $482
static DEFOPCODE(0164, DISABLE_MARKER, i);
inline void DISABLE_MARKER(int blip)
{
    CallScriptCommand(&scm_DISABLE_MARKER, blip);
    if (g_activeCalloutMarker == blip)
    {
        g_activeCalloutMarker = -1;
        g_activeCalloutPosValid = false;
    }
}

//05E2: AS_actor 6@ kill_actor 7@ 
static DEFOPCODE(05E2, KILL_ACTOR, ii);
// V195: gancho chamado a cada KILL_ACTOR (o Partners usa para saber quem esta atacando o jogador / os parceiros)
inline void (*g_killActorHook)(int killer, int target) = nullptr;
inline void KILL_ACTOR(int killer, int target)
{
    SZK_ScriptCommand(&scm_KILL_ACTOR, killer, target);
    if (g_killActorHook) g_killActorHook(killer, target);
}

//0226: $7826 = actor 173@ health
static DEFOPCODE(0226, ACTOR_HEALTH, iv);
inline int ACTOR_HEALTH(int _char)
{
    int health = 0;
    // V219: ped invalido (-1 / removido) quebrava CRunningScript::ProcessCommands500To599 (GET_CHAR_HEALTH) -> crash ao chamar IML
    if (_char <= 0 || !ACTOR_DEFINED(_char)) return 0;
    SZK_ScriptCommand(&scm_ACTOR_HEALTH, _char, &health);
    return health;
}

//0118: actor 0@ dead 
static DEFOPCODE(0118, ACTOR_DEAD, i);
inline bool ACTOR_DEAD(int actor)
{
    bool result = false;
    if (actor <= 0 || !ACTOR_DEFINED(actor)) return true;   // V219: handle invalido conta como morto (nao chama o opcode)
    result = SZK_ScriptCommand(&scm_ACTOR_DEAD, actor);
    return result;
}

//0223: set_actor 2@ health_to 500 
static DEFOPCODE(0223, SET_ACTOR_HEALTH, ii);
inline void SET_ACTOR_HEALTH(int _char, int health)
{
    SZK_ScriptCommand(&scm_SET_ACTOR_HEALTH, _char, health);
}

//05D3
static DEFOPCODE(05D3, TASK_GO_STRAIGHT_TO_COORD, ifffii);
inline void TASK_GO_STRAIGHT_TO_COORD(int handle, float x, float y, float z, int speed, int time)
{
    SZK_ScriptCommand(&scm_TASK_GO_STRAIGHT_TO_COORD, handle, x, y, z, speed, time);
}

//020C
static DEFOPCODE(020C, ADD_EXPLOSION, fffi);
inline void ADD_EXPLOSION(float x, float y, float z, int explosionType)
{
    SZK_ScriptCommand(&scm_ADD_EXPLOSION, x, y, z, explosionType);
}

//09CA
static DEFOPCODE(09CA, SET_OBJECT_PROOFS, ibbbbb);
inline void SET_OBJECT_PROOFS(int objectId, bool bulletProof, bool fireProof, bool explosionProof, bool collisionProof, bool meleeProof)
{
    SZK_ScriptCommand(&scm_SET_OBJECT_PROOFS, objectId, bulletProof, fireProof, explosionProof, collisionProof, meleeProof);
}

//0167: 7@ = create_marker_at 0@ 1@ 2@ color 0 flag 3
static DEFOPCODE(0167, CREATE_MARKER_AT, fffiiv);
inline int CREATE_MARKER_AT(float x, float y, float z, int color, int display)
{
    int blip = 0;
    SZK_ScriptCommand(&scm_CREATE_MARKER_AT, x, y, z, color, display, &blip);
    return blip;
}



//0108: destroy_object $1173 
static DEFOPCODE(0108, DESTROY_OBJECT, i);
inline void DESTROY_OBJECT(int object)
{
    SZK_ScriptCommand(&scm_DESTROY_OBJECT, object);
}

//070A: AS_actor $PLAYER_ACTOR attach_to_object 38@ offset 0.0 0.0 0.0 on_bone 6 16 perform_animation "PHONE_TALK" IFP_file "PED" time 1
static DEFOPCODE(070A, ATTACH_TO_OBJECT_AND_PERFORM_ANIMATION, iifffiissi);
inline void ATTACH_TO_OBJECT_AND_PERFORM_ANIMATION(int _char, int object, float offsetX, float offsetY, float offsetZ, int boneId, int _p7, const char* animationName, const char* animationFile, int time)
{
    SZK_ScriptCommand(&scm_ATTACH_TO_OBJECT_AND_PERFORM_ANIMATION, _char, object, offsetX, offsetY, offsetZ, boneId, _p7, animationName, animationFile, time);
}

//0168: set_marker 9@ size 3
static DEFOPCODE(0168, SET_MARKER_SIZE, ii);
inline void SET_MARKER_SIZE(int blip, int size)
{
    SZK_ScriptCommand(&scm_SET_MARKER_SIZE, blip, size);
}

// --------------------------------------------

inline void WAIT(int time, std::function<void()> callback)
{
    CleoFunctions::AddWaitFunction(time, callback);
}

// --------------------------------------------

inline int GetPlayerActor()
{
    return GET_PLAYER_ACTOR(0);
}

inline CVector GetPedPositionWithOffset(int hPed, CVector offset)
{
    if (!ACTOR_DEFINED(hPed)) return CVector(0, 0, 0); // handle invalido: nao chamar o opcode (crash)
    float x = 0, y = 0, z = 0;
    STORE_COORDS_FROM_ACTOR_WITH_OFFSET(hPed, offset.x, offset.y, offset.z, &x, &y, &z);

    return CVector(x, y, z);
}

inline CVector GetPedPosition(int hPed)
{
    return GetPedPositionWithOffset(hPed, CVector(0, 0, 0));
}

inline int GetVehiclePedIsUsing(int hPed)
{
    if(!IS_CHAR_IN_ANY_CAR(hPed)) return 0;

    return ACTOR_USED_CAR(hPed);
}

inline void ClearPedAnimations(int hPed)
{
    if(IS_CHAR_IN_ANY_CAR(hPed)) return;

    CLEAR_ACTOR_TASK(hPed);
    PERFORM_ANIMATION_AS_ACTOR(hPed, "hndshkfa_swt", "gangs", 500.0f, 0, 0, 0, 0, 1);
}

inline CVector GetPlayerPosition()
{
    return GetPedPosition(GetPlayerActor());
}

inline CVector GetPlayerPositionInForward(float distanceY)
{
    return GetPedPositionWithOffset(GetPlayerActor(), CVector(0, distanceY, 0));
}

inline CVector GetCarPositionWithOffset(int hVehicle, CVector offset)
{
    if (!CAR_DEFINED(hVehicle)) return CVector(0, 0, 0); // handle invalido: nao chamar o opcode (crash)
    float x = 0, y = 0, z = 0;
    STORE_COORDS_FROM_CAR_WITH_OFFSET(hVehicle, offset.x, offset.y, offset.z, &x, &y, &z);

    return CVector(x, y, z);
}

inline CVector GetCarPosition(int hVehicle)
{
    return GetCarPositionWithOffset(hVehicle, CVector(0, 0, 0));
}

inline double DistanceFromPed(int hPed, CVector position)
{
    auto pedPosition = GetPedPosition(hPed);
    auto distance = distanceBetweenPoints(pedPosition, position);
    return distance;
}

inline double DistanceFromVehicle(int hCar, CVector position)
{
    auto carPosition = GetCarPosition(hCar);
    auto distance = distanceBetweenPoints(carPosition, position);
    return distance;
}

// GpsAutoRoute.cpp
namespace GpsAutoRoute { void OnCalloutMarkerCreated(float x, float y, float z, int markerHandle); }

inline int CreateMarker(float x, float y, float z, int color, int display, int size)
{
    int blip = CREATE_MARKER_AT(x, y, z, color, display);
    SET_MARKER_SIZE(blip, size);
    g_activeCalloutMarker = blip;
    g_activeCalloutPos = CVector(x, y, z);   // V134: o parceiro motorista segue esta posicao
    g_activeCalloutPosValid = true;
    GpsAutoRoute::OnCalloutMarkerCreated(x, y, z, blip);
    return blip;
}

inline void ClearActiveCalloutMarker()
{
    if (g_activeCalloutMarker > 0)
    {
        DISABLE_MARKER(g_activeCalloutMarker);
        g_activeCalloutMarker = -1;
    }
    g_activeCalloutPosValid = false;
}

inline int SpawnPedRandomlyAtPosition_PedNode(CVector position, PedType pedType, int modelId, float radius)
{
    CVector offset = CVector(
      radius/2 + (float)(getRandomNumber(0, (int)radius)),
      radius/2 + (float)(getRandomNumber(0, (int)radius)),
      0
    );

    position += offset;

    auto nodePosition = STORE_PED_PATH_COORDS_CLOSEST_TO(position.x, position.y, position.z);

    int pedRef = CREATE_ACTOR_PEDTYPE(pedType, modelId, nodePosition.x, nodePosition.y, nodePosition.z);

    return pedRef;
}


// 03DE: set_pedestrians_density_multiplier_to
static DEFOPCODE(03DE, SET_PED_DENSITY_MULTIPLIER, f);
inline void SET_PED_DENSITY_MULTIPLIER(float mult)
{
    CallScriptCommand(&scm_SET_PED_DENSITY_MULTIPLIER, mult);
}

// 01EB: set_car_density_to
static DEFOPCODE(01EB, SET_CAR_DENSITY_MULTIPLIER, f);
inline void SET_CAR_DENSITY_MULTIPLIER(float mult)
{
    CallScriptCommand(&scm_SET_CAR_DENSITY_MULTIPLIER, mult);
}

// 036A: warp_char_into_car_as_passenger
static DEFOPCODE(036A, WARP_CHAR_INTO_CAR_AS_PASSENGER, iii);
inline void WARP_CHAR_INTO_CAR_AS_PASSENGER(int _char, int car, int seatId)
{
    CallScriptCommand(&scm_WARP_CHAR_INTO_CAR_AS_PASSENGER, _char, car, seatId);
}

// 0430: warp_char_into_car (banco do motorista)
static DEFOPCODE(0430, WARP_CHAR_INTO_CAR, ii);
inline void WARP_CHAR_INTO_CAR(int _char, int car)
{
    CallScriptCommand(&scm_WARP_CHAR_INTO_CAR, _char, car);
}

// 0555: remove_weapon_from_char
static DEFOPCODE(0555, REMOVE_WEAPON_FROM_CHAR, ii);
inline void REMOVE_WEAPON_FROM_CHAR(int _char, int weaponType)
{
    CallScriptCommand(&scm_REMOVE_WEAPON_FROM_CHAR, _char, weaponType);
}

// 0470: get_current_char_weapon (arma que o ped tem NA MAO agora; 0 = desarmado/punho)
static DEFOPCODE(0470, GET_CURRENT_CHAR_WEAPON, iv);
inline int GET_CURRENT_CHAR_WEAPON(int _char)
{
    int weapon = 0;
    SZK_ScriptCommand(&scm_GET_CURRENT_CHAR_WEAPON, _char, &weapon);
    return weapon;
}

inline bool PedHasWeaponId(int pedRef, int weaponId)
{
    for(int i = 1; i <= 13; i++)
    {
        int weaponType = 0, weaponAmmo = 0, weaponModel = 0;

        GET_WEAPON_DATA_FROM_ACTOR(pedRef, i, &weaponType, &weaponAmmo, &weaponModel);

        if(weaponId == weaponType) return true;
    }
    return false;
}


// 031A: has_car_been_damaged_by_weapon (-1 = qualquer arma)
static DEFOPCODE(031A, HAS_CAR_BEEN_DAMAGED_BY_WEAPON, ii);
inline bool HAS_CAR_BEEN_DAMAGED_BY_WEAPON(int car, int weaponType)
{
    return SZK_ScriptCommand(&scm_HAS_CAR_BEEN_DAMAGED_BY_WEAPON, car, weaponType);
}

// 0119: is_car_dead
static DEFOPCODE(0119, IS_CAR_DEAD, i);
inline bool IS_CAR_DEAD(int car)
{
    return SZK_ScriptCommand(&scm_IS_CAR_DEAD, car);
}

// 01F4: car %1d% is_on_fire
static DEFOPCODE(01F4, IS_CAR_ON_FIRE, i);
inline bool IS_CAR_ON_FIRE(int car)
{
    return SZK_ScriptCommand(&scm_IS_CAR_ON_FIRE, car);
}

// 0980: extinguish_fire_at_point x y z radius
static DEFOPCODE(0980, EXTINGUISH_FIRE_AT_POINT, ffff);
inline void EXTINGUISH_FIRE_AT_POINT(float x, float y, float z, float radius)
{
    CallScriptCommand(&scm_EXTINGUISH_FIRE_AT_POINT, x, y, z, radius);
}


// 0A51: is_widget_pressed (widget 7 = buzina original do GTA - funciona a pe e no veiculo)
static DEFOPCODE(0A51, IS_WIDGET_PRESSED, i);
inline bool IS_WIDGET_PRESSED(int widgetId)
{
    return SZK_ScriptCommand(&scm_IS_WIDGET_PRESSED, widgetId);
}
