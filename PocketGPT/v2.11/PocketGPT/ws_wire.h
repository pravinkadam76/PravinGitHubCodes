#pragma once
#include <stdint.h>
#include <stddef.h>
// RFC 6455 frame header helpers; independent of ESP32 and unit-testable.
namespace PocketWire {
inline size_t clientHeader(uint8_t *out,uint8_t opcode,size_t n,const uint8_t mask[4]){
  size_t p=0;out[p++]=0x80|(opcode&15);
  if(n<126)out[p++]=0x80|(uint8_t)n;
  else if(n<=65535){out[p++]=0x80|126;out[p++]=(uint8_t)(n>>8);out[p++]=(uint8_t)n;}
  else {out[p++]=0x80|127;uint64_t v=n;for(int i=7;i>=0;i--)out[p++]=(uint8_t)(v>>(8*i));}
  for(size_t i=0;i<4;i++)out[p++]=mask[i];
  return p;
}
inline uint64_t networkLength(const uint8_t *p,size_t n){
  uint64_t x=0;for(size_t i=0;i<n;i++)x=(x<<8)|p[i];return x;
}
inline void maskPayload(uint8_t *dst,const uint8_t *src,size_t n,size_t offset,const uint8_t mask[4]){
  for(size_t i=0;i<n;i++)dst[i]=src[i]^mask[(offset+i)&3];
}
// Pack a single masked client frame for one bounded TLS write. Returns 0 if
// the output is too small; never transmits a partial frame.
inline size_t packClientFrame(uint8_t *dst,size_t capacity,uint8_t opcode,
                              const uint8_t *payload,size_t n,const uint8_t mask[4]){
  uint8_t header[14];size_t h=clientHeader(header,opcode,n,mask);
  if(!dst||(!payload&&n)||capacity<h||n>capacity-h)return 0;
  for(size_t j=0;j<h;j++)dst[j]=header[j];
  if(n)maskPayload(dst+h,payload,n,0,mask);
  return h+n;
}
inline bool validServerHeader(uint8_t first,uint8_t second){
  return !(first&0x70) && !(second&0x80); // no negotiated extensions, server must not mask
}
}
