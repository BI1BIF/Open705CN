#ifndef O705_PROFILE
#define O705_PROFILE
#define IS_ID 0x9d6018u
#define WB_ID 0xef4018u
/* Only prequalified unprotected devices. SR1 SEC/TB do not protect data with BP=0,CMP=0.
 * Unknown/ambiguous SR3 readbacks are refused. No changes to WPS or other configuration. */
static inline int permits_write(unsigned id,unsigned a,unsigned b,unsigned c){
    if(id==IS_ID)return a==0x40u;
    if(id==WB_ID)return !(a&0x9fu) && (b&0xc3u)==2u && !(c&4u) && c!=0xffu;
    return 0;
}
#endif
