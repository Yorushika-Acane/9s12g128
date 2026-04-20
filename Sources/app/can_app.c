#include "can_app.h"
#include "../hal/hw_can.h"
#include "../hal/hw_gpio.h"
#include "../hal/hw_clk.h"

void can_app_init(void)
{
    gpio_init();
    pll_init();
    can_init();
}

void can_app_process(void)
{
    unsigned int rx_id;
    unsigned char rx_data[8];
    unsigned char rx_len;

    if(can_receive_frame(&rx_id, rx_data, &rx_len))
    {
        can_send_frame(rx_id, rx_data, rx_len);
    }
}
