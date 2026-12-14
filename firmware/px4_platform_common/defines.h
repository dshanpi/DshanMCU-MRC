#pragma once
/* FreeRTOS adapter for PX4 v1.16 sensor math. */
#include <stdint.h>
#include <cmath>
#define PX4_ISFINITE(x) std::isfinite(x)
#define M_PI_PRECISE 3.141592653589793238462643383279502884
