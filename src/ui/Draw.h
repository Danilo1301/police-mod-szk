#pragma once
// Texturas, blips e teclado em cima da API do MenuSZK
#include "../pch.h"

namespace ui
{
mszk::ITexture* LoadTexture(const std::string& path);
const std::string& TexturePath(mszk::ITexture* texture);
void DrawTextureOnRadar(mszk::ITexture* texture, const CVector& worldPosition, CRGBA color, float size);
void DrawTextureOnWorld(mszk::ITexture* texture, const CVector& worldPosition, CRGBA color, CVector2D size);
// abre o teclado na tela; cb recebe o texto quando o jogador confirma
bool OpenKeyboard(const std::string& initial, std::function<void(const std::string&)> cb);
} // namespace ui

// ponteiro do ped/veiculo a partir do handle (CPools)
void* GetPedFromRef(int pedRef);
void* GetVehicleFromRef(int vehicleRef);
