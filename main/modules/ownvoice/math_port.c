/* AAPCS32 represents long double and double identically. */
#include "own_math.h"
_Static_assert(sizeof(long double)==sizeof(double),"AAPCS32");
long double cosl(long double x) {return cos(x);}
long double sinl(long double x) {return sin(x);}
long lrintf(float x) {
    long n;
    __asm__("vcvtr.s32.f32 %1, %2\n\tvmov %0, %1":"=r"(n),"=t"(x):"t"(x));
    return n;
}
