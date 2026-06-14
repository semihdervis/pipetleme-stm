// Simple CAN helper (init, recv, send, echo)
#ifndef CAN_HELPER_H
#define CAN_HELPER_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f1xx_hal.h"
#include <stdint.h>

typedef struct
{
    CAN_HandleTypeDef *hcan;
    CAN_RxHeaderTypeDef rx_header;
    CAN_TxHeaderTypeDef tx_header;
    uint8_t rx_data[8];
    uint8_t tx_data[8];
} CanHelper;

void CanHelper_Init(CanHelper *ctx, CAN_HandleTypeDef *hcan);
uint8_t CanHelper_Recv(CanHelper *ctx, uint8_t *cmd_id, int32_t *cmd_value);
void CanHelper_Send(CanHelper *ctx, uint8_t cmd_id, int32_t val);
void CanHelper_EchoProcess(CanHelper *ctx, uint32_t delay_ms);

#ifdef __cplusplus
}
#endif

#endif // CAN_HELPER_H
