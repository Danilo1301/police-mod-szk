#include "TopMessage.h"
#include "pch.h"

ui::Box* t_container = nullptr;
std::string t_message = "";

void TopMessage::Initialize()
{
    auto container = ui::Box::Create("topMessage");
    container->horizontalAlign = ui::HorizontalAlign::Middle;
    container->verticalAlign = ui::VerticalAlign::Top;
    container->localOffset = CVector2D(0, 150);
    container->clickThroughMode = ui::ClickThroughMode::ClickThroughThisAndChildren;
    container->drawBackground = false;

    container->text = "Aqui vai ficar a mensagme";
    container->textHorizontalAlign = ui::HorizontalAlign::Middle;
    container->textVerticalAlign = ui::VerticalAlign::Middle;

    auto font = &container->textFont;
    font->fontSize = 3.0f;
    font->align = eFontAlignment::ALIGN_CENTER;

    ui::Box::Root()->AddChild(container);

    t_container = container;
}

void TopMessage::Update()
{
    if (!t_container) return;

    if (t_message.empty()) {
        t_container->text = "";
        return;
    }

    t_container->text = t_message;
}

void TopMessage::SetMessage(const std::string& message)
{
    if (!SHOW_SCREEN_MESSAGES) { t_message = ""; return; }   // V98: mensagens na tela desligadas
    t_message = message;
}

void TopMessage::ClearMessage()
{
    t_message = "";
}