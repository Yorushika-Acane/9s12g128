#include "hw_can.h"
#include "derivative.h"
#include "config.h"

#define CAN_WAIT_LIMIT 60000U

void can_init(void)
{
    CANCTL1_CANE = 1;
    CANCTL0_INITRQ = 1;
    while(!CANCTL1_INITAK);

    CANCTL1_CLKSRC = 1;
    CANCTL1_LOOPB = 0;
    CANCTL1_LISTEN = 0;

    CANBTR0 = CFG_CANBTR0;
    CANBTR1 = CFG_CANBTR1;

    CANIDAC = 0x00;
    CANIDAR0 = 0x00;
    CANIDAR1 = 0x00;
    CANIDAR2 = 0x00;
    CANIDAR3 = 0x00;
    CANIDMR0 = 0xFF;
    CANIDMR1 = 0xFF;
    CANIDMR2 = 0xFF;
    CANIDMR3 = 0xFF;

    CANRIER = 0x00;
    CANTIER = 0x00;

    CANTBSEL = 0x01;
    CANTXIDR0 = 0x00;
    CANTXIDR1 = 0x00;
    CANTXIDR2 = 0x00;
    CANTXIDR3 = 0x00;
    CANTXDLR = 0x00;

    CANRFLG = 0x01;

    CANCTL0_INITRQ = 0;
    while(CANCTL1_INITAK);
}

unsigned char can_send_frame(unsigned int id, const unsigned char *data, unsigned char len)
{
    unsigned char i;
    unsigned int wait;

    if(len > CAN_DATA_LEN_MAX)
        len = CAN_DATA_LEN_MAX;

    wait = CAN_WAIT_LIMIT;
    while((CANTFLG & 1) == 0)
    {
        if(wait-- == 0)
            return 0;
    }

    CANTBSEL = 0x01;
    CANTXIDR0 = (unsigned char)(id >> 3);
    CANTXIDR1 = (unsigned char)(id << 5);
    CANTXIDR2 = 0x00;
    CANTXIDR3 = 0x00;
    CANTXDLR = len & 0x0F;

    for(i = 0; i < len; i++)
    {
        CANTXDSR_ARR[i] = data[i];
    }

    CANTFLG = 0x01;
    return 1;
}

unsigned char can_receive_frame(unsigned int *id, unsigned char *data, unsigned char *len)
{
    unsigned char i;
    unsigned char rx_len;

    if((CANRFLG & 1) == 0)
        return 0;

    *id = ((unsigned int)CANRXIDR0 << 3) | (CANRXIDR1 >> 5);
    rx_len = CANRXDLR & 0x0F;

    if(rx_len > CAN_DATA_LEN_MAX)
        rx_len = CAN_DATA_LEN_MAX;

    for(i = 0; i < rx_len; i++)
    {
        data[i] = CANRXDSR_ARR[i];
    }

    *len = rx_len;
    CANRFLG = 1;
    return 1;
}
