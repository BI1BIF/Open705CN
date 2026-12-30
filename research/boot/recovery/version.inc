static int number31(const char *p){
    unsigned i=1,v=0;
    if(*p!='v')return -1;
    for(int k=0;k<3;k++){
        if(k && (i>=16 || p[i++]!='.'))return -1;
        unsigned val=0,j=i;
        while(i<16 && p[i]>='0' && p[i]<='9'){
            val=val*10+p[i++]-'0';
            if(val>999)return -1;
        }
        if(i==j || (p[j]=='0' && i>j+1))return -1;
        v=v*1000+val;
    }
    if(i>=16)return -1;
    while(i<16)if(p[i++])return -1;
    return (int)v;
}
static int newer31(void){
    const B *p=B31_XIP(base);
    if(memcmp(p,"O7CACHE1",8))p+=256;
    const struct bi_cache *h=(const struct bi_cache*)p;
    int from=number31(r.current),to=number31(r.target);
    /* Only the trusted running app can authorize graduation from Beta.
     * The signed target must be stable, bound to the exact approved request. */
    return !memcmp(h->magic,"O7CACHE1",8) && !memcmp(h->tag,r.current,16)
        && h->region=='J' && h->abi==1 && h->crc==crc32_upd(0,h,252)
        && ((p==B31_XIP(base) && h->slot==a.slot) || (p!=B31_XIP(base) && h->slot=='*'))
        && !memcmp(h->reserved,(B[88]){0},88)
        && from>=0 && (to>from || (to==from && !r.beta));
}
