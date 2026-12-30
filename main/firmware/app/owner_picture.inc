/* J140 PICTURE / SSTV. The live receiver, the selected historical
 * image and an outstanding SD write never share a pixel. */
enum { PIC_HOME,PIC_RX,PIC_ALBUM,PIC_INFO };
static struct {int page,slot,loading,error,used,invalid,from;unsigned epoch;} pic;
static void pic_start_view(void) {memset(&pic,0,sizeof pic);pic.epoch=api_album_epoch;}
static void pic_path(int slot,char *b) {snprintf_(b,40,"/IC-705/Picture/SSTV%04u.BMP",slot);}
static void pic_list(void) {
    if(pic.page!=PIC_ALBUM && !pic.slot)pic.from=pic.page;
    pic.page=PIC_ALBUM;pic.used=pic.invalid=pic.error=pic.slot=pic.loading=0;
    for(int i=1;i<=8;i++){
        char b[40];pic_path(i,b);
        int n=api_file_size(b);if(n==-4)n=api_file_size(b);
        if(n==153666)pic.used|=1<<i;
        else if(n>=0)pic.invalid|=1<<i;
        m_radio_sample();
    }
}
static void pic_select(int i) {
    char path[40];uint8_t b[66];pic_path(i,path);
    pic.error=0;
    if(!(pic.used&(1<<i)))return;
    if(!dg_album() || api_file_size(path)!=153666 || api_file_read(path,0,b,66)!=66 ||
       memcmp(b,"BM",2)||od_read32(b+2)!=153666 || od_read32(b+10)!=66 ||
       od_read32(b+14)!=40 || od_read32(b+18)!=320 || od_read32(b+22)!=0xffffff10u ||
       od_read32(b+26)!=0x100001 || od_read32(b+30)!=3 || od_read32(b+54)!=0xf800 ||
       od_read32(b+58)!=0x7e0 || od_read32(b+62)!=31){pic.error=1;return;}
    pic.slot=i;pic.loading=240;pic.page=PIC_RX;
}
static void pic_save(void) {
    struct dg_image im;
    uint16_t *frozen=dg_album();
    if(api_album_status==-1)return;
    if(!frozen || !dg_image(&im) || im.busy || !im.done || !im.rows || !im.w || !im.h){pic.error=2;return;}
    frozen+=320*240;
    for(unsigned y=0;y<240;y++){
        unsigned sy=y*im.h/240;
        for(unsigned x=0;x<320;x++)frozen[y*320+x]=sy<im.rows?im.px[sy*im.w+x*im.w/320]:0;
        if(!(y&15))m_radio_sample();
    }
    struct o705_img_save m={.addr=(uint32_t)(uintptr_t)frozen,.w=320,.h=240,.prefix="HIST"};
    memcpy(m.prefix+4,&api_album_epoch,4);
    pic.error=0;api_album_status=api_cmd(O705_MSG_IMG_SAVE,&m,sizeof m)?-1:-2;
}
static void pic_blit(const struct dg_image *im,int x,int y,int width,int height) {
    if(!im->px || !im->w || !im->h || !im->rows)return;
    int w=width,h=width*im->h/im->w;
    if(h>height){h=height;w=h*im->w/im->h;}
    x+=(width-w)/2;y+=(height-h)/2;
    for(int j=0;j<h;j++){
        int sy=j*im->h/h;
        if(sy>=im->rows)break;
        uint16_t *dst=gfx_fb+(y+j)*480+x;
        const uint16_t *src=im->px+sy*im->w;
        if(w==im->w)gfx_copy(dst,src,w);
        else for(int i=0;i<w;i++)dst[i]=src[i*im->w/w];
        if(!(j&15))m_radio_sample();
    }
    dgv_pic_drawn++;
}
/* A single receiver. Draw the live thumbnail at 4:3, and reserve the
 * 320 x 240 display for the original pixels. Progress is decoded rows. */
