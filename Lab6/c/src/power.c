#include "power.h"

#include "config.h"
#include "peripheral.h"
#include "util.h"

/***** Private constants *****/

#define PM_PASSWORD        0x5A000000
#define PM_RSTC_FULL_RESET 0x00000020

/***** Private types *****/

/***** Private data *****/

/***** Private function declarations *****/

/***** Function implementations *****/

void power_reboot(void)
{
    put32(PM_RSTC, PM_PASSWORD | PM_RSTC_FULL_RESET);
    data_memory_barrier();
    put32(PM_WDOG, PM_PASSWORD | CONFIG_REBOOT_TICKS);
    data_sync_barrier();

    system_halt();
}
