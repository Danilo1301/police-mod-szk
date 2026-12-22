#include "Draw.h"

#include <unordered_map>

namespace
{
std::unordered_map<mszk::ITexture*, std::string> g_texturePaths;

void* PoolGet(const char* symbol, int ref)
{
    static std::unordered_map<std::string, void* (*)(int)> cache;
    auto& fn = cache[symbol];
    if (!fn) fn = (void* (*)(int))aml->GetSym(aml->GetLibHandle("libGTASA.so"), symbol);
    return fn ? fn(ref) : nullptr;
}
} // namespace

void* GetPedFromRef(int pedRef) { return PoolGet("_ZN6CPools6GetPedEi", pedRef); }
void* GetVehicleFromRef(int vehicleRef) { return PoolGet("_ZN6CPools10GetVehicleEi", vehicleRef); }

namespace ui
{
mszk::ITexture* LoadTexture(const std::string& path)
{
    mszk::ITexture* texture = menuSZK->GetOrLoadTexture(path);
    if (texture) g_texturePaths[texture] = path;
    return texture;
}

const std::string& TexturePath(mszk::ITexture* texture)
{
    static const std::string empty;
    auto it = g_texturePaths.find(texture);
    return it != g_texturePaths.end() ? it->second : empty;
}

void DrawTextureOnRadar(mszk::ITexture* texture, const CVector& worldPosition, CRGBA color, float size)
{
    if (!texture) return;
    CVector2D radarPos;
    CRadar::TransformRealWorldPointToRadarSpace(radarPos, CVector(worldPosition.x, worldPosition.y, 0.0f));
    menuSZK->DrawTextureOnRadar(texture, radarPos, color, CVector2D(size, size));
}

// so desenha ate 20 m, diminui com a distancia (minimo 35%) e some nos ultimos 5 m
void DrawTextureOnWorld(mszk::ITexture* texture, const CVector& worldPosition, CRGBA color, CVector2D size)
{
    if (!texture) return;

    constexpr float drawDistance = 20.0f;
    constexpr float fadeDistance = 5.0f;
    constexpr float minScale = 0.35f;

    if (g_playerPosition)
    {
        float distance = (float)distanceBetweenPoints(*g_playerPosition, worldPosition);
        if (distance > drawDistance) return;

        float scale = 1.0f - ((distance / drawDistance) * (1.0f - minScale));
        size.x *= scale;
        size.y *= scale;

        if (distance > drawDistance - fadeDistance)
            color.a = (unsigned char)(color.a * ((drawDistance - distance) / fadeDistance));
    }

    CVector2D screen = menuSZK->ConvertWorldToScreenCoords(worldPosition, true);
    screen.x -= size.x / 2;
    screen.y -= size.y / 2;
    menuSZK->DrawTexture(texture, screen, size, color);
}

bool OpenKeyboard(const std::string& initial, std::function<void(const std::string&)> cb)
{
    static std::function<void(const std::string&)> pending;
    static bool hooked = false;
    if (!menuSZK || !menuSZK->onKeyboardResult) return false;
    if (!hooked)
    {
        hooked = true;
        // o evento e do menu (outros mods tambem recebem): so entregamos se fomos nos que abrimos
        menuSZK->onKeyboardResult->Add(
            [](std::string result)
            {
                auto done = pending;
                pending = nullptr;
                if (done) done(result);
            });
    }
    pending = std::move(cb);
    menuSZK->ToggleKeyboard(initial, mszk::KeyboardFlags::None);
    return true;
}
} // namespace ui
