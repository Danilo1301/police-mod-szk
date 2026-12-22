#include "RGWindow.h"
#include "BottomMessage.h"
#include "CleoFunctions.h"
#include "DocsWindow.h"
#include "FriskPanel.h"

RGWindow::RGWindow(Ped* ped) : DocumentWindow("RG", ped)
{
    
}

RGWindow::~RGWindow()
{

}

void RGWindow::MakeWindow()
{
    DocumentWindow::MakeWindow();

    {
        auto item = window->AddCustomItem("item", 600);

        auto rgContainer = ui::Box::Create("rgContainer");
        rgContainer->fillHorizontal = true;
        rgContainer->fillVertical = true;
        rgContainer->SetBackgroundImage(modData->GetFileFromAssets("rg.png"));

        ui::Box::WrapWindowItem(window, item)->AddChild(rgContainer);
        
        auto createRGLabel = [rgContainer]() -> ui::Box* {

            auto label = ui::Box::Create("label");
            label->text = "This is a text Label";
            label->textHorizontalAlign = ui::HorizontalAlign::Left;
            label->textVerticalAlign = ui::VerticalAlign::Middle;
            label->size = CVector2D(200, 50);
            label->drawBackground = false;

            auto font = &label->textFont;
            font->color = CRGBA(230, 230, 230);
            font->fontSize = 1.6f;

            rgContainer->AddChild(label);

            return label;
        };

        {
            //CPF

            auto label = createRGLabel();
            label->text = ped->cpf;
            label->localOffset = CVector2D(140, 65);
        }

        {
            //RG

            auto label = createRGLabel();
            label->text = ped->rg;
            label->localOffset = CVector2D(350, 120);
        }

        {
            //Nome

            auto label = createRGLabel();
            label->text = ped->name;
            label->localOffset = CVector2D(180, 178);
        }

        {
            //Data Nascimento

            auto label = createRGLabel();
            label->text = ped->birthDate;
            label->localOffset = CVector2D(310, 310);
        }

        {
            //Ped ID

            auto label = createRGLabel();
            label->textFont.align = eFontAlignment::ALIGN_RIGHT;
            label->text = std::to_string(ped->ref);
            label->textHorizontalAlign = ui::HorizontalAlign::Right;
            label->localOffset = CVector2D(590, 90);
        }
    }

    {
        window->AddButton(GetTranslatedText("t_query"), [this]() {
            window->Close();

            BottomMessage::SetMessage(GetTranslatedText("checking_id"), 5000);

            WAIT(5000, [this]() {
                // modo "ambos": a voz (nome + mandado) sai aqui, na consulta
                if (FriskPanel::UsePanel())
                    DocsWindow::PlayRGVoice(ped);
                DocsWindow::ShowRGResults(ped);
            });
        });
    }

    
    {
        auto self = this;

        window->AddButton("~r~" + GetTranslatedText("close"), [self, this]() {
            window->Close();

            auto fn = onClose;

            delete self;

            if(fn)
                fn();
        });
    }
}