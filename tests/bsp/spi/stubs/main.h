#pragma once
#include "fakes.h"
extern GPIO_TypeDef cs;
#define SD_CS_GPIO_Port (&cs)
#define SD_CS_Pin (1U << 12)
