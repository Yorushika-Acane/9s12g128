#include "hw_gpio.h"
#include "derivative.h"
#include "config.h"

void gpio_init(void)
{
    CAN_STB_DDR |= CAN_STB_PIN;
    CAN_STB_PORT &= ~CAN_STB_PIN;

    CAN_RX_DDR &= ~CAN_RX_PIN;
    CAN_TX_DDR |= CAN_TX_PIN;
}
