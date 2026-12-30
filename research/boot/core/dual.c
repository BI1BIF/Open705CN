/* Offline A/B integration target. Both applications use the original IC-705 ABI. */
#include "svc.h"
#include "fixture.h"
#include "journal.h"
static int inhibit31;
/* The card may preview a descriptor, but neither Open nor TF execution
 * is permitted until the complete recorded bank passes verification. */
static unsigned seal_pending;
static uint8_t expected_bank[32];
extern void progress_bytes(unsigned,unsigned);
#include "decoder.inc"
#define BANK_LEN 0x5f0000u
#define STAGED ((uint8_t*)0x20400000u)
#define LABEL_OFF 0xbf0000u
static const uint8_t tagB[16] = "SX4075 V0.10-000";
static const uint8_t *const labelptr=(const uint8_t*)(0x18000000u+LABEL_OFF);
static const uint8_t *bank[2]={(const uint8_t*)0x18600000u,(const uint8_t*)0x18010000u};
volatile unsigned dual_phase,dual_error,dual_valid[2];
#define PACKED_BUF ((uint8_t *)0x20100000u)
#define PACKED_MAX 0x300000u
static int verify_span(const uint8_t *src,uint32_t n,const uint8_t *sum,uint32_t keep){
    sha256_t ctx;uint8_t out[32];sha256_init(&ctx);unsigned total=n;
    while(n){
        uint32_t k=n>32768?32768:n;
        const uint8_t *part=src;
        if (total-n < keep) {
            /* BANK_LEN and 32768 are multiples of four. keep <= PACKED_MAX
             * and PACKED_MAX is a whole number of chunks. */
            uint8_t *dst=(dual_phase==7?STAGED:PACKED_BUF)+(total-n);
            const uint32_t *r=(const uint32_t*)src;
            /* Only full aligned 32 KiB chunks are retained. */
            extern void copy32k(void *,const void *);
            if(k!=32768 || (((uintptr_t)r|(uintptr_t)dst)&3u))return 0;
            copy32k(dst,r);
            part=dst;
        }
        sha256_update(&ctx,part,k);src+=k;n-=k;progress_bytes(total-n,total);bg_poll();
    }
    sha256_final(&ctx,out);
    return !memcmp(out,sum,32);
}
static int matches(const uint8_t *src,uint32_t n,const uint8_t *sum){
    return verify_span(src,n,sum,0);
}
static unsigned snapshot38;
static int check_seal(unsigned launch){
    if(!seal_pending)return !inhibit31;
    seal_pending=0;
    dual_phase=7;
    int ok=verify_span(bank[1],BANK_LEN,expected_bank,launch?BANK_LEN:0);
    dual_phase=0;
    if(!ok){
        dual_valid[1]=0;
        dual_error=2;
        return 0;
    }
    snapshot38=launch;
    inhibit31=0;
    return 1;
}
#include "lite.inc"
static int mapped;
static unsigned reversed;
int identify(int idx){
    if(!mapped){
        mapped=1;
        if(matches(bank[1],4096,spec[0].head) ||
           (!matches(bank[0],4096,spec[0].head) &&
            (descriptor(bank[0]) || matches(bank[0],4096,spec[1].head)))){
            reversed=1;
            const uint8_t *p=bank[0];bank[0]=bank[1];bank[1]=p;
        }
    }
    if(idx==1){
        candidate=0;lite_tag=0;
        if(inhibit31 && !seal_pending)return dual_valid[1]=0;
        const struct desc *h=descriptor(bank[idx]);
        if(h){
            if(!acceptable(h))return dual_valid[idx]=0;
            candidate=h; lite_tag=h->tag;
            return dual_valid[idx]=1;
        }
    }
    const uint32_t *p=(const uint32_t *)bank[idx];
    return dual_valid[idx]=(p[0]==spec[idx].stored && p[1]==spec[idx].ram &&
        matches(bank[idx],4096,spec[idx].head));
}

extern int write_marker(const uint8_t *page);
static int physical(void){
    /* Entire reserved area, aligned at 0x18BF0010 and ending at 0x18C00000. */
    for(unsigned k=16;k<65536;k+=4){
        if(k==4096)k=12288;
        uint32_t word;
        __builtin_memcpy(&word,__builtin_assume_aligned(labelptr+k,4),4);
        if(word!=UINT32_MAX)return -1;
    }
    if(!memcmp(labelptr,tagB,16))return 0;
    int changed=0;
    for(unsigned k=0;k<16;k++){
        if((labelptr[k]&tagB[k])!=tagB[k])return -1;
        if(labelptr[k]!=255)changed=1;
    }
    return changed?-2:1;
}
int current_slot(void){
    int v=physical();
    return v<0?v:(v^(int)reversed);
}
static int commit(unsigned idx){
    int old=current_slot();
    if(old==-1)return -1;
    if(old==(int)idx)return 0;
    /* Only an explicit selection of a verified application can finish an interrupted marker. */
    uint8_t page[256];memset(page,255,sizeof page);
    if((idx^reversed)==0)memcpy(page,tagB,16);
    if(write_marker(page))return -2;
    return current_slot()==(int)idx?0:-3;
}
extern uint8_t copy_begin[],copy_end[];
extern uint8_t wake_begin[],wake_end[];
extern void enter_copy(uint32_t src,uint32_t n) __attribute__((noreturn));
static int ready(void);
int boot_bank(int idx){
    dual_phase=0;
    if((unsigned)idx>=2 || !identify(idx))return 1;
    if((REG32(0x3fefa010u)&0xff0000u)!=0xeb0000u || physical()==-1)return 7;
    if(idx==1 && !check_seal(candidate!=0))return 2;
    if(idx==1 && candidate){
        int err=unpack_lite(candidate);
        snapshot38=0;
        if(err)return err;
        if(!ready())return 3;
        dual_phase=5;
        if(commit(idx))return 7;
        dual_phase=6;progress_bytes(1,1);
        start_lite();
    }
    const struct profile *p=spec+idx;
    if(!p->stored || p->stored>BANK_LEN-8 || !p->ram || p->ram>0x3fb000u || (p->ram&3))return 1;
    dual_phase=1;
    unsigned keep=p->stored<=PACKED_MAX-8?p->stored+8:0;
    if(!verify_span(bank[idx],BANK_LEN,p->payload,keep))return 2;
    dual_phase=2;
    if(!matches((const uint8_t*)0x18c00000u,0x3c0000u,shared_hash))return 3;
    dual_phase=3;
    if(lzss(STAGED,(keep?PACKED_BUF:bank[idx])+8,p->stored,p->ram)!=p->ram)return 4;
    dual_phase=4;
    if(!matches(STAGED,p->ram,p->program))return 5;
    if((uint32_t)(copy_end-copy_begin)>0x800u)return 6;
    dual_phase=5;
    if(commit(idx))return 7;
    dual_phase=6;progress_bytes(1,1);
    uint32_t bytes=p->ram;
    plat_quiesce("A/B");
    memcpy((void *)0x20004000u,copy_begin,copy_end-copy_begin);
    memcpy((void *)0x2000498cu,wake_begin,wake_end-wake_begin);
    enter_copy((uint32_t)STAGED,bytes);
}

#include "tf.inc"
#include "supervisor.inc"
