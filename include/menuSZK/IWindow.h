#pragma once

#include "include/simpleGta.h"

#include "IWindowItem.h"
#include "IWindowItemButton.h"
#include "IWindowItemOptions.h"

#include <string>

class IWindow {
public:
  std::string title = "Titulo";
  std::string subTitle = "";

  virtual ~IWindow() {};

  virtual IWindowItem *AddText(std::string text) = 0;
  virtual IWindowItem *AddCheckbox(std::string text, bool *pBool) = 0;
  virtual IWindowItemButton *AddButton(std::string text) = 0;
  virtual IWindowItemOptions *AddOptions(std::string text) = 0;
  virtual IWindowItemOptions *AddFloatRange(std::string text,
                                            float *pFloat) = 0;
  virtual IWindowItemOptions *AddIntRange(std::string text, int *pInt, int min,
                                          int max) = 0;
  virtual IWindowItem *AddCustomItem(std::string text, float height) = 0;

  virtual void Close() = 0;
};