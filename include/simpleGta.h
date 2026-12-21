#pragma once

#include "mod/amlmod.h"

// 32 e 64 bits usam os tipos do aml-psdk (os mesmos do header do menuSZK_v2)
#include <stdint.h>
#include <cfloat>
#include "aml-psdk/game_sa/plugin.h"
#include "aml-psdk/gta_base/Vector.h"
#include "aml-psdk/gta_base/RGBA.h"
#include "aml-psdk/gta_base/Rect.h"
#include "aml-psdk/game_sa/entity/Placeable.h"
#include "aml-psdk/game_sa/entity/Ped.h"
#include "aml-psdk/game_sa/entity/Vehicle.h"
#include "aml-psdk/game_sa/engine/Font.h"
#include "aml-psdk/game_sa/engine/Sprite2d.h"
#include "aml-psdk/game_sa/engine/RsGlobal.h"
#include "aml-psdk/game_sa/engine/Radar.h"
#include "aml-psdk/game_sa/engine/ModelInfo.h"
#include "aml-psdk/renderware/RpGeometry.h"

#define SZK_PLACE_POS(p) ((p)->m_vPosn)
inline CMatrix* SZK_GetMatrix(CPlaceable* p)
{
    return p->m_matrix;
}
inline CSimpleTransform* SZK_GetPlacement(CPlaceable* p)
{
    return &p->m_placement;
}
inline CVector* SZK_GetPosSA(CPlaceable* p)
{
    if (p->m_matrix) return &p->m_matrix->pos;
    return &p->m_placement.m_vPosn;
}

