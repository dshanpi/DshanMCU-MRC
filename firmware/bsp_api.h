#pragma once
/* TinyUSB RUSB2 RA port expects a generated BSP. RA8T2 supplies one FS controller.
 * IRQ0 is reserved with no ICU event selected. USB task polls the controller. */
#include "board.h"
#define USBFS_INT_IRQn ((IRQn_Type)0)
