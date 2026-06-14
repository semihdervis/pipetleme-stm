/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f1xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "TMC5160_Regs.h"
#include "can_registers.h"
#include "TMC5160.h"


#define LED_OFF     0
#define LED_ON      1
#define LED_BLINK   2
#define LED_TEMP_ON 3 
#define LED_TEMP_ON2  4



/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */
void set_led_mode(uint8_t mode);
void send_CAN(void);
uint8_t CAN_Receive(void);
/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define TMC_CS_Pin GPIO_PIN_4
#define TMC_CS_GPIO_Port GPIOA
#define DRV_EN_Pin GPIO_PIN_0
#define DRV_EN_GPIO_Port GPIOB
#define State_LED2_Pin GPIO_PIN_1
#define State_LED2_GPIO_Port GPIOB
#define State_LED_Pin GPIO_PIN_11
#define State_LED_GPIO_Port GPIOB
#define TMC_ENN_Pin GPIO_PIN_14
#define TMC_ENN_GPIO_Port GPIOB

/* USER CODE BEGIN Private defines */

// Debug için CAN verileri - Live Expressions'da görünür olması için
extern volatile uint8_t CAN_RxData_Debug[8];
extern volatile uint8_t CAN_TxData_Debug[8];
extern volatile uint32_t CAN_RxID_Debug;
extern volatile uint8_t CAN_RxDLC_Debug;
extern volatile uint32_t CAN_RxCount_Debug;

// CAN RxData dizisi - Live Expressions için extern tanımı
extern volatile uint8_t RxData[8];
extern volatile uint8_t TxData[8];

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
