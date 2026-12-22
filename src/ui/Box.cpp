#include "Box.h"
#include "Draw.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
std::vector<ui::Box*> g_boxes; // todos os Box anexados

std::string Px(float v) { return std::to_string((int)std::round(v)) + "px"; }
std::string Pct(float v) { return std::to_string(v) + "%"; }

mszk::HorizontalAlign ToMenu(ui::HorizontalAlign a)
{
    if (a == ui::HorizontalAlign::Middle) return mszk::HorizontalAlign::Middle;
    if (a == ui::HorizontalAlign::Right) return mszk::HorizontalAlign::Right;
    return mszk::HorizontalAlign::Left;
}
mszk::VerticalAlign ToMenu(ui::VerticalAlign a)
{
    if (a == ui::VerticalAlign::Middle) return mszk::VerticalAlign::Middle;
    if (a == ui::VerticalAlign::Bottom) return mszk::VerticalAlign::Bottom;
    return mszk::VerticalAlign::Top;
}
mszk::GameFontAlignment ToMenu(eFontAlignment a)
{
    if (a == eFontAlignment::ALIGN_RIGHT) return mszk::ALIGN_RIGHT;
    if (a == eFontAlignment::ALIGN_CENTER) return mszk::ALIGN_CENTER;
    return mszk::ALIGN_LEFT;
}
mszk::GameFontStyle ToMenu(eFontStyle s)
{
    if (s == eFontStyle::FONT_GOTHIC) return mszk::FONT_GOTHIC;
    if (s == eFontStyle::FONT_MENU) return mszk::FONT_MENU;
    if (s == eFontStyle::FONT_PRICEDOWN) return mszk::FONT_PRICEDOWN;
    return mszk::FONT_SUBTITLES;
}
} // namespace

