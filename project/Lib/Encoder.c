#include "Encoder.h"

int16_t enc_diff = 0;
static uint16_t last_cnt = 0;

/**
 * @brief 编码器初始化
 */
void Encoder_Init(void)
{
    HAL_TIM_Encoder_Start(&htim2, TIM_CHANNEL_ALL);
    last_cnt = __HAL_TIM_GET_COUNTER(&htim2);
}
/**
 * @brief 获取编码器旋转差值
 * @note 该函数应在主循环中定期调用，以更新 enc_diff 的值
 */
void Encoder_GetDiff(void)
{
    uint16_t cur_cnt = __HAL_TIM_GET_COUNTER(&htim2);
    int16_t diff_raw = (int16_t)(cur_cnt - last_cnt);
    
    if(diff_raw != 0)
    {
        enc_diff += diff_raw / 4;  // 4倍频，每格变化1
        last_cnt = cur_cnt;
    }
}
