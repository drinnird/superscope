#pragma once
#include <stdint.h>
#define FIRMWARE_VERSION "0.2.12"
#ifndef MIC_ENABLED_DEFAULT
#define MIC_ENABLED_DEFAULT 0
#endif
constexpr int PIN_UP=35, PIN_DOWN=0, PIN_BL=4;
constexpr int PIN_PDM_CLK=26, PIN_PDM_DATA=25;
constexpr int SAMPLE_RATE=44100;
constexpr int MODE_COUNT=5;
constexpr const char* MODE_NAMES[MODE_COUNT]={"CARDIAC","PULMONARY","BOWEL","VASCULAR","WIDEBAND"};
constexpr int DEFAULT_LOW[MODE_COUNT]={20,50,20,20,20};
constexpr int DEFAULT_HIGH[MODE_COUNT]={800,4000,2000,1500,8000};