namespace ui
{
Box* Box::Create(const std::string& tag) { return new Box(tag); }

Box* Box::Root()
{
    static Box* root = nullptr;
    if (!root)
    {
        root = new Box("root");
        root->Adopt(menuSZK->GetMainContainer());
    }
    return root;
}

Box* Box::WrapWindowItem(mszk::IWindow* window, mszk::IMenuItem* item)
{
    Box* box = new Box("windowItem");
    box->Adopt(item->GetContainer());
    // o menu destroi os containers junto com a janela; aqui so soltamos os ponteiros
    window->onClose->AddOnce([box]() { box->Release(); });
    return box;
}

void Box::Adopt(mszk::IContainer* existing)
{
    nc = existing;
    ownsNc = false;
    Bind();
    g_boxes.push_back(this);
    for (auto* c : children) c->Attach(nc);
}

void Box::Bind()
{
    nc->onClick->AddRef(this, [this]() { onClick->Emit(); });
    nc->onPreUpdateTransform->AddRef(this, [this]() { onBeforeDraw->Emit(); });
    nc->onPostUpdateTransform->AddRef(this, [this]() { onAfterDraw->Emit(); });
}

void Box::Attach(mszk::IContainer* parentNc)
{
    if (nc) return;
    nc = parentNc->AddChild_I(tag);
    ownsNc = true;
    lastKey.clear();
    Bind();
    g_boxes.push_back(this);
    Sync();
    for (auto* c : children) c->Attach(nc);
}

// esquece os containers reais desta arvore, sem destrui-los
void Box::Forget()
{
    for (auto* c : children) c->Forget();
    if (!nc) return;
    g_boxes.erase(std::remove(g_boxes.begin(), g_boxes.end(), this), g_boxes.end());
    nc = nullptr;
}

void Box::Detach()
{
    if (!nc) return;
    mszk::IContainer* old = nc;
    old->onClick->Remove(this);
    old->onPreUpdateTransform->Remove(this);
    old->onPostUpdateTransform->Remove(this);
    bool destroy = ownsNc;
    Forget();
    if (destroy) old->Destroy(); // o menu destroi tambem os filhos
}

// janela fechando: apaga este Box e os filhos
void Box::Release()
{
    for (auto* c : children) c->Release();
    children.clear();
    if (nc)
    {
        nc->onClick->Remove(this);
        nc->onPreUpdateTransform->Remove(this);
        nc->onPostUpdateTransform->Remove(this);
        g_boxes.erase(std::remove(g_boxes.begin(), g_boxes.end(), this), g_boxes.end());
        nc = nullptr;
    }
    delete this;
}

Box* Box::AddChild(Box* child)
{
    if (child->parent == this) return child;
    if (child->parent) child->parent->RemoveChild(child, false);
    child->parent = this;
    children.push_back(child);
    if (nc) child->Attach(nc);
    return child;
}

void Box::RemoveChild(Box* child, bool destroy)
{
    children.erase(std::remove(children.begin(), children.end(), child), children.end());
    child->parent = nullptr;
    child->Detach();
    if (destroy) delete child;
}

void Box::SetBackgroundImage(const std::string& path) { bgPath = path; }
void Box::SetBackgroundImage(mszk::ITexture* texture) { bgPath = TexturePath(texture); }

void Box::SyncAll()
{
    auto copy = g_boxes;
    for (auto* box : copy)
    {
        box->isAnyPointerOver = box->nc && box->nc->state == mszk::Clicked;
        box->Sync();
    }
}

void Box::Sync()
{
    if (!nc || !ownsNc) return; // raiz e item de janela mantem o layout do menu

    // so escreve no menu quando algo mudou
    char numbers[320];
    std::snprintf(numbers, sizeof(numbers),
        "%g %g %g %g %d %d %d %d%d%d%d%d%d %g %g %g %d,%d,%d,%d %d,%d,%d,%d %d,%d,%d,%d %d %d %d %d|",
        localOffset.x, localOffset.y, size.x, size.y, (int)horizontalAlign, (int)verticalAlign, (int)clickThroughMode,
        fillHorizontal, fillVertical, drawBackground, isVisible, canBeDragged, hideWhenPauseGame,
        fillHorizontalPercentage, textFont.fontSize, textMarginLeft,
        backgroundColor.r, backgroundColor.g, backgroundColor.b, backgroundColor.a,
        highlightColor.r, highlightColor.g, highlightColor.b, highlightColor.a,
        textFont.color.r, textFont.color.g, textFont.color.b, textFont.color.a,
        (int)textFont.align, (int)textFont.style, (int)textHorizontalAlign, (int)textVerticalAlign);
    std::string key = std::string(numbers) + bgPath + "|" + text;
    if (key == lastKey) return;
    lastKey = key;

    auto& st = nc->style;
    st.position = "absolute";

    // ---- largura / posicao X
    st.width = fillHorizontal ? Pct(fillHorizontalPercentage * 100.0f) : Px(size.x);
    st.margin.left = 0;
    switch (horizontalAlign)
    {
        case HorizontalAlign::Right:
            st.left = "auto";
            st.right = Px(-localOffset.x);
            break;
        case HorizontalAlign::Middle:
            st.right = "auto";
            if (fillHorizontal)
                st.left = Pct((100.0f - fillHorizontalPercentage * 100.0f) / 2.0f);
            else
            {
                st.left = "50%";
                st.margin.left = -size.x / 2.0f + localOffset.x;
            }
            break;
        default:
            st.right = "auto";
            st.left = Px(localOffset.x);
            break;
    }

    // ---- altura / posicao Y
    st.height = fillVertical ? std::string("100%") : Px(size.y);
    st.margin.top = 0;
    switch (verticalAlign)
    {
        case VerticalAlign::Bottom:
            st.top = "auto";
            st.bottom = Px(-localOffset.y);
            break;
        case VerticalAlign::Middle:
            st.bottom = "auto";
            if (fillVertical)
                st.top = "0px";
            else
            {
                st.top = "50%";
                st.margin.top = -size.y / 2.0f + localOffset.y;
            }
            break;
        default:
            st.bottom = "auto";
            st.top = Px(localOffset.y);
            break;
    }

    // ---- aparencia
    CRGBA bg = backgroundColor;
    if (!drawBackground) bg.a = 0;
    st.backgroundColor = bg;
    // toda caixa recebe toque: sem cor de destaque, o fundo continua igual (senao some e "pisca")
    st.backgroundColorClicked = highlightColor.a ? highlightColor : bg;
    st.backgroundImage = bgPath;

    // ---- texto
    nc->text = text;
    nc->fontStyle.size = textFont.fontSize;
    nc->fontStyle.color = textFont.color;
    nc->fontStyle.align = ToMenu(textFont.align);
    nc->fontStyle.style = ToMenu(textFont.style);
    st.textHorizontalAlign = ToMenu(textHorizontalAlign);
    st.textVerticalAlign = ToMenu(textVerticalAlign);
    st.textOffset.x = textMarginLeft;

    // ---- comportamento
    nc->visible = isVisible;
    nc->canDrag = canBeDragged;
    nc->hideWhenPaused = hideWhenPauseGame;
    bool through = (clickThroughMode != ClickThroughMode::CantClickThrough);
    nc->canClickThrough = through;
    nc->canBlockTouchEvents = !through;
}
} // namespace ui
