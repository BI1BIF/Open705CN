/* GPL-3.0-or-later. Freestanding J140 Cortex-A9 recovery worker.
 * Model I/O only. Must execute outside the bank being replaced. The boot
 * supervisor supplies a trusted, single-use install ticket, never a FAT path.
 * No operation accepts a physical address from media. */
#include "svc.h"
#include "bi_ota.h"
#include "journal.h"
#if !((defined(BI_TRUST_TEST) && BI_TRUST_PROFILE==1) || (defined(BI_TRUST_RELEASE) && BI_TRUST_PROFILE==2))
#error "Mismatched recovery trust profile"
#endif
typedef uint32_t U;
typedef uint8_t B;
enum { BLOCK=65536, BANK=0x5f0000, TAIL=0x1c0000, PAGE=256, N=BANK/BLOCK };
enum { TICKET=1, REQUEST, PACKAGE, BACKUP, BANK_READ, ROOT_READ, ROOT_STORE,
       CHECK, ERASE, PROGRAM, SYNC, RESERVED, LOAD_PROOF };
enum { AUTH=1, WRITING, TRY_ONCE, CONFIRMED, RESTORING, RESTORED };
enum { REFUSE=1, NEED_BACKUP, TRIAL, GOOD, OLD, RECOVER };
typedef struct {
    B magic[8]; U boot; B region,slot,abi,beta;
    char current[16],target[16]; B manifest[32],old[32]; U bytes,crc;
} Request;
_Static_assert(sizeof(Request)==120 && sizeof(Root)==132,"lab ticket");
typedef int (*IO)(U,U,void*,U);
static int io(U,U,void*,U);
static B buf[BLOCK], piece[N][32], first[PAGE];
static struct bi_manifest m;
static Request r;
static Root a;
static U base;
static void hash(const void *p,U n,B out[32]){
    sha256_t h;sha256_init(&h);sha256_update(&h,p,n);sha256_final(&h,out);
}
static int equal(const void *p,U n,const B *want){
    B digest[32];hash(p,n,digest);return !memcmp(digest,want,32);
}
static int mark(U next){
    Root b=a,seen;
    if(b.seq>=0xfffffffeu)return 0;
    b.seq++;b.stage=next;b.crc=crc32_upd(0,&b,sizeof b-4);
    /* Alternate independent replicas, then ask the selector to reread. */
    if(!io(ROOT_STORE,b.seq&1,&b,sizeof b) || !io(ROOT_READ,0,&seen,sizeof seen)
        || memcmp(&seen,&b,sizeof b))return 0;
    a=b;return 1;
}
#include "version.inc"
static int authorized(void){
    const struct bi_ota_feed *feed=bi_ota_source();
    if(!feed || !io(REQUEST,0,&r,sizeof r) || !equal(&r,sizeof r,a.reqhash)
       || memcmp(r.magic,"BIFLOW01",8) || r.crc!=crc32_upd(0,&r,116)
       || r.region!='J' || r.slot!=a.slot || r.abi!=1 || r.boot!=256 || r.beta>1
       || memcmp(r.old,a.old,32) || !newer31())return 0;
    if(!io(PACKAGE,0,&m,sizeof m) || !equal(&m,sizeof m,r.manifest) ||
       feed->verify(&m,sizeof m-64,m.sig)!=1) return 0;
    const struct bi_cache *h=&m.cache;
    return !memcmp(m.magic,r.beta?"O705BT01":"O705UP01",8) && m.kind==1 && m.layout==1 && m.mod_abi==1 &&
        m.mod_minor==1 && m.min_boot==256 && !memcmp(h->magic,"O7CACHE1",8) &&
        h->region=='J' && h->slot==a.slot && h->abi==1 && h->encoding==1 &&
        h->entry==0x20100000 && h->load==h->entry && h->raw>=64 && !(h->raw&3u) && h->raw<=0x200000 &&
        (h->items==11 || h->items==12) && h->packed && h->packed<=TAIL-PAGE && h->tail>=24+100*h->items &&
        h->tail<=BANK-TAIL && r.bytes==sizeof m+h->packed+h->tail &&
        !memcmp(h->tag,r.target,16) && !memcmp(h->reserved,(B[88]){0},88)
        && h->crc==crc32_upd(0,h,252) && io(CHECK,r.bytes,0,0);
}
static int fetch(U src,U off){
    if(src!=PACKAGE)return io(src,off,buf,BLOCK);
    U pre=off?0:PAGE, tail=off>=TAIL;
    U left=tail?off-TAIL:off+pre-PAGE, end=tail?m.cache.tail:m.cache.packed;
    memset(buf,255,BLOCK);
    if(!off)memcpy(buf,&m.cache,PAGE);
    if(left>=end)return 1;
    U n=end-left;
    if(n>BLOCK-pre)n=BLOCK-pre;
    return io(PACKAGE,sizeof m+(tail?m.cache.packed:0)+left,buf+pre,n);
}
static void report31(U,U,int);
#define SNAP ((B *)0x20400000u)
_Static_assert(0x20400000u+BANK==0x209f0000u,"snapshot end");
static int verify(U src,const B *expected){
    sha256_t all,part;B sum[32];
    sha256_init(&all);sha256_init(&part);
    for(U i=0;i<N;i++){
        U off=i*BLOCK;
        if(!fetch(src,off))return 0;
        sha256_update(&all,buf,BLOCK);
        if(src==PACKAGE){
            U start=off?off:PAGE;
            U end=off<TAIL?PAGE+m.cache.packed:TAIL+m.cache.tail;
            if(start<end)sha256_update(&part,buf+start-off,(end<off+BLOCK?end:off+BLOCK)-start);
            if(off+BLOCK==TAIL || i+1==N){
                sha256_final(&part,sum);
                if(memcmp(sum,i+1==N?m.cache.tail_sha:m.cache.stream_sha,32))return 0;
                sha256_init(&part);
            }
        }
        /* AUTH backup is verified in full then discarded. Restore always
         * authenticates its own fresh snapshot before writing any bytes. */
        if(src==PACKAGE || (src==BACKUP && a.stage!=AUTH)){
            hash(buf,BLOCK,piece[i]);
            memcpy(SNAP+off,buf,BLOCK);
        }else if(src==BANK_READ && a.stage==TRY_ONCE){
            memcpy(SNAP+off,buf,BLOCK);
        }
        report31(src,i+1,0);
    }
    sha256_final(&all,sum);
    if(!expected){memcpy(a.next,sum,32);return 1;}
    return !memcmp(sum,expected,32);
}
static int program(U src){
    for(U i=0;i<N;i++){
        U off=i*BLOCK;
        /* No second pass through FAT. Recheck each sector from the
         * immutable RAM snapshot immediately before arming the SPI window. */
        memcpy(buf,SNAP+off,BLOCK);
        if(!equal(buf,BLOCK,piece[i]))return 0;
        if(!i)memcpy(first,buf,PAGE);
        if(!i)memset(buf,255,PAGE);
        int written=io(ERASE,base+off,buf,BLOCK);
        if(!written)return 0;
        /* The driver returns 2 on an exact, unchanged device block.
         * Otherwise fetch the actual programmed bytes exactly once. */
        if(written!=2 && !fetch(BANK_READ,off))return 0;
        if(!i){
            for(U k=0;k<PAGE;k++)if(buf[k]!=255)return 0;
            memcpy(buf,first,PAGE);
        }
        if(memcmp(buf,SNAP+off,BLOCK) || !equal(buf,BLOCK,piece[i]))return 0;
        report31(src,i+1,1);
    }
    return io(PROGRAM,base,first,PAGE) && io(SYNC,0,0,0) &&
        fetch(BANK_READ,0) && equal(buf,BLOCK,piece[0]);
}
static int accepted(void){
    Root returned;
    memset(&returned,0,sizeof returned);
    /* The supervisor transports the response. Only this worker matches
     * attempt, challenge, digest and physical slot before promotion. */
    return io(LOAD_PROOF,a.epoch,&returned,sizeof returned) &&
        !memcmp(&returned,&a,sizeof returned) && verify(BANK_READ,a.next);
}
int recovery(void){
    if(!io(ROOT_READ,0,&a,sizeof a) || !a.epoch || !a.seq ||
       (a.slot!='A' && a.slot!='B') || a.crc!=crc32_upd(0,&a,sizeof a-4)
       || !memcmp(a.token,(B[16]){0},16))return REFUSE;
    base=a.slot=='A'?0x10000:0x600000;
    switch(a.stage){
    case AUTH:
        if(!io(TICKET,a.epoch,&a,sizeof a) || !authorized() ||
           !verify(BANK_READ,a.old) || !verify(BACKUP,a.old) || !verify(PACKAGE,0))return REFUSE;
        if(!mark(WRITING) || !program(PACKAGE) || !mark(TRY_ONCE))return RECOVER;
        return TRIAL;
    case CONFIRMED:return verify(BANK_READ,a.next)?GOOD:RECOVER;
    case RESTORED:return verify(BANK_READ,a.old)?OLD:RECOVER;
    case TRY_ONCE:
        if(accepted())
            return mark(CONFIRMED)?GOOD:RECOVER;
        break;
    case WRITING:case RESTORING:break;
    default:return REFUSE;
    }
    if(!verify(BACKUP,a.old))return NEED_BACKUP;
    if(a.stage!=RESTORING && !mark(RESTORING))return RECOVER;
    if(!program(BACKUP) || !mark(RESTORED))return RECOVER;
    return OLD;
}

#include "backend.inc"
