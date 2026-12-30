/* A dual-capable native image opts in through its CRC-covered descriptor.
 * The stock-derived J140 1.10.0 has no descriptor and is read-only here.
 * Extents are implicit. A card can never specify addresses or lengths. */
#define EACH 65536u
#define EXTRA 0x3c0000u
#define BLOCKS ((BANK_LEN+EXTRA)/EACH)
#define COMMON ((const uint8_t*)0x18c00000u)
#define J_FILE "/OPEN705/J140.O7"
#define X_FILE "/OPEN705/SPACE.O7"
static uint8_t piece[BLOCKS][32];
static const uint8_t *claim(void){
    if(candidate && acceptable(candidate) && (const uint8_t *)candidate==bank[1] &&
       !memcmp(candidate->reserved,"O7EXT001",8))return candidate->reserved+8;
    return 0;
}
static int paired(int extra){
    const uint8_t *h=claim();
    return (!extra||h) && matches(bank[0],BANK_LEN,extra?h:spec[0].payload) &&
        matches(COMMON,EXTRA,extra?h+32:shared_hash);
}
static int ready(void){
    if(!claim())return 1;
    /* A cut between extents is neither a complete dual layout nor a complete
     * expanded layout. Leave the independent TF UI reachable in that state. */
    return paired(!matches(bank[0],4096,spec[0].head));
}
int space_mode(void){return claim() && !dual_valid[0];}
extern int space_block(uint32_t base,unsigned n,const uint8_t *data);
static void digest(const void *src,uint8_t *out){
    sha256_t h;sha256_init(&h);sha256_update(&h,src,EACH);sha256_final(&h,out);
}
/* Authenticate both whole extents before the first write. The second read must
 * match the per-sector digests retained in RAM, even after media change. */
static int pass(int extra,int writing){
    FIL file;sha256_t ctx;uint8_t sum[32];
    const uint8_t *h=claim();
    if(interrupted() || (extra && !h) ||
       f_open(&file,extra?X_FILE:J_FILE,FA_READ)!=FR_OK)return 3;
    int error=4;
    if(f_size(&file)==BLOCKS*EACH){
        disp_rect(16,writing?184:174,448,4,0x29c9);
        sha256_init(&ctx);
        for(unsigned i=0;i<BLOCKS;i++){
            UINT n;
            if(interrupted()||f_read(&file,STAGED,EACH,&n)!=FR_OK||n!=EACH||interrupted()){
                error=3;break;
            }
            if(!i && extra && (cached(STAGED)||matches(STAGED,4096,spec[0].head)))break;
            if(!writing){
                digest(STAGED,piece[i]);
                sha256_update(&ctx,STAGED,EACH);
                int last=i+1==BLOCKS;
                if(i+1==BANK_LEN/EACH||last){
                    sha256_final(&ctx,sum);
                    const uint8_t *want=extra?h+32*last:(last?shared_hash:spec[0].payload);
                    if(memcmp(sum,want,32))break;
                    sha256_init(&ctx);
                }
            }else{
                digest(STAGED,sum);
                if(memcmp(sum,piece[i],32)||space_block((uint32_t)bank[0]-0x18000000u,i,STAGED))break;
            }
            tf_read=(i+1)*EACH;
            disp_rect(16,writing?184:174,(i+1)*448/BLOCKS,4,writing?0xfda5:0x4e9f);
            bg_poll();
            if(i+1==BLOCKS)error=0;
        }
    }
    if(f_close(&file)!=FR_OK||interrupted())return 3;
    return error;
}
static int preflight(int extra){
    if(extra && !claim())return 4;
    int rc=pass(0,0);
    if(rc)return rc;
    if(extra && (rc=pass(1,0)))return rc;
    if(paired(extra))return 7;
    return claim()?8+extra:4;
}
int space_confirm(int extra){
    /* A new mount and complete preflight after the hold. The second pass
     * never trusts the previous directory listing or the preview. */
    if(inhibit31||!claim()||physical()<0||(REG32(0x3fefa010u)&0xff0000u)!=0xeb0000u)return 4;
    int rc=tf_scan();
    if(!rc)rc=preflight(extra);
    if(rc!=8+extra)return rc;
    /* The application must be independently usable before borrowing stock.
     * Restoration remains possible if the application stream itself is bad. */
    if(extra && unpack_lite(candidate))return 4;
    rc=pass(extra,1);
    identify(0);
    if(rc)return rc;
    return paired(extra)?10:4;
}
