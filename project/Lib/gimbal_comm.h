#ifndef __GIMBAL_COMM_H
#define __GIMBAL_COMM_H

#include "stm32f1xx_hal.h"
#include "menu.h"       /* GIMBAL_PARAM_COUNT */

/* ===================== 帧格式定义 ===================== */

/* 参数数量: 与 menu.h 中的 GIMBAL_PARAM_COUNT 一致 (12) */
#define GIMBAL_FLOAT_COUNT  GIMBAL_PARAM_COUNT        /* 12 个 float */
#define GIMBAL_DATA_BYTES   (GIMBAL_FLOAT_COUNT * 4U)  /* 48 字节 */

/* 菜单 → 云台: D8 + 48字节(12个float) + 8D = 50字节 */
#define GIMBAL_SEND_HEAD    0xD8
#define GIMBAL_SEND_TAIL    0x8D
#define GIMBAL_SEND_SIZE    (1U + GIMBAL_DATA_BYTES + 1U)  /* 50 */

/* 云台 → 菜单: E9 + 48字节(12个float) + 9E = 50字节 */
#define GIMBAL_RECV_HEAD    0xE9
#define GIMBAL_RECV_TAIL    0x9E
#define GIMBAL_RECV_SIZE    (1U + GIMBAL_DATA_BYTES + 1U)  /* 50 */

/* 接收超时时间 (ms), 超过此时间未收到下一字节则丢弃半截包 */
#define GIMBAL_RX_TIMEOUT   50U

/* ===================== Float / 字节 共用体 ===================== */

typedef union
{
    float    FloatVal;
    uint8_t  Bytes[4];
} GimbalFloat_u;

/* ===================== 状态标志 ===================== */

/* 非零表示收到一帧完整数据, 外部读取后需清零 */
extern volatile uint8_t gimbal_recv_flag;

/* ===================== 函数声明 ===================== */

/**
 * @brief 初始化通讯模块, 启动 UART1 接收中断
 */
void GimbalComm_Init(void);

/**
 * @brief 发送 gimbalPid 数组到云台 (帧: D8...8D)
 */
void GimbalComm_Send(void);

/**
 * @brief 串口接收中断回调, 每收到一个字节调用一次
 * @param ch 收到的字节
 */
void GimbalComm_FeedByte(uint8_t ch);

/**
 * @brief 当 gimbal_recv_flag != 0 时调用, 将接收到的数据写入 gimbalPid 数组
 */
void GimbalComm_ApplyRecvData(void);

#endif
