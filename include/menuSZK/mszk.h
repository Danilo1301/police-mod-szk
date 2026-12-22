#pragma once
// API do MenuSZK (menuSZK_v2). Fica no namespace "mszk" porque os enums dela
// (ALIGN_*, FONT_*) tem os mesmos nomes dos enums do aml-psdk.

// Tudo o que o imenuSZK.h inclui precisa entrar ANTES do namespace
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "aml-psdk/game_sa/plugin.h"
#include "aml-psdk/game_sa/engine/Sprite2d.h"
#include "aml-psdk/game_sa/entity/Placeable.h"
#include "aml-psdk/gta_base/RGBA.h"
#include "aml-psdk/gta_base/Vector.h"
#include "aml-psdk/renderware/RwTexture.h"
#include "mod/logger.h"

namespace mszk
{
#include "imenuSZK.h"
}

using mszk::IAudio;
using mszk::ScreenLogType;

// Ponteiro do menu, preenchido no OnModLoad (main.cpp)
inline mszk::IMenuSZK* menuSZK = nullptr;
