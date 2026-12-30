#include "Vsim.h"
#include <cstdio>
#include <string>
#include <algorithm>
#include <cstdlib>
#include <cassert>
#include <cmath>
int main(int argc,char **argv){
 if(argc!=9 || atoi(argv[7])<0 || atoi(argv[7])>4) return 2;
 FILE *in=fopen(argv[1],"rb"),*out=fopen(argv[2],"wb");assert(in&&out);
 Vsim t; double fs=64512000, fc=25412000, fsc=4433618.75;
 t.inc=uint32_t(llround((fc)/fs*4294967296.));t.inc_c=uint32_t(llround((fc+fsc)/fs*4294967296.));t.gain=atoi(argv[3]);
 t.inc=uint32_t((strtoull(argv[5],0,10)*1116964193ull+8388608)>>24);
 t.inc_c=uint32_t(((4433619ull+strtoull(argv[5],0,10))*1116964193ull+8388608)>>24);
 t.color_in=atoi(argv[6]);t.wbr=1;
 t.tv=1; t.sid=atoi(argv[7]); t.tune=atoi(argv[8])&63;
 int ng=0;uint32_t word=0; int lev=0;int count=0;
 FILE *l=fopen((std::string(argv[2])+".level").c_str(),"wb");assert(l);
 t.adc=0;t.ld=0;t.rst=1;
 for(int n=0;n<8;n++){t.clk=0;t.eval();t.clk=1;t.eval();}
 t.rst=0;
 for(int j=0;j<atoi(argv[4]);j++){t.clk=0;t.eval();t.clk=1;t.eval();}
 int off[]={0,4500000,5500000,5999600,6500000};
 long adj=off[t.sid]+atoi(argv[8])*2000;
 int err=int(t.incw-(t.sid?t.inc+((adj*1116964193LL+8388608)>>24):t.inc_c));
 assert(abs(err)<=17);
 t.wbr=0;short b[1344];int frame=0;
 while(frame<60000 && fread(b,sizeof b,1,in)==1){
  for(int i=0;i<1344;i++){
   t.ld=i==1323;t.adc=b[i];t.clk=0;t.eval();
   if(t.wv)count++; if(t.ld){uint32_t w[]={t.al,t.ar,t.bl,t.br};
    if(frame==32)assert(w[0]==(t.color_in?0x705aa5d0u:0x705aa5e0u)&&w[2]==(t.color_in?0x705aa5d1u:0x705aa5e1u)&&w[1]==~w[0]&&w[3]==~w[2]);
    if(frame>32){
     assert(count==1);
     if(t.sid){
      uint8_t a=uint8_t(w[3]>>(t.color_in?24:8));
      int expected=std::clamp(int(t.pcm<<8)>>24,-64,63);
      assert((int(int8_t(a))>>1)==expected);
      if((frame-33)%24==0)lev=t.lev;
      word=(word*2+(a&1))&0xffffff;
      if((frame-33)%24==23){assert(word==0xAA5500+lev);ng++;}
     }
     fputc(t.lev,l);fwrite(w,16,1,out);
    }
    count=0;
   }
   t.clk=1;t.eval();
  }
  frame++;
 }
 assert(t.slips==0);printf("error %d wl8 frames %d ",err,ng);printf("frames %d slips %d\n",frame,t.slips);
}
