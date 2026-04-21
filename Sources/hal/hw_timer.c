/* hw_timer.c - RTI定时器实现, 提供1ms时基 */
#include "hw_timer.h"
#include "derivative.h"

static volatile unsigned long s_tick_ms;

#pragma CODE_SEG __NEAR_SEG NON_BANKED
interrupt void rti_isr(void)
{
    CPMUFLG_RTIF = 1;
    s_tick_ms++;
}
#pragma CODE_SEG DEFAULT

void timer_init(void)
{
    s_tick_ms = 0;
    CPMURTI = 0x07;      /* RTR=0000111, ~1.024ms @ 8MHz OSC */
    CPMUINT_RTIE = 1;    /* 使能RTI中断 */
}

unsigned long timer_get_ms(void)
{
    unsigned long val;
    CPMUINT_RTIE = 0;    /* 关中断读, 防止读撕裂 */
    val = s_tick_ms;
    CPMUINT_RTIE = 1;    /* 重新使能 */
    return val;
}
