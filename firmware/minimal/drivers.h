/* The drivers of the minimal program. Each gives the same: its interrupt lines, `init`,
 * `start` and `stop`, the interrupt handlers, and a letter for every callback. LENGTH
 * and GAP_FIRST let the 8000 gaps pass over the end of the transfer.
 */
#if defined(UART) || defined(USART) || defined(IRDA) || defined(SMARTCARD)
static const IRQn_Type lines[] = { USART3_IRQn, DMA1_Channel2_IRQn };
static void usart3(uint32_t mode)
{
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_USART3_CLK_ENABLE();
  __HAL_RCC_USART3_FORCE_RESET();
  __HAL_RCC_USART3_RELEASE_RESET();
  pins(GPIOB, GPIO_PIN_10, mode, GPIO_AF7_USART3);
  dma_init(&dma, DMA1_Channel2, DMA_REQUEST_2, DMA_MEMORY_TO_PERIPH);
}
#endif

#if defined(UART)
#define LENGTH 8
static UART_HandleTypeDef port;
static HAL_StatusTypeDef init(void)
{
  usart3(GPIO_MODE_AF_PP);
  memset(&port, 0, sizeof(port));
  port.Instance = USART3;
  port.Init = (UART_InitTypeDef){ .BaudRate = 921600, .WordLength = UART_WORDLENGTH_8B,
                                  .StopBits = UART_STOPBITS_1, .Parity = UART_PARITY_NONE,
                                  .Mode = UART_MODE_TX, .HwFlowCtl = UART_HWCONTROL_NONE,
                                  .OverSampling = UART_OVERSAMPLING_16 };
  __HAL_LINKDMA(&port, hdmatx, dma);
  return HAL_UART_Init(&port);
}
static HAL_StatusTypeDef start(uint16_t size) { return HAL_UART_Transmit_DMA(&port, data, size); }
static HAL_StatusTypeDef stop(void) { return HAL_UART_AbortTransmit_IT(&port); }
void USART3_IRQHandler(void) { HAL_UART_IRQHandler(&port); }
void DMA1_Channel2_IRQHandler(void) { HAL_DMA_IRQHandler(&dma); }
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { note('T'); }
void HAL_UART_AbortTransmitCpltCallback(UART_HandleTypeDef *h) { note('A'); }
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h) { note('E'); }

#elif defined(USART)
#define LENGTH 8
static USART_HandleTypeDef port;
static HAL_StatusTypeDef init(void)
{
  usart3(GPIO_MODE_AF_PP);
  memset(&port, 0, sizeof(port));
  port.Instance = USART3;
  port.Init = (USART_InitTypeDef){ .BaudRate = 2500000, .WordLength = USART_WORDLENGTH_8B,
                                   .StopBits = USART_STOPBITS_1, .Parity = USART_PARITY_NONE,
                                   .Mode = USART_MODE_TX, .CLKPolarity = USART_POLARITY_LOW,
                                   .CLKPhase = USART_PHASE_1EDGE, .CLKLastBit = USART_LASTBIT_DISABLE };
  __HAL_LINKDMA(&port, hdmatx, dma);
  return HAL_USART_Init(&port);
}
static HAL_StatusTypeDef start(uint16_t size) { return HAL_USART_Transmit_DMA(&port, data, size); }
static HAL_StatusTypeDef stop(void) { return HAL_USART_Abort_IT(&port); }
void USART3_IRQHandler(void) { HAL_USART_IRQHandler(&port); }
void DMA1_Channel2_IRQHandler(void) { HAL_DMA_IRQHandler(&dma); }
void HAL_USART_TxCpltCallback(USART_HandleTypeDef *h) { note('T'); }
void HAL_USART_AbortCpltCallback(USART_HandleTypeDef *h) { note('A'); }
void HAL_USART_ErrorCallback(USART_HandleTypeDef *h) { note('E'); }
void HAL_USART_RxCpltCallback(USART_HandleTypeDef *h) { note('O'); }
void HAL_USART_TxRxCpltCallback(USART_HandleTypeDef *h) { note('O'); }

#elif defined(IRDA)
#define LENGTH 3
#define GAP_FIRST 3000
static IRDA_HandleTypeDef port;
static HAL_StatusTypeDef init(void)
{
  usart3(GPIO_MODE_AF_PP);
  memset(&port, 0, sizeof(port));
  port.Instance = USART3;
  port.Init = (IRDA_InitTypeDef){ .BaudRate = 115200, .WordLength = IRDA_WORDLENGTH_8B,
                                  .Parity = IRDA_PARITY_NONE, .Mode = IRDA_MODE_TX,
                                  .Prescaler = 1, .PowerMode = IRDA_POWERMODE_NORMAL };
  __HAL_LINKDMA(&port, hdmatx, dma);
  return HAL_IRDA_Init(&port);
}
static HAL_StatusTypeDef start(uint16_t size) { return HAL_IRDA_Transmit_DMA(&port, data, size); }
static HAL_StatusTypeDef stop(void) { return HAL_IRDA_AbortTransmit_IT(&port); }
void USART3_IRQHandler(void) { HAL_IRDA_IRQHandler(&port); }
void DMA1_Channel2_IRQHandler(void) { HAL_DMA_IRQHandler(&dma); }
void HAL_IRDA_TxCpltCallback(IRDA_HandleTypeDef *h) { note('T'); }
void HAL_IRDA_AbortTransmitCpltCallback(IRDA_HandleTypeDef *h) { note('A'); }
void HAL_IRDA_ErrorCallback(IRDA_HandleTypeDef *h) { note('E'); }

