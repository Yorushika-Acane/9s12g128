/* main.c - 应用主入口 */
#include "can_app.h"

void main(void)
{
    can_app_init();

    for(;;)
    {
        can_app_process();
    }
}
