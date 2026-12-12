/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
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
#include "stm32f4xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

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

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define V_BT_Pin GPIO_PIN_0
#define V_BT_GPIO_Port GPIOA
#define V_12V_Pin GPIO_PIN_1
#define V_12V_GPIO_Port GPIOA
#define V_5V_Pin GPIO_PIN_2
#define V_5V_GPIO_Port GPIOA
#define LED_PB0_Pin GPIO_PIN_0
#define LED_PB0_GPIO_Port GPIOB
#define LED_PB1_Pin GPIO_PIN_1
#define LED_PB1_GPIO_Port GPIOB
#define EN_12V_Pin GPIO_PIN_10
#define EN_12V_GPIO_Port GPIOB
#define CH224Q_PG_Pin GPIO_PIN_14
#define CH224Q_PG_GPIO_Port GPIOB
#define BT_CHRG_Pin GPIO_PIN_8
#define BT_CHRG_GPIO_Port GPIOB
#define BT_CHRG_EXTI_IRQn EXTI9_5_IRQn
#define BT_DONE_Pin GPIO_PIN_9
#define BT_DONE_GPIO_Port GPIOB
#define BT_DONE_EXTI_IRQn EXTI9_5_IRQn

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
