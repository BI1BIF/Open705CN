/* Home only. The frequency underline ends at row 74, the spectrum starts
 * at 102. Keep both lines, including portable calls (slash) and descenders,
 * completely inside their own 26-row widget even on a partial refresh. */
enum { CAPTION_X=166, CAPTION_W=206 };
struct caption_box { int up,down,width; };
static struct caption_box caption_box(const char *s)
{
    struct caption_box b={0};
    while (*s) {
        const struct glyph *g=glyph(11,decode(&s));
        if (!g) g=glyph(13,'?');
        if (!g) continue;
        const struct glyph_shape *box=&glyph_shapes[g->shape];
        if (b.up < -box->y) b.up=-box->y;
        if (b.down < box->y+box->h) b.down=box->y+box->h;
        b.width+=g->adv;
    }
    return b;
}

static int caption_pair(const struct uiw *w,const char *a,const char *b,int *y1,int *y2)
{
    struct caption_box first=caption_box(a),last=caption_box(b);
    if (first.width>CAPTION_W || last.width>CAPTION_W) return 0;
    int lo=w->y+first.up, hi=w->y+w->h-last.down;
    int spacing=first.down+1+last.up;
    if (hi-lo<spacing) return 0;
    int p=w->y+12;
    if (p<lo) p=lo;
    if (p>hi-spacing) p=hi-spacing;
    int q=w->y+w->h-1;
    if (q<p+spacing) q=p+spacing;
    if (q>hi) q=hi;
    *y1=p; *y2=q;
    return 1;
}

/* An overlong RadioText or notice must not spill into the scope. Show
 * complete word-bounded lines in sequence only when the pair cannot fit.
 * Work is done on a text or page change, never per spectrum row. */
static unsigned caption_draw(const struct uiw *w,const char *a,const char *b,uint16_t col,unsigned page)
{
    int first,last;
    if (*a && *b && caption_pair(w,a,b,&first,&last)) {
        bi_string(CAPTION_X,CAPTION_W,first,11,col,1,a);
        bi_string(CAPTION_X,CAPTION_W,last,11,DIM,1,b);
        return 1;
    }
    char line[96];
    unsigned n=0;
    for (int i=0;i<2;i++) {
        const char *s=i?b:a;
        while (*s) {
            const char *tail=bi_line(line,sizeof line,s,CAPTION_W,11);
            if (tail==s) break;
            if (n++==page)
                bi_string(CAPTION_X,CAPTION_W,w->y+w->h-6,text_width(line,13)>CAPTION_W?11:13,
                          i && *a?DIM:col,1,line);
            s=tail;
        }
    }
    return n?n:1;
}
