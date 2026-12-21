#pragma once
// Tipos minimos do RenderWare para a build 32 bits.
// O mod so usa esses tipos como ponteiros opacos (nenhum campo e lido por eles),
// entao bastam declaracoes. Em 64 bits os tipos vem do aml-psdk.
#include <stdint.h>

typedef char RwChar;
typedef int32_t RwInt32;
typedef int32_t RwBool;

struct RwFrame;
struct RwObject;
struct RwTexture;
struct RpAtomic;
struct RpClump;
struct RpGeometry;
struct RpMaterial;

typedef RpAtomic* (*RpAtomicCallBack)(RpAtomic* atomic, void* data);
typedef RpMaterial* (*RpMaterialCallBack)(RpMaterial* material, void* data);
