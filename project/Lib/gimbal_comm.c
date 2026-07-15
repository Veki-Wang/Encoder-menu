#include "gimbal_comm.h"
#include "menu.h"       /* gimbalPid[], GIMBAL_PARAM_COUNT */

/* ===================== 外部引用 ===================== */

extern UART_HandleTypeDef huart1;

/* ===================== 静态变量 ===================== */

/* 接收完成标志, 外部读取后清零 */
volatile uint8_t gimbal_recv_flag = 0;

/* 接收状态机 */
static uint8_t  rx_buf[GIMBAL_RECV_SIZE];   /* 接收缓冲 */
static uint8_t  rx_idx = 0;                 /* 已填充字节数 */
static uint32_t rx_last_tick = 0;           /* 最后收到字节的时间戳 */

/* 接收到的原始数据暂存 (12 个 float, 待外部调用 Apply 后正式写入 gimbalPid) */
static float rx_data[GIMBAL_FLOAT_COUNT] = {0.0f};

/* 发送缓冲: 50 字节 */
static uint8_t  tx_buf[GIMBAL_SEND_SIZE];

/* 中断接收用的单字节缓冲 (持久化, 供 HAL 回调和重新启动中断使用) */
static uint8_t  gimbal_rx_byte;

/* ===================== 初始化 ===================== */

void GimbalComm_Init(void)
{
    rx_idx  = 0;
    rx_last_tick = 0;
    gimbal_recv_flag = 0;

    /* 启动 UART1 接收中断, 每次收 1 字节 */
    HAL_UART_Receive_IT(&huart1, &gimbal_rx_byte, 1);
}

/* ===================== 发送 ===================== */

/**
 * @brief 将 gimbalPid 打包成 D8 + 48 + 8D = 50 字节帧并发送
 */
void GimbalComm_Send(void)
{
    tx_buf[0] = GIMBAL_SEND_HEAD;                    /* 帧头 D8 */

    /* 打包 12 个 float, 小端序 */
    for (uint8_t i = 0; i < GIMBAL_FLOAT_COUNT; i++)
    {
        GimbalFloat_u f;
        f.FloatVal = gimbalPid[i];
        tx_buf[1 + i * 4 + 0] = f.Bytes[0];
        tx_buf[1 + i * 4 + 1] = f.Bytes[1];
        tx_buf[1 + i * 4 + 2] = f.Bytes[2];
        tx_buf[1 + i * 4 + 3] = f.Bytes[3];
    }

    tx_buf[GIMBAL_SEND_SIZE - 1] = GIMBAL_SEND_TAIL; /* 帧尾 8D */

    /* 阻塞发送 */
    HAL_UART_Transmit(&huart1, tx_buf, GIMBAL_SEND_SIZE, 100);
}

/* ===================== 接收状态机 ===================== */

/**
 * @brief 从 UART 中断回调传入每一个收到的字节
 *
 * 状态机流程:
 *   1. 超时保护: 上一字节距今超过 TIMEOUT → 丢弃半截包
 *   2. State 0 (未找到帧头): 等待 0xE9
 *   3. State 1 (正在填充): 逐字节存入 rx_buf
 *   4. State 2 (收满 50 字节): 校验帧尾 0x9E
 *      - 成功 → 解析 float, 置标志位
 *      - 失败 → 在已收数据中搜索下一个帧头, 复位或移位
 */
void GimbalComm_FeedByte(uint8_t ch)
{
    uint32_t now = HAL_GetTick();

    /* --- 超时保护 --- */
    if (rx_idx > 0 && (now - rx_last_tick) > GIMBAL_RX_TIMEOUT)
    {
        rx_idx = 0;
    }
    rx_last_tick = now;

    /* --- State 0: 寻找帧头 E9 --- */
    if (rx_idx == 0)
    {
        if (ch == GIMBAL_RECV_HEAD)
        {
            rx_buf[0] = ch;
            rx_idx = 1;
        }
        return;
    }

    /* --- State 1: 填充包体 --- */
    rx_buf[rx_idx++] = ch;

    if (rx_idx < GIMBAL_RECV_SIZE)
    {
        return;   /* 还没收满 50 字节 */
    }

    /* --- State 2: 收满, 校验帧尾 --- */
    if (rx_buf[GIMBAL_RECV_SIZE - 1] == GIMBAL_RECV_TAIL)  /* 0x9E */
    {
        /* 解析 12 个 float */
        for (uint8_t i = 0; i < GIMBAL_FLOAT_COUNT; i++)
        {
            GimbalFloat_u f;
            f.Bytes[0] = rx_buf[1 + i * 4 + 0];
            f.Bytes[1] = rx_buf[1 + i * 4 + 1];
            f.Bytes[2] = rx_buf[1 + i * 4 + 2];
            f.Bytes[3] = rx_buf[1 + i * 4 + 3];
            rx_data[i] = f.FloatVal;
        }

        gimbal_recv_flag = 1;   /* 通知主循环: 有新数据 */
        rx_idx = 0;
        return;
    }

    /* --- 帧尾错误: 在已收缓冲区里搜索下一个 E9 --- */
    uint8_t k;
    for (k = 1; k < GIMBAL_RECV_SIZE; k++)
    {
        if (rx_buf[k] == GIMBAL_RECV_HEAD)
            break;
    }

    if (k < GIMBAL_RECV_SIZE)
    {
        /* 找到了, 把从 k 开始的数据搬到缓冲开头 */
        uint8_t n = GIMBAL_RECV_SIZE - k;
        for (uint8_t i = 0; i < n; i++)
        {
            rx_buf[i] = rx_buf[k + i];
        }
        rx_idx = n;
    }
    else
    {
        /* 整个缓冲都没有 E9, 彻底复位 */
        rx_idx = 0;
    }
}

/* ===================== 应用接收数据 ===================== */

/**
 * @brief 在主循环中检测到 gimbal_recv_flag != 0 后调用,
 *        将 rx_data 写入 gimbalPid[], 实现从云台同步参数
 */
void GimbalComm_ApplyRecvData(void)
{
    for (uint8_t i = 0; i < GIMBAL_FLOAT_COUNT; i++)
    {
        gimbalPid[i] = rx_data[i];
    }
    gimbal_recv_flag = 0;
}

/* ===================== HAL UART 接收回调 ===================== */

/**
 * @brief HAL 库弱定义回调, 每收到一个 UART 字节时调用
 *        仅处理 huart1 (菜单↔云台通讯), 其他 UART 不干涉
 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart == &huart1)
    {
        GimbalComm_FeedByte(gimbal_rx_byte);
        /* 重新启动中断接收下一个字节 */
        HAL_UART_Receive_IT(&huart1, &gimbal_rx_byte, 1);
    }
}
