#ifndef __ENCODER_H
#define __ENCODER_H

#include "stm32f1xx_hal.h"

extern TIM_HandleTypeDef htim2;

extern int16_t enc_diff;    // 编码器旋转差值，正=顺时针，负=逆时针

void Encoder_Init(void);
void Encoder_GetDiff(void);

#endif