#elif defined(SMARTCARD)
#define LENGTH 3
#define GAP_FIRST 4000
static SMARTCARD_HandleTypeDef port;
static HAL_StatusTypeDef init(void)
{
  usart3(GPIO_MODE_AF_OD);
  memset(&port, 0, sizeof(port));
  port.Instance = USART3;
  port.Init = (SMARTCARD_InitTypeDef){
    .BaudRate = 115200, .WordLength = SMARTCARD_WORDLENGTH_9B, .StopBits = SMARTCARD_STOPBITS_1_5,
    .Parity = SMARTCARD_PARITY_EVEN, .Mode = SMARTCARD_MODE_TX, .CLKPolarity = SMARTCARD_POLARITY_LOW,
    .CLKPhase = SMARTCARD_PHASE_1EDGE, .CLKLastBit = SMARTCARD_LASTBIT_DISABLE,
    .OneBitSampling = SMARTCARD_ONE_BIT_SAMPLE_DISABLE, .Prescaler = 10,
    .NACKEnable = SMARTCARD_NACK_DISABLE, .TimeOutEnable = SMARTCARD_TIMEOUT_DISABLE };
  __HAL_LINKDMA(&port, hdmatx, dma);
  return HAL_SMARTCARD_Init(&port);
}
static HAL_StatusTypeDef start(uint16_t size) { return HAL_SMARTCARD_Transmit_DMA(&port, data, size); }
static HAL_StatusTypeDef stop(void) { return HAL_SMARTCARD_AbortTransmit_IT(&port); }
void USART3_IRQHandler(void) { HAL_SMARTCARD_IRQHandler(&port); }
void DMA1_Channel2_IRQHandler(void) { HAL_DMA_IRQHandler(&dma); }
void HAL_SMARTCARD_TxCpltCallback(SMARTCARD_HandleTypeDef *h) { note('T'); }
void HAL_SMARTCARD_AbortTransmitCpltCallback(SMARTCARD_HandleTypeDef *h) { note('A'); }
void HAL_SMARTCARD_ErrorCallback(SMARTCARD_HandleTypeDef *h) { note('E'); }

#elif defined(SPI)
#define LENGTH 16
static const IRQn_Type lines[] = { SPI2_IRQn, DMA1_Channel4_IRQn, DMA1_Channel5_IRQn };
static SPI_HandleTypeDef port;
static HAL_StatusTypeDef init(void)
{
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_SPI2_CLK_ENABLE();
  __HAL_RCC_SPI2_FORCE_RESET();
  __HAL_RCC_SPI2_RELEASE_RESET();
  pins(GPIOB, GPIO_PIN_13 | GPIO_PIN_15, GPIO_MODE_AF_PP, GPIO_AF5_SPI2);
  dma_init(&dma, DMA1_Channel5, DMA_REQUEST_1, DMA_MEMORY_TO_PERIPH);
  dma_init(&dma_rx, DMA1_Channel4, DMA_REQUEST_1, DMA_PERIPH_TO_MEMORY);
  memset(&port, 0, sizeof(port));
  port.Instance = SPI2;
  port.Init = (SPI_InitTypeDef){ .Mode = SPI_MODE_MASTER, .Direction = SPI_DIRECTION_2LINES,
                                 .DataSize = SPI_DATASIZE_8BIT, .CLKPolarity = SPI_POLARITY_LOW,
                                 .CLKPhase = SPI_PHASE_1EDGE, .NSS = SPI_NSS_SOFT,
                                 .BaudRatePrescaler = SPI_BAUDRATEPRESCALER_32,
                                 .FirstBit = SPI_FIRSTBIT_MSB, .TIMode = SPI_TIMODE_DISABLE,
                                 .CRCCalculation = SPI_CRCCALCULATION_DISABLE, .CRCPolynomial = 7,
                                 .NSSPMode = SPI_NSS_PULSE_DISABLE };
  __HAL_LINKDMA(&port, hdmatx, dma);
  __HAL_LINKDMA(&port, hdmarx, dma_rx);
  return HAL_SPI_Init(&port);
}
static HAL_StatusTypeDef start(uint16_t size) { return HAL_SPI_TransmitReceive_DMA(&port, data, received, size); }
static HAL_StatusTypeDef stop(void) { return HAL_SPI_Abort_IT(&port); }
void SPI2_IRQHandler(void) { HAL_SPI_IRQHandler(&port); }
void DMA1_Channel4_IRQHandler(void) { HAL_DMA_IRQHandler(&dma_rx); }
void DMA1_Channel5_IRQHandler(void) { HAL_DMA_IRQHandler(&dma); }
void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *h) { note('T'); }
void HAL_SPI_AbortCpltCallback(SPI_HandleTypeDef *h) { note('A'); }
void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *h) { note('E'); }
void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *h) { note('O'); }
void HAL_SPI_RxCpltCallback(SPI_HandleTypeDef *h) { note('O'); }
#else
#error "select a driver"
#endif

#ifndef GAP_FIRST
#define GAP_FIRST 0
#endif
