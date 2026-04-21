/* can_app.c - CAN应用层, 含UDS诊断路由 */
#include "can_app.h"
#include "../hal/hw_can.h"
#include "../hal/hw_gpio.h"
#include "../hal/hw_clk.h"
#include "../hal/hw_timer.h"
#include "../middleware/uds_tp.h"
#include "../middleware/uds_core.h"

void can_app_init(void)
{
    gpio_init();
    pll_init();
    timer_init();
    can_init();
    uds_init();
}

void can_app_process(void)
{
    unsigned int rx_id;
    unsigned char rx_data[8];
    unsigned char rx_len;

    if(can_receive_frame(&rx_id, rx_data, &rx_len))
    {
        if(rx_id == UDS_REQ_ID)
        {
            uds_tp_on_can_rx(rx_data, rx_len);
        }
        else
        {
            can_send_frame(rx_id, rx_data, rx_len);
        }
    }

    uds_tp_process();
    uds_process();
}
