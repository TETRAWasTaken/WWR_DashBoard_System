#pragma once
#include "data.hpp"

void ui_splash();                  // logo only
void ui_dashboard();               // builds and shows the gauges
void ui_update(const Values &v);   // call from the LVGL thread only
