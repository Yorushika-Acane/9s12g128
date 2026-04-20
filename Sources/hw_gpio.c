#include "hw_gpio.h"
#include <hidef.h>
#include "derivative.h"
#include "config.h"

void Pin_Init(void)
{
    // CAN STB 输出低电平（正常工作）
    CAN_STB_DDR |= CAN_STB_PIN;
    CAN_STB_PORT &= ~CAN_STB_PIN;

    // CAN RX 输入
    CAN_RX_DDR &= ~CAN_RX_PIN;

    // CAN TX 输出
    CAN_TX_DDR |= CAN_TX_PIN;
    

}