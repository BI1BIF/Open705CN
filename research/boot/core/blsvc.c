/* Temporary ABI 1 acknowledgement for a bench boot only. Do not touch the
 * upstream attempt table at 0x0F0000: it is part of the other application here.
 * This flag is volatile and deliberately cannot permanently accept an OTA. */
#include <stdint.h>
__attribute__((section(".blsvc"),used,noinline))
int blsvc_confirm(void){
    volatile uint32_t *p=(volatile uint32_t*)0x20004080u;
    if(*p==0x4f4b3735u)return 1;
    *p=0x4f4b3735u;
    return 0;
}
