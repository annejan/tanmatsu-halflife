// SPDX-License-Identifier: GPL-3.0-or-later
// Compares the fixed-point resampling of patch 0009 with upstream's double
// loop (engine/client/sound/s_mix.c, S_MixMonoLerp16) on white noise, the
// worst case. cc -O2 tools/mixtest/mixtest.c -o mixtest && ./mixtest
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
typedef unsigned int uint;
typedef struct { int left, right; } portable_samplepair_t;
#define S_FRAC_BITS 24
#define S_FRAC_ONE (1u<<S_FRAC_BITS)
#define S_FRAC_MASK (S_FRAC_ONE-1)
static void old_lerp(portable_samplepair_t *pbuf,const int*volume,const int16_t*data,double offset_frac,double rate_scale,int n){
 uint sample_idx=0; for(int i=0;i<n;i++){int s=(int)(data[sample_idx]*(1.0-offset_frac)+data[sample_idx+1]*offset_frac);
 pbuf[i].left+=(s*volume[0])>>8; pbuf[i].right+=(s*volume[1])>>8; offset_frac+=rate_scale; sample_idx+=(uint)offset_frac; offset_frac-=(uint)offset_frac;}}
static void new_lerp(portable_samplepair_t *pbuf,const int*volume,const int16_t*data,double offset_frac,double rate_scale,int n){
 uint sample_idx=0; uint frac=(uint)(offset_frac*S_FRAC_ONE); const uint step=(uint)(rate_scale*S_FRAC_ONE);
 for(int i=0;i<n;i++){const int a=data[sample_idx]; int s=a+(int)(((data[sample_idx+1]-a)*(int64_t)frac)>>S_FRAC_BITS);
 pbuf[i].left+=(s*volume[0])>>8; pbuf[i].right+=(s*volume[1])>>8; frac+=step; sample_idx+=frac>>S_FRAC_BITS; frac&=S_FRAC_MASK;}}
int main(){ static int16_t d[8192]; for(int i=0;i<8192;i++) d[i]=(int16_t)(rand()%65536-32768);
 int vol[2]={255,128}; double rates[]={0.5,11025.0/22050*0.97,1.0,1.37,2.0}; int maxd=0;
 for(int r=0;r<5;r++) for(int k=0;k<200;k++){ portable_samplepair_t a[1024]={0},b[1024]={0}; double off=(rand()%1000)/1000.0;
  old_lerp(a,vol,d,off,rates[r],1024); new_lerp(b,vol,d,off,rates[r],1024);
  for(int i=0;i<1024;i++){int e=abs(a[i].left-b[i].left); if(e>maxd)maxd=e;}}
 printf("max difference in a mixed sample: %d (of 32767*255>>8)\n",maxd); }
