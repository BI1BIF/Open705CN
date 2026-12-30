/* ARM VFPv3-D32. Extra musl declarations used by the speech analysis. */
#pragma once
#include <math.h>
double fmin(double,double), fmax(double,double), acos(double), hypot(double,double);
double exp2(double), log2(double), scalbn(double,int);
float fminf(float,float), fmaxf(float,float);
long lrintf(float), lround(double);
long double sinl(long double), cosl(long double);
void sincos(double,double *,double *);
float rintf(float);
