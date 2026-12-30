/* GPL-3.0-or-later. Call under the application's single NOR owner lock. */
#include "journal.h"
#include <string.h>
static uint32_t crc(const Root *r){
    uint32_t v=~0u;
    for(unsigned i=0;i<128;i++){
        v^=((const uint8_t*)r)[i];
        for(int j=0;j<8;j++)v=(v>>1)^((0u-(v&1))&0xedb88320u);
    }
    return ~v;
}
static int same(const void *src,unsigned n,unsigned val){
    const uint8_t *p=src;
    while(n--)if(*p++!=val)return 0;
    return 1;
}
static int valid(const Root *r){
    return r->seq && r->seq<0xffffffffu && r->epoch && r->stage>=1 && r->stage<=6 &&
      (r->slot=='A'||r->slot=='B') && !same(r->token,16,0) && r->crc==crc(r);
}
int boot31_read(Root *out){
    if(!out || memcmp(B31_XIP(0x3fc0),B31_TAG,16))return -1;
    int state=0;
    for(unsigned i=0;i<2;i++){
        const uint8_t *p=B31_XIP(B31_SECTOR(i));
        if(!same(p+512,3584,255))return -1;
        if(same(p,512,255))continue;
        const Root *r=(const Root *)p;
        if(valid(r) && (r->seq&1)==i && same(p+132,124,255)){
            if(state!=1 || out->seq<r->seq)*out=*r;
            state=1;
        }else if(!state)state=-1;
    }
    return state;
}
int boot31_grant(const Root *a){
    Root old;
    int s=boot31_read(&old);
    if(!a || !valid(a) || a->stage!=1 || !same(a->next,32,0) || a->seq>0xfffffff9u ||
       !same(B31_XIP(0xbf0010),4080,255) || !same(B31_XIP(0xbf3000),0xd000,255) ||
       (a->slot=='A'?!same(B31_XIP(0xbf0000),16,255):
          memcmp(B31_XIP(0xbf0000),"SX4075 V0.10-000",16)))return 0;
    if(s==0){if(a->seq!=1)return 0;}
    else if(s!=1 || (old.stage!=4 && old.stage!=6) || old.slot!=a->slot ||
       old.seq+1!=a->seq || old.epoch>=a->epoch || !memcmp(a->token,old.token,16) ||
       memcmp(a->old,old.stage==4?old.next:old.old,32))return 0;
    return boot31_persist(a,0) && boot31_read(&old)==1 && !memcmp(a,&old,sizeof old);
}
int boot31_prove(const Root *trial){
    Root now;
    if(!trial || boot31_read(&now)!=1 || now.stage!=3 || memcmp(trial,&now,sizeof now))return 0;
    return boot31_persist(&now,1);
}
