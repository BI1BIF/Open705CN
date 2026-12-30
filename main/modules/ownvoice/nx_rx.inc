/* Conventional NXDN 4800. Discriminator at 48 kHz, 20 samples per dibit.
 * Search the entire sync pattern at each sampling phase. Only a CRC-checked
 * clear VCALL opens a stream. Reject unknown LICH and stolen voice slots. */
#include "rf/nxdn/nxdn.h"
#include "rf/air/air_syms.h"
static struct {
    int16_t ring[16], level[256];
    uint8_t frame[48], sf[10];
    unsigned parts, part_ran, part_time;
    int sum, scale, best, polarity;
    unsigned clock, deadline, next, index, ran, ttl;
    nxdn_fec_work_t work;
} nx;
static void nx_close(void) { nx.ttl=info.active=0; }
static void nx_frame(void)
{
    uint8_t *f=nx.frame, sc[4], msg[10], ehr[9];
    int l=nxdn_lich_get(f,0);
    if(l<0 || NXDN_LICH_RF(l)!=NXDN_RF_RDCH ||
       nxdn_sacch_get(f,0,&nx.work,sc)<0) {info.failed++;return;}
    unsigned ran=NXDN_SR_RAN(sc[0]),u=NXDN_LICH_USC(l);
    int head=u==NXDN_USC_SACCH_NS;
    if(head) {
        nx_close(); nx.parts=0;
        if(nxdn_facch1_get(f,0,0,&nx.work,msg)<0 && nxdn_facch1_get(f,0,1,&nx.work,msg)<0) return;
    } else if(u==NXDN_USC_SACCH_SF) {
        unsigned part=NXDN_SR_PART(sc[0]);
        if(!part) {nx.parts=0;nx.part_ran=ran;memset(nx.sf,0,sizeof nx.sf);}
        if(nx.parts==part && nx.part_ran==ran && (!part || nx.clock-nx.part_time<4100)) {
            for(unsigned i=0;i<18;i++) {
                unsigned j=part*18+i;
                nx.sf[j>>3]|=((sc[1+(i>>3)]>>(7-(i&7)))&1)<<(7-(j&7));
            }
            nx.part_time=nx.clock;
            if(++nx.parts==4) memcpy(msg,nx.sf,sizeof msg);
        } else nx.parts=0;
    } else {nx_close();return;}
    if(head || nx.parts==4) {
        nxdn_vcall_t v;
        nx.parts=0;
        if(!nxdn_vcall_parse(msg,&v) || v.msg!=NXDN_MSG_VCALL || v.cipher!=NXDN_CIPHER_NONE ||
           (v.voice_opt&7)!=NXDN_VOICE_4800_EHR) {nx_close();return;}
        if(!nx.ttl || v.src!=info.source || v.dst!=info.target || nx.ran!=ran) dmr_audio_reset();
        info.source=v.src;info.target=v.dst;info.code=nx.ran=ran;
        info.kind=v.call_type==NXDN_CALL_INDIVIDUAL?CALL_PRIVATE:CALL_GROUP;
        info.active=1;nx.ttl=14400;
        if(head) return;
    }
    if(!nx.ttl || ran!=nx.ran) return;
    int opt=NXDN_LICH_OPT(l);
    if(opt!=NXDN_STEAL_NONE) {nx_close();return;}
    nx.ttl=14400;
    for(int k=0;k<4;k++) {
        nxdn_vch_get(f,k,ehr);
        if(dmr_audio_frame(ehr)<0) info.failed++;else info.frames++;
    }
}
static void nx_feed(const int16_t *p,int n)
{
    static const int8_t sync[10]={-3,1,-3,3,-3,-3,3,3,-1,3};
    while(n-->0) {
        unsigned t=++nx.clock;
        if(nx.ttl && !--nx.ttl) nx_close();
        nx.sum+=*p-nx.ring[t&15];nx.ring[t&15]=*p++;
        nx.level[t&255]=(int16_t)(nx.sum/16);
        if(nx.index) {
            if(t!=nx.next) continue;
            nx.next+=20;
            int x=nx.polarity*nx.level[t&255];
            air_sym_put(nx.frame,nx.index,(uint8_t)((x<0?2:0)+(x>2*nx.scale||x< -2*nx.scale)));
            if(++nx.index==192){nx.index=0;nx_frame();}
            continue;
        }
        if(nx.best && t==nx.deadline) {
            nx.index=10;nx.best=0;
            nx.frame[0]=0xcd;nx.frame[1]=0xf5;nx.frame[2]=0x90;
            continue;
        }
        /* The weak penultimate symbol can cross zero even on a clean
         * discriminator. Only after an accepted voice frame, permit a
         * full correlation near the next expected sync (10 x 20 samples,
         * +/-16). Keep initial acquisition, scores and CRC checks intact. */
        unsigned age=14400u-nx.ttl;
        if((age<184u || age>216u) &&
           (nx.level[t&255]<0)==(nx.level[(t-20)&255]<0)) continue;
        int dot=0;
        for(int i=0;i<10;i++) dot+=sync[i]*nx.level[(t-180+20*i)&255];
        int amp=dot/74;
        if((amp<110 && amp> -110) || amp>580 || amp< -580) continue;
        int error=0;
        for(int i=0;i<10;i++) {
            int y=nx.level[(t-180+20*i)&255]-sync[i]*amp;
            error+=y<0?-y:y;
        }
        int scale=amp<0?-amp:amp,score=7*scale-error;
        if(score>nx.best) {
            if(!nx.best) nx.deadline=t+16;
            nx.best=score;nx.scale=scale;nx.polarity=amp<0?-1:1;nx.next=t+20;
        }
    }
}
