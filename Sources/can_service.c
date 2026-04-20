#include "can_service.h"
#include <hidef.h>
#include "derivative.h"
#include "config.h"

#define CAN_WAIT_LIMIT 60000

void CAN_Init(void)
{
    CANCTL1_CANE = 1;
    CANCTL0_INITRQ = 1;
    while(!CANCTL1_INITAK);

    CANCTL1_CLKSRC = 1;
    CANCTL1_LOOPB = 0;
    CANCTL1_LISTEN = 0;

    CANBTR0 = CFG_CANBTR0;
    CANBTR1 = CFG_CANBTR1;

    //CANIDAC = 0x10;
    CANIDAC = 0x00;
    CANIDAR0 = 0x00;
    CANIDAR1 = 0x00;
    CANIDAR2 = 0x00;
    CANIDAR3 = 0x00;
    CANIDMR0 = 0x00;  // 掩码为0，接收所有ID
    CANIDMR1 = 0x00;
    CANIDMR2 = 0x00;
    CANIDMR3 = 0x00;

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

unsigned char CAN_Send(unsigned int id, unsigned char *data, unsigned char len)
{
    unsigned char i;
    unsigned int wait;

    if(len > 8)
        len = 8;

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

    for(i=0; i<len; i++)
    {
        CANTXDSR_ARR[i] = data[i];
    }

    CANTFLG = 0x01;
    return 1;
}

unsigned char CAN_Receive(unsigned int *id, unsigned char *data, unsigned char *len)
{
    unsigned char i;
    unsigned char rxLen;

    if((CANRFLG & 1) == 0)
        return 0;

    *id = ((unsigned int)CANRXIDR0 << 3) | (CANRXIDR1 >> 5);
    rxLen = CANRXDLR & 0x0F;

    if(rxLen > 8)
        rxLen = 8;

    for(i=0; i<rxLen; i++)
    {
        data[i] = CANRXDSR_ARR[i];
    }

    *len = rxLen;
    CANRFLG = 1;
    return 1;
}