static void pic_title(const char *title,const char *value) {
    bi_string(8,236,18,15,OD_ACC,0,title);
    bi_string(246,226,18,13,OD_DIM,2,value);
    gfx_rect(0,23,480,1,OD_EDGE);
}
static void pic_progress(const struct dg_image *im,int x,int y,int w) {
    gfx_rect(x,y,w,4,OD_EDGE);
    if(im->h && im->rows) {
        int n=im->rows>=im->h?w:(im->rows*w)/im->h;
        gfx_rect(x,y,n?n:1,4,OD_ACC);
    }
}
static void pic_value(int y,const char *label,const char *value) {
    bi_string(216,98,y,13,OD_DIM,0,label);
    bi_string(316,156,y,13,OD_INK,2,value);
}
static const char *pic_state(const struct dg_image *im) {
    if(!im->w)return OD("等待图像头","Waiting for VIS");
    if(im->busy)return OD("接收中","Receiving");
    if(im->rows==im->h)return OD("接收完成","Complete");
    return OD("接收中断","Incomplete");
}
static void pic_draw(const struct dg_status *st,const struct o705_utc *u,struct dg_image *im) {
    static int previous;
    char b[64],size[24],rows[24];
    if(pic.epoch!=api_album_epoch)pic_start_view();
    if(pic.page==PIC_HOME) {
        od_header(st,u,1);
        gfx_rect(0,84,480,188,OD_ROW);
        gfx_rect(7,87,194,146,OD_EDGE);
        gfx_rect(8,88,192,144,ui_pal[K_SCOPE]);
        if(im->rows)pic_blit(im,8,88,192,144);
        else {
            /* Four registration marks around an empty frame. */
            for(int i=0;i<4;i++){
                int x=i&1?192:15,y=i&2?224:95;
                gfx_rect(x-(i&1?10:0),y,11,1,OD_DIM);
                gfx_rect(x,y-(i&2?10:0),1,11,OD_DIM);
            }
            bi_string(15,178,165,13,OD_DIM,1,pic_state(im));
        }
        bi_string(216,168,106,15,OD_ACC,0,OD("接收图像","RX PICTURE"));
        gfx_rect(216,115,256,1,OD_EDGE);
        pic_value(138,OD("模式","Mode"),im->w?im->title:"AUTO VIS");
        if(im->w)snprintf_(size,sizeof size,"%u x %u",im->w,im->h);
        pic_value(164,OD("尺寸","Size"),im->w?size:"--");
        if(im->h)snprintf_(rows,sizeof rows,"%u / %u",im->rows,im->h);
        pic_value(190,OD("接收行","Rows"),im->h?rows:"--");
        pic_progress(im,216,201,256);
        bi_string(216,256,227,13,OD_DIM,0,im->w?pic_state(im):
                  !dgv_running || st->state==DG_ST_FAULT?OD("解码已停止","Decoder stopped"):
                  st->state==DG_ST_WAIT_IQ?OD("等待信号","Waiting for IQ"):OD("自动识别","Auto detect"));
        od_key(2,238,92,32,OD("收图","View"),0);
        od_key(98,238,92,32,OD("历史","Album"),0);
        od_key(194,238,92,32,OD("信息","Info"),0);
        od_key(290,238,92,32,"1ST",-1);
        od_key(386,238,92,32,OD("发送","Send"),-1);
        return;
    }
    gfx_fill(OD_ROW);
    if(pic.page==PIC_ALBUM) {
        if(api_album_status>0 && previous!=api_album_status)pic_list();
        previous=api_album_status;
        int used=0;
        for(int i=1;i<=8;i++){
            int l=(i-1)%2*240+2,t=(i-1)/2*44+30;
            if((pic.used|pic.invalid)&(1<<i))used++;
            snprintf_(b,sizeof b,"%s  %02u",pic.used&(1<<i)?"SSTV":pic.invalid&(1<<i)?OD("损坏","Invalid"):OD("空","Empty"),i);
            od_key(l,t,236,40,b,pic.used&(1<<i)?0:-1);
        }
        snprintf_(b,sizeof b,"%u / 8",used);
        pic_title(OD("保存与历史","Save / history"),bi_card?b:OD("无卡","No card"));
        const char *status=pic.error==1?OD("无法读取图像","Cannot read image"):
            !bi_card?OD("无存储卡","No SD card"):
            pic.error==2?OD("等待图像完成","Waiting for a completed image"):
            api_album_status==-1?OD("保存中","Saving"):
            api_album_status==-2?OD("未保存","Not saved"):
            api_album_status==-3?OD("历史已满","Album full"):
            api_album_status>0?OD("已保存","Saved"):"";
        bi_string(8,464,225,13,OD_CQ,1,status);
        od_key(2,238,156,32,OD("保存","Save"),im->done && im->rows && bi_card && api_album_status!=-1?0:-1);
        od_key(162,238,156,32,OD("刷新","Refresh"),0);
        od_key(322,238,156,32,OD("返回","Back"),0);
        return;
    }
    if(pic.page==PIC_INFO) {
        pic_title(OD("收图信息","SSTV info"),im->w?im->title:"AUTO VIS");
        int n=0;
        for(int i=0;i<nl && n<7;i++)
            if(lines[nl-1-i].mode==DG_SSTV) {
                bi_string(8,464,44+n*29,13,OD_INK,0,lines[nl-1-i].text);
                gfx_rect(8,52+n*29,464,1,OD_EDGE);n++;
            }
        if(!n)bi_string(8,464,135,13,OD_DIM,1,pic_state(im));
        od_key(2,238,156,32,OD("收图","View"),0);
        od_key(162,238,156,32,OD("清除","Clear"),im->busy?-1:0);
        od_key(322,238,156,32,OD("返回","Back"),0);
        return;
    }
    if(pic.slot){
        uint16_t *pixels=dg_album();
        if(pic.loading){
            char path[40];pic_path(pic.slot,path);
            int off=(240-pic.loading)*640;
            if(!pixels || api_file_read(path,66+off,(uint8_t *)pixels+off,15360)!=15360) {
                pic.loading=pic.slot=0;pic.error=1;pic.page=PIC_ALBUM;pic_draw(st,u,im);return;
            }
            pic.loading-=24;
        }
        im->px=pixels;im->w=320;im->h=240;im->rows=240-pic.loading;
        snprintf_(im->title,sizeof im->title,"SSTV %02u",pic.slot);
    }
    pic_title(pic.slot?OD("接收历史","History"):OD("接收图像","RX picture"),
              pic.slot?im->title:pic_state(im));
    gfx_rect(4,28,320,240,ui_pal[K_SCOPE]);
    pic_blit(im,4,28,320,240);
    if(!im->rows)bi_string(6,316,153,13,OD_DIM,1,OD("等待图像头","Waiting for VIS"));
    bi_string(336,136,49,13,OD_DIM,0,OD("模式","Mode"));
    bi_string(336,136,73,13,OD_INK,0,im->w?im->title:"AUTO VIS");
    if(im->w)snprintf_(size,sizeof size,"%u x %u",im->w,im->h);
    bi_string(336,136,106,13,OD_DIM,0,OD("尺寸","Size"));
    bi_string(336,136,130,15,OD_INK,0,im->w?size:"--");
    if(im->h)snprintf_(rows,sizeof rows,"%u / %u",im->rows,im->h);
    bi_string(336,136,163,13,OD_DIM,0,OD("接收行","Rows"));
    bi_string(336,136,187,15,OD_INK,0,im->h?rows:"--");
    pic_progress(im,336,200,136);
    od_key(330,238,86,32,OD("保存/历史","Album"),0);
    od_key(420,238,58,32,OD("返回","Back"),0);
}
static int pic_back(void){
    if(pic.page==PIC_HOME)return 0;
    if(pic.page==PIC_RX && pic.slot)pic_list();
    else {pic.page=pic.page==PIC_ALBUM?pic.from:PIC_HOME;pic.slot=pic.loading=0;}
    od_mark();return 1;
}
static void pic_touch(int x,int y,int held){
    if(pic.page==PIC_HOME) {
        if(y<84){od_top(x,y,held);return;}
        if(od_hit(x,y,7,87,194,146)||od_hit(x,y,2,238,92,32))pic.page=PIC_RX;
        else if(od_hit(x,y,98,238,92,32))pic_list();
        else if(od_hit(x,y,194,238,92,32))pic.page=PIC_INFO;
        else if(od_hit(x,y,290,238,92,32)||od_hit(x,y,386,238,92,32))od_notice=1;
    }else if(pic.page==PIC_RX){
        if(od_hit(x,y,420,238,58,32))pic_back();
        else if(od_hit(x,y,330,238,86,32))pic_list();
    }else if(od_hit(x,y,322,238,156,32))pic_back();
    else if(pic.page==PIC_INFO){
        if(od_hit(x,y,2,238,156,32))pic.page=PIC_RX;
        else if(od_hit(x,y,162,238,156,32) && dg_image_clear()){nl=0;pic.page=PIC_HOME;}
    }else if(pic.page==PIC_ALBUM){
        for(int i=1;i<=8;i++)if(od_hit(x,y,(i-1)%2*240+2,(i-1)/2*44+30,236,40))pic_select(i);
        if(od_hit(x,y,2,238,156,32) && bi_card)pic_save();
        if(od_hit(x,y,162,238,156,32))pic_list();
    }
}
