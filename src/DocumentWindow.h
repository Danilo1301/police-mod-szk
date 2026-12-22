#pragma once

#include "pch.h"


#include "Ped.h"

class DocumentWindow {
protected:
    mszk::IWindow* window;
    ui::Box* container;
public:
    std::function<void()> onClose;
    Ped* ped;
    
    DocumentWindow(std::string title, Ped* ped);
    ~DocumentWindow();

    virtual void MakeWindow();
};