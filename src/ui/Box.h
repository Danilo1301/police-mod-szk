#pragma once
// Conversor de designs: o layout e descrito como o mod sempre descreveu (ancora, deslocamento,
// tamanho, cores, texto) e aplicado no mszk::IContainer do MenuSZK uma vez por frame.
#include "../pch.h"
#include "aml-psdk/game_sa/engine/Font.h"

namespace ui
{
enum class HorizontalAlign { Left = 0, Middle, Right };
enum class VerticalAlign { Top = 0, Middle, Bottom };
enum class ClickThroughMode { CantClickThrough, ClickThroughThisOnly, ClickThroughThisAndChildren };

struct Font
{
    float fontSize = 1.0f;
    eFontAlignment align = eFontAlignment::ALIGN_LEFT;
    eFontStyle style = eFontStyle::FONT_SUBTITLES;
    CRGBA color = CRGBA(255, 255, 255);
};

class Box
{
public:
    static Box* Create(const std::string& tag); // solto, ate ser adicionado a outro Box
    static Box* Root();                         // tela inteira
    // usa o container de um item de janela (AddCustomItem); solta sozinho quando a janela fecha
    static Box* WrapWindowItem(mszk::IWindow* window, mszk::IMenuItem* item);

    Box* AddChild(Box* child);
    void RemoveChild(Box* child, bool destroy = false);
    void SetBackgroundImage(const std::string& path);
    void SetBackgroundImage(mszk::ITexture* texture); // textura carregada com ui::LoadTexture

    Box* parent = nullptr;
    std::vector<Box*> children;
    std::string tag;

    CVector2D localOffset = CVector2D(0, 0);
    CVector2D size = CVector2D(200, 200);
    CRGBA backgroundColor = CRGBA(255, 255, 255, 50);
    bool drawBackground = true;

    HorizontalAlign horizontalAlign = HorizontalAlign::Left;
    bool fillHorizontal = false;
    float fillHorizontalPercentage = 1.0f;

    VerticalAlign verticalAlign = VerticalAlign::Top;
    bool fillVertical = false;

    bool isVisible = true;
    ClickThroughMode clickThroughMode = ClickThroughMode::CantClickThrough;
    bool canBeDragged = false;
    bool hideWhenPauseGame = false;

    bool isAnyPointerOver = false; // true enquanto esta sendo pressionado

    CRGBA highlightColor = CRGBA(255, 255, 255, 0);

    std::string text = "";
    Font textFont;

    HorizontalAlign textHorizontalAlign = HorizontalAlign::Left;
    VerticalAlign textVerticalAlign = VerticalAlign::Top;
    float textMarginLeft = 0;

    E_EventListener<> onClickEvent, onBeforeDrawEvent, onAfterDrawEvent;
    E_EventListener<>* onClick = &onClickEvent;
    E_EventListener<>* onBeforeDraw = &onBeforeDrawEvent;
    E_EventListener<>* onAfterDraw = &onAfterDrawEvent;

    // aplica o layout de todos os Box anexados; chamado uma vez por frame
    static void SyncAll();

private:
    explicit Box(const std::string& t) : tag(t) {}
    ~Box() { Detach(); }

    void Adopt(mszk::IContainer* existing);
    void Attach(mszk::IContainer* parentNc);
    void Bind();
    void Detach();
    void Forget();
    void Release();
    void Sync();

    mszk::IContainer* nc = nullptr; // container real (nullptr enquanto nao anexado)
    bool ownsNc = true;             // false: container que ja existia (raiz / item de janela)
    std::string bgPath;
    std::string lastKey;
};
} // namespace ui
