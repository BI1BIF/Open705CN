/* Offline bridge. Read only. A file is one complete slot, never an update DAT.
 * Mounted only by an explicit button event. No persistent boot marker here. */
#include "fatfs/ff.h"
#include "fsg.h"
#include "known_tf.h"
static FATFS tf_fs;
static char names[48][13];
volatile unsigned tf_count,tf_read;
static int interrupted(void){
    return pwrk_pressed() || sd_card_poll()!=SD_EV_PRESENT || fs_timed_out;
}
void tf_stop(void){
    f_mount(0,"",0);sd_off();
}
const char *tf_name(unsigned i){return names[i];}
int tf_scan(void){
    DIR dir; FILINFO info;
    tf_count=tf_read=0;fs_timed_out=0;
    if(sd_init())return (sd_card_poll()&SD_EV_PRESENT)?3:1;
    (void)sd_card_poll(); /* discard insertion event latched during initialization */
    if(f_mount(&tf_fs,"",1)!=FR_OK)return 3;
    FRESULT e=f_opendir(&dir,"/OPEN705");
    if(e==FR_NO_PATH)return 2;
    if(e!=FR_OK)return 3;
    int status=3;
    for(unsigned i=0;i<512;i++){
        if(interrupted() || f_readdir(&dir,&info)!=FR_OK)break;
        if(!info.fname[0]){status=tf_count?0:2;break;}
        if(info.fattrib&(AM_DIR|AM_HID|AM_SYS))continue;
        char *name=info.fname;
        unsigned j=0;
        while(j<12 && name[j]){
            char a=to_upper(name[j]);name[j++]=a;
            if(!((a>='A'&&a<='Z')||(a>='0'&&a<='9')||a=='-'||a=='_'||a=='.')){j=0;break;}
        }
        if(j<4 || name[j] || !streq(name+j-3,".O7"))continue;
        memcpy(names[tf_count++],name,j+1);
        if(tf_count==48){status=0;break;}
    }
    if(f_closedir(&dir)!=FR_OK || interrupted())return 3;
    return status;
}
static int tf_read_image(unsigned i){
    FIL f;char path[24]="/OPEN705/";
    if(i>=tf_count || interrupted())return 3;
    memcpy(path+9,names[i],13);
    if(f_open(&f,path,FA_READ)!=FR_OK)return 3;
    int error=4;
    tf_read=0;
    if(f_size(&f)==BANK_LEN){
        error=3;
        while(tf_read<BANK_LEN){
            UINT got;
            if(interrupted() || f_read(&f,STAGED+tf_read,32768,&got)!=FR_OK || got!=32768)break;
            tf_read+=got;
            disp_rect(16,174,(tf_read>>10)*448/(BANK_LEN>>10),3,0x4e9f);
        }
        if(tf_read==BANK_LEN)error=0;
    }
    if(f_close(&f)!=FR_OK || interrupted())return 3;
    return error;
}
#include "space.inc"
int tf_run(unsigned i){
    if(!check_seal(0))return 11;
    tf_read=0;
    if(i<tf_count && (streq(names[i],"J140.O7")||streq(names[i],"SPACE.O7")))
        return preflight(names[i][0]=='S');
    if((REG32(0x3fefa010u)&0xff0000u)!=0xeb0000u || physical()==-1)return 4;
    int rc=tf_read_image(i);
    if(rc)return rc;
    /* 0x20400000..0x209effff is the file. Do not let the output overlap it. */
    if(cached(STAGED)){
        const struct desc *h=(const struct desc*)STAGED;
        if(!matches(STAGED,BANK_LEN,known_tf[LAB_E][reversed])||
           h->raw>0x300000u || unpack_lite(h) ||
           !matches(bank[1]+TAIL,h->tail,h->tail_sha))return 4;
        if(interrupted())return 3;
        tf_stop();start_lite();
    }
    const struct profile *p=spec+(*(uint32_t*)STAGED!=spec[0].stored);
    uint8_t *packed=(uint8_t*)ENTRY;
    if(p->ram>0x3fb000u || p->stored>0x300000u || !matches(STAGED,BANK_LEN,p->payload) ||
       !matches((const uint8_t*)0x18c00000u,0x3c0000u,shared_hash))return 4;
    /* The stock app still looks up artwork in the bank named by the persistent
     * marker. Never let it treat the Open705 module area as a graphics table.
     * A one-time launch must not repair or temporarily flip the marker. */
    int active=current_slot();
    /* The archived J140 v1.10.0 main also copies a 4088-byte panel routine
     * from its selected bank. Switching to stock cannot supply that code. */
    if(!LAB_E && p==spec+1 && (active!=1 ||
       memcmp(bank[1]+0x220000u,STAGED+0x220000u,4088)))return 4;
    if(active<0 || !matches(bank[active],BANK_LEN,spec[active].payload))return 6;
    memcpy(packed,STAGED+8,p->stored);
    if(lzss(STAGED,packed,p->stored,p->ram)!=p->ram ||
       !matches(STAGED,p->ram,p->program) || (uint32_t)(copy_end-copy_begin)>0x800u)return 4;
    if(interrupted())return 3;
    tf_stop();
    plat_quiesce("TF");
    memcpy((void *)0x20004000u,copy_begin,copy_end-copy_begin);
    memcpy((void *)0x2000498cu,wake_begin,wake_end-wake_begin);
    enter_copy((uint32_t)STAGED,p->ram);
}

