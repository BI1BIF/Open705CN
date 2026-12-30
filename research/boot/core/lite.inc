/* Local IC-705 simulation only. A readable descriptor identifies a candidate,
 * not permission to install it. The bench installer pins the input fixtures. */
#define TAIL 0x1c0000u
#define ENTRY 0x20100000u
struct desc {
    uint8_t magic[8], region, slot, abi, encoding;
    uint32_t load,entry,raw,packed,tail,items;
    char tag[16],build[16];
    uint8_t stream_sha[32], ram_sha[32], tail_sha[32];
    uint8_t reserved[88];
    uint32_t crc;
};
_Static_assert(sizeof(struct desc)==256,"cache header size");
static const struct desc *candidate;
const char *lite_tag;
static int cached(const uint8_t *b){
    return !memcmp(b,"O7CACHE1",8);
}
/* Initial Icom update: one short LZSS identity envelope, followed by a
 * slot-neutral descriptor. OTA retains the physical-slot descriptor at 0. */
static const struct desc *descriptor(const uint8_t *base){
    if(cached(base))return (const struct desc *)base;
    const uint32_t *w=(const uint32_t *)base;
    if(!w[0] || w[0]>248 || w[1]!=128 || !cached(base+256))return 0;
    return (const struct desc *)(base+256);
}
static int acceptable(const struct desc *h){
    unsigned s=(uint32_t)bank[1]==0x18010000u?'A':'B';
    unsigned prefix=(uint32_t)h&0xffff;
    if(prefix){
        if(prefix!=256)return 0;
        for(unsigned i=0;i<sizeof(h->reserved);i++)if(h->reserved[i])return 0;
        s='*';
    }
    if(!cached((const uint8_t*)h)||h->slot!=s||h->region!=(LAB_E?'E':'J')||
       h->abi!=1||h->encoding!=1||h->load!=ENTRY||h->entry!=ENTRY||
       h->raw<64||h->raw>0x800000u||(h->raw&3)||!h->packed||h->packed>TAIL-256u-prefix||
       !h->items||h->items>64||h->tail<24+20*h->items||h->tail>BANK_LEN-TAIL||
       h->crc!=crc32_upd(0,h,252))return 0;
    if(h->tag[0]!='v'||h->tag[11])return 0;
    unsigned n=1,dots=0,digits=0;
    while(n<11 && h->tag[n]){
        unsigned c=h->tag[n++];
        if(c=='.'&&digits){dots++;digits=0;}
        else if(c>='0'&&c<='9')digits++;
        else return 0;
    }
    return digits && dots && dots<=2 && !h->tag[n];
}
static int directory_ok(const uint8_t *p,unsigned count,unsigned len){
    const uint32_t *w=(const uint32_t*)p;
    if(memcmp(p,"O705MDIR",8)||w[2]!=1||w[3]!=count||w[4]!=len ||
       w[5]!=crc32_upd(crc32_upd(0,p,20),p+24,count*20))return 0;
    unsigned min=24+20*count;
    for(unsigned i=0;i<count;i++){
        const uint8_t *q=p+24+i*20;
        unsigned pos=((const uint32_t*)q)[3],size=((const uint32_t*)q)[4];
        if((pos&15)||pos<min||pos>len||size<80||size>len-pos||
           !q[0]||memcmp(p+pos,"O705MODZ",8)||memcmp(p+pos+8,q,12))return 0;
        min=pos+size;
    }
    return min==len;
}
static int unpack_lite(const struct desc *h){
    if(!acceptable(h))return 1;
    const uint8_t *stream=(const uint8_t*)(h+1),*modules=(const uint8_t*)((uint32_t)h&~65535u)+TAIL;
    uint8_t *ram=(uint8_t*)ENTRY;
    if(snapshot38 && h==candidate && h->raw<=0x300000u){
        stream=STAGED+((uint32_t)h&65535u)+256;
        modules=STAGED+TAIL;
    }else if(h==candidate && h->raw<=0x300000u){
        memcpy(STAGED,stream,h->packed);
        stream=STAGED;
    }
    dual_phase=1;
    if(!matches(stream,h->packed,h->stream_sha))return 2;
    dual_phase=2;
    if(!directory_ok(modules,h->items,h->tail)||!matches(modules,h->tail,h->tail_sha))return 3;
    dual_phase=3;
    if(lzss(ram,stream,h->packed,h->raw)!=h->raw||
       memcmp(ram+4,"O705MAIN",8)||((uint32_t*)ram)[3]!=ENTRY+h->raw||
       ((uint32_t*)ram)[4]<ENTRY+h->raw||((uint32_t*)ram)[4]>0x209f0000u)return 4;
    dual_phase=4;
    return matches(ram,h->raw,h->ram_sha)?0:5;
}
static void start_lite(void) __attribute__((noreturn));
extern void bridge_services(void);
extern void fwm_jump(uint32_t,uint32_t) __attribute__((noreturn));
static void start_lite(void){
    plat_quiesce("FWM");
    bridge_services();
    fwm_jump(ENTRY,BLSVC_ADDR);
}
