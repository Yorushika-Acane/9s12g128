#include "hw_clk.h"
#include <hidef.h>
#include "derivative.h"
#include "config.h"

void PLL_Init(void)
{
    DDRE &= ~0x03;

    CPMUPROT = 0x26;
    CPMUCLKS_PLLSEL = 0;
    CPMUOSC_OSCE = 1;

    _asm(nop);
    _asm(nop);

    CPMUSYNR    = CFG_CPMUSYNR;
    CPMUREFDIV  = CFG_CPMUREFDIV;
    CPMUPOSTDIV = CFG_CPMUPOSTDIV;

    while(!CPMUFLG_LOCK);

    CPMUCLKS_PLLSEL = 1;
    CPMUPROT = 0x00;
}