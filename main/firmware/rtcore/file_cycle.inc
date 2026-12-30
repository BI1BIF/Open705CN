/* Keep previous downloads under a fresh 8.3 name. Rename only recognized
 * OTA artifacts, after a fresh offer and explicit download. No unlink or
 * truncate of a previous package, no changes to BJA/BJB recovery banks. */
static const char *archive31(const char *path,int request)
{
    FILINFO info;
    FRESULT stat=f_stat(path,&info);
    if (stat==FR_NO_FILE) return 0;
    if (stat!=FR_OK || (info.fattrib&(AM_DIR|AM_RDO))) return "file";
    if (!same_card()) return "noTF";
    UINT n=0;
    uint32_t bytes=request?120u:sizeof(struct bi_manifest);
    if (info.fsize>0) {
        if (info.fsize<bytes || info.fsize>(request?120u:BANK_BYTES+bytes)) return "exists";
        if (f_open(&job.file,path,FA_READ)!=FR_OK) return "file";
        int ok=f_read(&job.file,fbuf,bytes,&n)==FR_OK && n==bytes;
        if (!same_card() || f_close(&job.file)!=FR_OK || !ok) return "file";
        if (request) {
            if (memcmp(fbuf,"BIFLOW01",8) || fbuf[12]!=job.region || fbuf[13]!=job.slot ||
                fbuf[14]!=1 || fbuf[15]>1 || crc32_upd(0,fbuf,116)!=le32(fbuf+116)) return "exists";
        } else {
            struct bi_manifest *m=(void*)fbuf;
            if ((memcmp(m->magic,"O705UP01",8) && memcmp(m->magic,"O705BT01",8)) ||
                m->kind!=1 || m->layout!=1 || memcmp(m->cache.magic,"O7CACHE1",8) ||
                m->cache.region!=job.region || m->cache.slot!=job.slot ||
                m->cache.crc!=crc32_upd(0,&m->cache,252)) return "exists";
        }
    }
    /* Old bytes remain available, but never authorize another trial. */
    char dst[32];
    uint32_t base=ccnt_read()&0xffffffu;
    for (unsigned i=0;i<8 && same_card();i++) {
        snprintf_(dst,sizeof dst,"/OPEN705/O%c%06x.%s",job.slot,(base+i)&0xffffffu,request?"RQ0":"OLD");
        FRESULT r=f_rename(path,dst);
        if (r==FR_OK) return same_card()?0:"noTF";
        if (r!=FR_EXIST) return "file";
    }
    return "exists";
}
