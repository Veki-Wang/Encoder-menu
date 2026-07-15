#ifndef __MENU_H
#define __MENU_H

#include "stm32f1xx_hal.h"

/* Gimbal 参数数量: Px,Ix,Dx, Py,Iy,Dy, K0,K1,K2,K3,K4,K5 = 12 */
#define GIMBAL_PARAM_COUNT  12

/* 参数名数组, 供外部(如通讯模块)使用 */
extern const char* gimbalParamNames[GIMBAL_PARAM_COUNT];

/* Gimbal PID + 前馈系数数组, 供通讯模块读写 */
extern float gimbalPid[GIMBAL_PARAM_COUNT];

void Menu_Init(void);
void Menu_Task(void);

#endif
