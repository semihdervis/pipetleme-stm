/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "TMC5160.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define TMC_ENN_ACTIVELOW  1U

/* === Bu kartin CAN adresi ===========================================
   Her karta farkli deger verip ayri ayri derleyip yukle:
     Kart 1 -> 0x101,  Kart 2 -> 0x102,  Kart 3 -> 0x103
   Yanit ID'si otomatik olarak +0x100 olur (0x201 / 0x202 / 0x203).
   Kart sadece kendi NODE_RX_ID'sine gelen mesajlari isler. */
#define NODE_RX_ID  0x101U
#define NODE_TX_ID  (NODE_RX_ID + 0x100U)
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
CAN_HandleTypeDef hcan;

SPI_HandleTypeDef hspi1;

TIM_HandleTypeDef htim2;

/* USER CODE BEGIN PV */

volatile uint8_t RxData[8] = {0};
volatile uint8_t TxData[8] = {0};



CAN_RxHeaderTypeDef RxHeader;
CAN_TxHeaderTypeDef TxHeader;
uint32_t TxMailbox;

static uint8_t sensor_periodic_enabled = 0;
static uint32_t sensor_periodic_timer = 0;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_CAN_Init(void);
static void MX_TIM2_Init(void);
static void MX_SPI1_Init(void);
/* USER CODE BEGIN PFP */
uint8_t CAN_Receive(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static TMC5160_Handle tmc;
static TMC5160_Config test_config;
static uint8_t driver_ready = 0;
static uint8_t move_issued = 0;
static int32_t target_pos = 0;
static uint8_t waiting = 0U;
static uint32_t last_pos_ms = 0U;
static uint32_t last_wait_ms = 0U;
static uint32_t last_fault_ms = 0U;
static uint8_t disable_limit_mirror = 1U;
static uint32_t last_read_ms = 0U;
static uint32_t loop_counter = 0U;
static uint8_t recovery_done = 0U;
static uint32_t last_recover_ms = 0U;
static uint8_t recover_attempts = 0U;

typedef struct
{
  uint32_t ioin;
  uint32_t gstat;
  uint32_t drv_status;
  uint32_t ramp_stat;
  int32_t xactual;
  int32_t xtarget;
  int32_t vactual;
  uint32_t rampmode;
  uint32_t gconf;
  uint32_t chopconf;
  uint32_t ihold_irun;
  uint32_t pwmconf;
  uint32_t tpowerdown;
  uint32_t tpwmthrs;
  uint32_t sw_mode;
} TMC5160_Readback;

volatile TMC5160_Readback tmc_rd = {0};

/* ----------------------------------------------------------------------------
 * Basit hareket testi (CAN'siz):
 *   Motoru OSC_DISTANCE kadar ileri, sonra geri (0'a) gonderip surekli tekrarlar.
 *
 *   CHOPCONF.mres = 4 oldugundan 1 tam adim = 16 microstep'tir ve XTARGET
 *   konumu microstep cinsinden sayar. Bu yuzden "300 adim" = 300 * 16 = 4800
 *   microstep konum farki olarak ayarlandi.
 *   Eger 300'u dogrudan ham konum (microstep) olarak istersen
 *   OSC_USTEPS_PER_FULLSTEP degerini 1 yap.
 * -------------------------------------------------------------------------- */
#define OSC_USTEPS_PER_FULLSTEP  16
#define OSC_FULLSTEPS            300
#define OSC_DISTANCE  ((int32_t)((int32_t)OSC_FULLSTEPS * OSC_USTEPS_PER_FULLSTEP))

static int32_t osc_target = 0;
static uint8_t osc_started = 0U;
static uint8_t osc_enabled = 0U;   /* CAN ile 1=baslat / 0=durdur */

static void App_MotorOscillate_Start(void)
{
  osc_enabled = 1U;
  osc_started = 0U;   /* bir sonraki Process cagrisinda hareketi yeniden baslat */
}

static void App_MotorOscillate_Stop(void)
{
  osc_enabled = 0U;
  osc_started = 0U;
  /* Yumusak durus: VMAX=0 yazinca motor rampa ile yavaslayip durur */
  TMC5160_RegWrite(&tmc, TMC5160_REG_VMAX, 0U);
}

static void App_MotorOscillate_Process(void)
{
  uint32_t now_ms = HAL_GetTick();

  if (!driver_ready || !osc_enabled) {
    return;
  }

  /* Ilk cagri: ilk hareketi baslat (0 -> +OSC_DISTANCE) */
  if (!osc_started) {
    TMC5160_RegWrite(&tmc, TMC5160_REG_SW_MODE, 0U);          /* limit switch'leri kapat */
    TMC5160_RegWrite(&tmc, TMC5160_REG_VMAX, tmc.config.vmax);
    osc_target = OSC_DISTANCE;
    TMC5160_PositionCommand(&tmc, osc_target);
    osc_started = 1U;
    last_pos_ms = now_ms;
    return;
  }

  /* 20 ms'de bir hedefe ulasildi mi diye bak; ulasildiysa yon degistir */
  if ((now_ms - last_pos_ms) >= 20U) {
    last_pos_ms = now_ms;
    TMC5160_RAMP_STAT_t rs;
    rs.val = TMC5160_RegRead(&tmc, TMC5160_REG_RAMP_STAT);
    if (rs.b.position_reached) {
      osc_target = (osc_target != 0) ? 0 : OSC_DISTANCE;
      TMC5160_PositionCommand(&tmc, osc_target);
    }
  }
}

static void App_Test_Process(void)
{
  uint32_t now_ms = HAL_GetTick();
  loop_counter++;

  /* CAN verisinden hedef pozisyonu parse et:
     RxData[0..3] big-endian int32 olarak hedef pozisyon.
     Örnek: cansend can0 101#0000006400000098 → konum=100
     RxData[7]==0x98 tetikleyici byte olarak korunuyor. */
  int32_t new_target = (int32_t)(
      ((uint32_t)RxData[0] << 24) |
      ((uint32_t)RxData[1] << 16) |
      ((uint32_t)RxData[2] <<  8) |
      ((uint32_t)RxData[3]      )
  );

  if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_0) == GPIO_PIN_RESET) {
    int32_t xactual = (int32_t)TMC5160_RegRead(&tmc, TMC5160_REG_XACTUAL);
    if (new_target > xactual)
      new_target = xactual;
  }

  if (new_target != target_pos) {
    target_pos = new_target;
    move_issued = 0U;
    waiting = 0U;
  }

  if (!move_issued && !waiting) {
    TMC5160_RegWrite(&tmc, TMC5160_REG_SW_MODE, 0U);
    TMC5160_RegWrite(&tmc, TMC5160_REG_VMAX, tmc.config.vmax);
    TMC5160_PositionCommand(&tmc, target_pos);
    move_issued = 1U;
  }

  if ((now_ms - last_read_ms) >= 200U || (now_ms == 0U && (loop_counter % 10000U) == 0U)) {
    last_read_ms = now_ms;
    tmc_rd.ioin = TMC5160_RegRead(&tmc, TMC5160_REG_IOIN);
    tmc_rd.gstat = TMC5160_RegRead(&tmc, TMC5160_REG_GSTAT);
    tmc_rd.drv_status = TMC5160_RegRead(&tmc, TMC5160_REG_DRV_STATUS);
    tmc_rd.ramp_stat = TMC5160_RegRead(&tmc, TMC5160_REG_RAMP_STAT);
    tmc_rd.xactual = (int32_t)TMC5160_RegRead(&tmc, TMC5160_REG_XACTUAL);
    tmc_rd.xtarget = (int32_t)TMC5160_RegRead(&tmc, TMC5160_REG_XTARGET);
    tmc_rd.vactual = (int32_t)TMC5160_RegRead(&tmc, TMC5160_REG_VACTUAL);
    tmc_rd.rampmode = TMC5160_RegRead(&tmc, TMC5160_REG_RAMPMODE);
    tmc_rd.gconf = TMC5160_RegRead(&tmc, TMC5160_REG_GCONF);
    tmc_rd.chopconf = TMC5160_RegRead(&tmc, TMC5160_REG_CHOPCONF);
    tmc_rd.ihold_irun = TMC5160_RegRead(&tmc, TMC5160_REG_IHOLD_IRUN);
    tmc_rd.pwmconf = TMC5160_RegRead(&tmc, TMC5160_REG_PWMCONF);
    tmc_rd.tpowerdown = TMC5160_RegRead(&tmc, TMC5160_REG_TPOWERDOWN);
    tmc_rd.tpwmthrs = TMC5160_RegRead(&tmc, TMC5160_REG_TPWMTHRS);
    tmc_rd.sw_mode = TMC5160_RegRead(&tmc, TMC5160_REG_SW_MODE);
  }

  /*
  if ((tmc_rd.gstat & 0x7U) != 0U) {
    if (recover_attempts < 3U && (now_ms - last_recover_ms) >= 500U) {
      last_recover_ms = now_ms;
      TMC5160_DriverDisable(&tmc);
      TMC5160_RegWrite(&tmc, TMC5160_REG_GSTAT, 0x7U);
      TMC5160_ConfigApply(&tmc);
      TMC5160_DriverEnable(&tmc);
      recover_attempts++;
    }
    recovery_done = 0U;
  } else {
    recovery_done = 1U;
  }
  */

  if (!driver_ready) {
    return;
  }

  if (move_issued && (now_ms - last_pos_ms) >= 20U) {
    TMC5160_RAMP_STAT_t rs;
    last_pos_ms = now_ms;
    rs.val = TMC5160_RegRead(&tmc, TMC5160_REG_RAMP_STAT);
    if (rs.b.position_reached) {
      move_issued = 0U;
    }
  }
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (disable_limit_mirror) {
    return;
  }
  if (GPIO_Pin == GPIO_PIN_0) {
    GPIO_PinState st = HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_0);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, st);
  } else if (GPIO_Pin == GPIO_PIN_1) {
    GPIO_PinState st = HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_1);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_3, st);
  }
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_CAN_Init();
  MX_TIM2_Init();
  MX_SPI1_Init();
  /* USER CODE BEGIN 2 */
  {
    TMC5160_LinkConfig link_cfg;
    link_cfg.spi = &hspi1;
    link_cfg.cs_port = TMC_CS_GPIO_Port;
    link_cfg.cs_pin = TMC_CS_Pin;
    link_cfg.enn_port = TMC_ENN_GPIO_Port;
    link_cfg.enn_pin = TMC_ENN_Pin;
    link_cfg.enn_active_low = TMC_ENN_ACTIVELOW;
    link_cfg.spi_timeout_ms = 0U; 

    if (TMC5160_DeviceInit(&tmc, &link_cfg) == TMC5160_INIT_OK) {
      test_config = TMC5160_ConfigDefault;
      test_config.sw_mode.val = 0U;
      TMC5160_DeviceActivate(&tmc, &test_config);
      HAL_GPIO_WritePin(TMC_ENN_GPIO_Port, TMC_ENN_Pin,
                        TMC_ENN_ACTIVELOW ? GPIO_PIN_RESET : GPIO_PIN_SET);
      driver_ready = 1;
      TMC5160_RegWrite(&tmc, TMC5160_REG_SW_MODE, 0U);
      TMC5160_RegWrite(&tmc, TMC5160_REG_XACTUAL, 0U);
      target_pos = 0;
      move_issued = 0U;
      waiting = 0U;
      last_pos_ms = HAL_GetTick();
    }
  }
  // Release stop inputs (active-low) for basic motion test
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2|GPIO_PIN_3, GPIO_PIN_SET);

  TxHeader.StdId = NODE_TX_ID;
  TxHeader.ExtId = 0;
  TxHeader.IDE = CAN_ID_STD;
  TxHeader.RTR = CAN_RTR_DATA;
  TxHeader.DLC = 5;
  TxHeader.TransmitGlobalTime = DISABLE;
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
	  /* Motor ileri-geri testi CAN ile baslatilip durdurulur (RxData[7]==0x99).
	     Durum makinesi her donguda ilerlesin diye kosulsuz cagriliyor;
	     osc_enabled=0 iken fonksiyon hemen geri doner. */
	  App_MotorOscillate_Process();

	  uint8_t new_msg = CAN_Receive();

	  if (RxData[7] == 0x98) {
		  App_Test_Process();
	  }

	  /* Motor ileri-geri testi baslat/durdur: RxData[0]=1 baslat, 0 durdur */
	  if (new_msg && RxData[7] == 0x99) {
		  if (RxData[0] == 0x01) {
			  App_MotorOscillate_Start();
		  } else {
			  App_MotorOscillate_Stop();
		  }
		  TxData[0] = 0x99;
		  TxData[1] = (RxData[0] == 0x01) ? 1U : 0U;   /* 1=calisiyor, 0=durdu */
		  TxData[2] = 0x00;
		  TxData[3] = 0x00;
		  TxData[4] = 0x00;
		  TxHeader.DLC = 5;
		  HAL_CAN_AddTxMessage(&hcan, &TxHeader, (uint8_t*)TxData, &TxMailbox);
	  }

	  if (new_msg && RxData[7] == 0xA1) {
		  uint8_t reg = RxData[0];
		  uint32_t val = TMC5160_RegRead(&tmc, reg);
		  TxData[0] = reg;
		  TxData[1] = (uint8_t)(val >> 24);
		  TxData[2] = (uint8_t)(val >> 16);
		  TxData[3] = (uint8_t)(val >>  8);
		  TxData[4] = (uint8_t)(val);
		  TxHeader.DLC = 5;
		  HAL_CAN_AddTxMessage(&hcan, &TxHeader, (uint8_t*)TxData, &TxMailbox);
	  }

	  if (new_msg && RxData[7] == 0xA0) {
		  uint8_t reg = RxData[0];
		  uint32_t val = ((uint32_t)RxData[1] << 24) |
		                 ((uint32_t)RxData[2] << 16) |
		                 ((uint32_t)RxData[3] <<  8) |
		                 ((uint32_t)RxData[4]);
		  TMC5160_RegWrite(&tmc, reg, val);
		  TxData[0] = reg;
		  TxData[1] = (uint8_t)(val >> 24);
		  TxData[2] = (uint8_t)(val >> 16);
		  TxData[3] = (uint8_t)(val >>  8);
		  TxData[4] = (uint8_t)(val);
		  TxHeader.DLC = 5;
		  HAL_CAN_AddTxMessage(&hcan, &TxHeader, (uint8_t*)TxData, &TxMailbox);
	  }

	  if (new_msg && RxData[7] == 0x08) {
		  sensor_periodic_enabled = !sensor_periodic_enabled;
		  sensor_periodic_timer = HAL_GetTick();

		  if (sensor_periodic_enabled) {
			  GPIO_PinState sensor_state = HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_0);
			  TxData[0] = 0x08;
			  TxData[1] = (uint8_t)sensor_state;
			  TxData[2] = 0x00;
			  TxData[3] = 0x00;
			  TxData[4] = 0x00;
			  HAL_CAN_AddTxMessage(&hcan, &TxHeader, (uint8_t*)TxData, &TxMailbox);
			  HAL_GPIO_WritePin(GPIOB, State_LED_Pin,
				  sensor_state == GPIO_PIN_SET ? GPIO_PIN_SET : GPIO_PIN_RESET);
		  } else {
			  HAL_GPIO_WritePin(GPIOB, State_LED_Pin, GPIO_PIN_RESET);
		  }
	  }

	  if (sensor_periodic_enabled && (HAL_GetTick() - sensor_periodic_timer) >= 1000U) {
		  sensor_periodic_timer = HAL_GetTick();
		  GPIO_PinState sensor_state = HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_0);
		  TxData[0] = 0x08;
		  TxData[1] = (uint8_t)sensor_state;
		  TxData[2] = 0x00;
		  TxData[3] = 0x00;
		  TxData[4] = 0x00;
		  HAL_CAN_AddTxMessage(&hcan, &TxHeader, (uint8_t*)TxData, &TxMailbox);
		  HAL_GPIO_WritePin(GPIOB, State_LED_Pin,
			  sensor_state == GPIO_PIN_SET ? GPIO_PIN_SET : GPIO_PIN_RESET);
	  }

  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV2;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief CAN Initialization Function
  * @param None
  * @retval None
  */
