#include "o705mod.h"
/* Both payloads travel in the signed module table. No user-supplied files. */
__asm__(".pushsection .rodata.atvrx,\"a\"\n.balign 4\natv_pair:\n"
        ".incbin \"../modules/atvrx/ATV44.RBF\"\n.balign 4\n"
        ".incbin \"../modules/atvrx/ATV44.LDR\"\n.popsection\n");
extern const unsigned char atv_pair[];
static int init(const struct o705_modapi *api){o705_api=api;return api->abi==O705_MODAPI_ABI?0:-1;}
static void fini(void){}
O705_MODULE("ATVRX","1.11.52",init,fini,atv_pair,1,0,0);
