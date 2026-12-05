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

void HAL_TIM_MspPostInit(TIM_HandleTypeDef *htim);

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define PED_BTN_Pin GPIO_PIN_13
#define PED_BTN_GPIO_Port GPIOC
#define PED_BTN_EXTI_IRQn EXTI15_10_IRQn
#define NIGHT_SW_Pin GPIO_PIN_0
#define NIGHT_SW_GPIO_Port GPIOC
#define LED_NS_G_Pin GPIO_PIN_0
#define LED_NS_G_GPIO_Port GPIOB
#define LED_NS_Y_Pin GPIO_PIN_1
#define LED_NS_Y_GPIO_Port GPIOB
#define LED_NS_R_Pin GPIO_PIN_2
#define LED_NS_R_GPIO_Port GPIOB
#define EMERG_BTN_Pin GPIO_PIN_10
#define EMERG_BTN_GPIO_Port GPIOB
#define EMERG_BTN_EXTI_IRQn EXTI15_10_IRQn
#define LED_EW_G_Pin GPIO_PIN_3
#define LED_EW_G_GPIO_Port GPIOB
#define LED_EW_Y_Pin GPIO_PIN_4
#define LED_EW_Y_GPIO_Port GPIOB
#define LED_EW_R_Pin GPIO_PIN_5
#define LED_EW_R_GPIO_Port GPIOB
#define EMERG_LED_Pin GPIO_PIN_7
#define EMERG_LED_GPIO_Port GPIOB

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