static void MX_CAN_Init(void)
{

  /* USER CODE BEGIN CAN_Init 0 */

  /* USER CODE END CAN_Init 0 */

  /* USER CODE BEGIN CAN_Init 1 */

  /* USER CODE END CAN_Init 1 */
  hcan.Instance = CAN1;
  hcan.Init.Prescaler = 18;
  hcan.Init.Mode = CAN_MODE_NORMAL;
  hcan.Init.SyncJumpWidth = CAN_SJW_1TQ;
  hcan.Init.TimeSeg1 = CAN_BS1_2TQ;
  hcan.Init.TimeSeg2 = CAN_BS2_1TQ;
  hcan.Init.TimeTriggeredMode = DISABLE;
  hcan.Init.AutoBusOff = DISABLE;
  hcan.Init.AutoWakeUp = DISABLE;
  hcan.Init.AutoRetransmission = DISABLE;
  hcan.Init.ReceiveFifoLocked = DISABLE;
  hcan.Init.TransmitFifoPriority = DISABLE;
  if (HAL_CAN_Init(&hcan) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN CAN_Init 2 */
  CAN_FilterTypeDef sFilterConfig;
  sFilterConfig.FilterBank           = 0;
  sFilterConfig.FilterMode           = CAN_FILTERMODE_IDMASK;
  sFilterConfig.FilterScale          = CAN_FILTERSCALE_32BIT;
  /* Sadece bu kartin NODE_RX_ID'sine gelen standart cerceveleri kabul et.
     Standart 11-bit ID, 32-bit filtrede bit[31:21]'de oldugu icin <<5 kaydirilir. */
  sFilterConfig.FilterIdHigh         = (uint16_t)(NODE_RX_ID << 5);
  sFilterConfig.FilterIdLow          = 0x0000;
  sFilterConfig.FilterMaskIdHigh     = (uint16_t)(0x7FFU << 5);   /* 11 ID bitinin hepsi eslesmeli */
  sFilterConfig.FilterMaskIdLow      = 0x0000;
  sFilterConfig.FilterFIFOAssignment = CAN_RX_FIFO0;
  sFilterConfig.FilterActivation     = CAN_FILTER_ENABLE;
  if (HAL_CAN_ConfigFilter(&hcan, &sFilterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_CAN_Start(&hcan) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE END CAN_Init 2 */

}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_HIGH;
  hspi1.Init.CLKPhase = SPI_PHASE_2EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_64;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

}

/**
  * @brief TIM2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM2_Init(void)
{

  /* USER CODE BEGIN TIM2_Init 0 */

  /* USER CODE END TIM2_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};

  /* USER CODE BEGIN TIM2_Init 1 */

  /* USER CODE END TIM2_Init 1 */
  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 63999;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 99;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim2) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM2_Init 2 */

  /* USER CODE END TIM2_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2|GPIO_PIN_3|TMC_CS_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, DRV_EN_Pin|State_LED2_Pin|State_LED_Pin|TMC_ENN_Pin
                          |GPIO_PIN_15, GPIO_PIN_RESET);

  /*Configure GPIO pins : PA2 PA3 TMC_CS_Pin */
  GPIO_InitStruct.Pin = GPIO_PIN_2|GPIO_PIN_3|TMC_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : DRV_EN_Pin State_LED2_Pin State_LED_Pin TMC_ENN_Pin
                           PB15 */
  GPIO_InitStruct.Pin = DRV_EN_Pin|State_LED2_Pin|State_LED_Pin|TMC_ENN_Pin
                          |GPIO_PIN_15;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pins : PA11 PA12 */
  GPIO_InitStruct.Pin = GPIO_PIN_11|GPIO_PIN_12;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */
  GPIO_InitStruct.Pin = GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  HAL_NVIC_SetPriority(EXTI0_IRQn, 1, 0);
  HAL_NVIC_EnableIRQ(EXTI0_IRQn);
  HAL_NVIC_SetPriority(EXTI1_IRQn, 1, 0);
  HAL_NVIC_EnableIRQ(EXTI1_IRQn);

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

uint8_t CAN_Receive(void)
{
	if (HAL_CAN_GetRxFifoFillLevel(&hcan, CAN_RX_FIFO0) == 0)
		return 0;
	if (HAL_CAN_GetRxMessage(&hcan, CAN_RX_FIFO0, &RxHeader, (uint8_t*)RxData) == HAL_OK)
		return 1;
	return 0;
}
/**
  * @brief SPI MSP Initialization
  * This function configures the hardware resources used in this example
  * @param hspi: SPI handle pointer
  * @retval None
  */
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
