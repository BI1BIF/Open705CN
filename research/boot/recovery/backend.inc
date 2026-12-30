/* Runs in the pinned worker. The erase address is never a media value. */
#include "api.h"
static const Api31 *api;
static unsigned slot31,file31,cursor31,size31;
/* One span per pass. Report only completed blocks, including write readback.
 * A failed confirmation check may still be followed by a full restore. */
static unsigned proof_checked;
static void report31(U src,U blocks,int writing){
    U from,to;
    if(writing){
        from=src==PACKAGE?144:112;
        to=320;
    }else if(a.stage==AUTH){
        from=src==BANK_READ?0:src==BACKUP?28:68;
        to=src==BANK_READ?28:src==BACKUP?68:144;
    }else if(src==BANK_READ){
        proof_checked=1;
        from=0;to=80;
    }else{
        from=proof_checked?80:0;to=112;
    }
    api->progress(from*N+(to-from)*blocks,320*N);
}
static int close31(void){
    if(!file31)return 1;
    file31=0;
    return api->close();
}
static int file_read(U src,U off,void *p,U n){
    if(file31!=src || off!=cursor31){
        if(!close31())return 0;
        size31=api->open(src==REQUEST?"/OPEN705/BIOTA.REQ":
           src==PACKAGE?"/OPEN705/BIAPP.BIP":slot31=='A'?"/OPEN705/BJA.BAK":"/OPEN705/BJB.BAK");
        if(!size31)return 0;
        file31=src;cursor31=0;
        if(size31!=(src==REQUEST?sizeof r:src==PACKAGE?r.bytes:BANK))return 0;
        if(off){
            B discard[sizeof m];
            if(src!=PACKAGE || off!=sizeof m || !api->read(discard,off) ||
               memcmp(discard,&m,off))return 0;
            cursor31=off;
        }
    }
    if(off>size31 || n>size31-off || !api->read(p,n))return 0;
    cursor31+=n;
    return cursor31!=size31 || close31();
}
extern int nor31_write(unsigned slot,unsigned addr,const uint8_t *data,int page);
static int io(U op,U off,void *p,U n){
    switch(op){
    case ROOT_READ:return boot31_read(p)==1 && ((Root*)p)->slot==slot31;
    case ROOT_STORE:return ((Root*)p)->slot==slot31 && boot31_persist(p,0);
    case LOAD_PROOF:{
        const B *proof=B31_XIP(B31_SECTOR(a.seq)+256);
        for(unsigned k=132;k<256;k++)if(proof[k]!=255)return 0;
        memcpy(p,proof,n);return 1;
    }
    case TICKET:return a.slot==slot31 && a.stage==1;
    case CHECK:return file31==PACKAGE && size31==off;
    case PACKAGE:case REQUEST:case BACKUP:return file_read(op,off,p,n);
    case BANK_READ:
        if(off>BANK || n>BANK-off)return 0;
        memcpy(p,B31_XIP(base+off),n);return 1;
    case ERASE:
        return nor31_write(slot31,off,p,0);
    case PROGRAM:return off==base && n==PAGE && nor31_write(slot31,off,p,1);
    case SYNC:return close31();
    }
    return 0;
}
int run31(const Api31 *driver,unsigned slot){
    api=driver;slot31=slot;
    int ret=recovery();
    close31();
    return ret;
}
