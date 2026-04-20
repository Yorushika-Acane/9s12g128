#include <hidef.h>
#include "derivative.h"
#include "config.h"
#include "hw_clk.h"
#include "hw_gpio.h"
#include "can_service.h"

static void PAD0_Init(void)
{
    ATDDIENL_IEN0 = 1;
    DDR1AD |= 0x01;
    PT1AD &= (unsigned char)(~0x01);
}

static void PAD0_SetSuccess(void)
{
    PT1AD |= 0x01;
}

static void PAD0_SetFail(void)
{
    PT1AD &= (unsigned char)(~0x01);
}
void main(void)
{
    unsigned int rxId;
    unsigned char rxLen;
    unsigned char rxData[8];
    unsigned char ret;

     // �ж�ʹ��
    asm("sei");   // ���ж�

    Pin_Init();
    PLL_Init();
    CAN_Init();
    PAD0_Init();
    PAD0_SetFail();


    for(;;)
    {
        ret = CAN_Receive(&rxId, rxData, &rxLen);
        if(ret == 1)
        {
            CAN_Send(rxId, rxData, rxLen);
        }

        __RESET_WATCHDOG();
    }
}