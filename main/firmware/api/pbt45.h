/* Geometry shared by DSP word 20 and the native graph.
 * Signed low edge and positive high edge are encoded on a 25 Hz grid.
 * AM demodulation is centred, so it only has a width control. */
#ifndef PBT45_H
#define PBT45_H
static inline void pbt45_edges(int centre,int am,int *width,int *shift,int *lo,int *hi)
{
    int w=*width, s=*shift;
    if (w<100) w=100;
    if (w>(am?10000:8000)) w=am?10000:8000;
    w=((w+25)/50)*50;
    centre=((centre+12)/25)*25;
    if (s>2000) s=2000;
    if (s< -2000) s=-2000;
    s=s/25*25;
    if (am) s=0;
    /* b must stay positive, (a+8000)/25 must fit 9 bits. */
    int mid=centre+s;
    if (mid+w/2<25) mid=25-w/2;
    if (mid-w/2>4775) mid=4775+w/2;
    if (mid+w/2>8000) mid=8000-w/2;
    *lo=mid-w/2; *hi=mid+w/2;
    *width=w; *shift=mid-centre;
}
#endif
