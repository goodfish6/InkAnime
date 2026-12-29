#pragma once
#include <stdint.h>
#include "model_data.h"

namespace Anime {
constexpr int width=160, height=120, pixels=width*height;
constexpr unsigned macs=AnimeModel::kHidden*10;
struct Rgb { uint8_t r,g,b; };
struct Arena { uint8_t patch[9], hidden[AnimeModel::kHidden], alpha; };
struct Maps { uint8_t gray[pixels], ink[pixels]; };
static Arena arena;
static Maps maps;

inline uint8_t saturate(int x) {
  return x < 0 ? 0 : (x > 255 ? 255 : x);
}

inline Rgb unpack(uint16_t pixel) {
  return {uint8_t((pixel >> 11) * 255 / 31), uint8_t(((pixel >> 5) & 63) * 255 / 63),
          uint8_t((pixel & 31) * 255 / 31)};
}

inline uint16_t pack(Rgb rgb) {
  return ((rgb.r & 248) << 8) | ((rgb.g & 252) << 3) | (rgb.b >> 3);
}

inline int luma(uint16_t pixel) {
  const Rgb c = unpack(pixel);
  return (77 * c.r + 150 * c.g + 29 * c.b) >> 8;
}


// Center raw brightness at 128 for signed input (zero point 0).
// Hidden and output activations store q + 128, with int32 accumulation.
inline uint8_t infer(const uint8_t* patch) {
  using namespace AnimeModel;
  int score = kB2[0];
  for (int h=0; h<kHidden; ++h) {
    int sum=kB1[h];
    for (int j=0; j<9; ++j) sum += (int(patch[j])-128)*kW1[9*h+j];
    arena.hidden[h]=saturate((sum+64)>>7);
    score += arena.hidden[h]*kW2[h];
  }
  arena.alpha=saturate((score+16)>>5);
  return arena.alpha;
}

inline int bound(int i, int limit) {
  return i<0 ? 0 : (i>=limit ? limit-1 : i);
}
inline unsigned lines() {
  unsigned check=0;
  for (int y=0; y<height; ++y) {
    for (int x=0; x<width; ++x) {
      int k=0;
      for (int dy=-1; dy<=1; ++dy) {
        const int row=bound(y+dy,height)*width;
        for (int dx=-1; dx<=1; ++dx)
          arena.patch[k++]=maps.gray[row+bound(x+dx,width)];
      }
      const uint8_t alpha=infer(arena.patch);
      maps.ink[y*width+x]=alpha;
      check+=alpha;
    }
  }
  return check;
}

// Select the smoothest overlapping 3x3 quadrant of a 5x5 window.
// This preserves sharp contours while reducing texture inside a region.
inline Rgb smooth(const uint16_t* src, int x, int y) {
  int best=10000000;
  Rgb result{};
  const int center=maps.gray[y*width+x];
  for (int v=-2; v<=0; v+=2) {
    for (int u=-2; u<=0; u+=2) {
      int sum=0, squares=0, r=0,g=0,b=0;
      for (int j=0;j<3;++j) {
        int row=bound(y+v+j,height)*width;
        for (int k=0;k<3;++k) {
          const int i=row+bound(x+u+k,width);
          const int l=maps.gray[i];
          sum+=l; squares+=l*l;
          const Rgb c=unpack(src[i]);
          r+=c.r; g+=c.g; b+=c.b;
        }
      }
      const int diff=sum-9*center;
      const int cost=9*squares-sum*sum+diff*diff/2;
      if (cost<best) {
        best=cost;
        result={uint8_t(r/9),uint8_t(g/9),uint8_t(b/9)};
      }
    }
  }
  return result;
}

inline Rgb cel(Rgb c) {
  int y=(77*c.r+150*c.g+29*c.b)>>8;
  const int band=y<31?26:y<62?54:y<93?94:y<128?139:y<162?174:y<196?207:y<225?232:248;
  const int tone=(band*4+y)/5;
  const int cold=(255-y)/13;
  return {saturate(tone+(c.r-y)*14/10+7-cold/2),
          saturate(tone+(c.g-y)*13/10+3),
          saturate(tone+(c.b-y)*14/10+cold)};
}

inline int apply(const uint16_t* src,uint16_t* dst,int mode) {
  for(int i=0;i<pixels;++i) maps.gray[i]=luma(src[i]);
  for(int y=0;y<height;++y)
    for(int x=0;x<width;++x) dst[y*width+x]=pack(smooth(src,x,y));
  for(int i=0;i<pixels;++i) maps.gray[i]=luma(dst[i]);
  lines();
  for(int i=0;i<pixels;++i) {
    const Rgb c=mode==1 ? Rgb{255,253,245} : cel(unpack(dst[i]));
    const int weight=mode==2 ? 0 : saturate((maps.ink[i]-34)*2);
    auto mix=[&](int base,int ink) { return uint8_t((base*(255-weight)+ink*weight)/255); };
    dst[i]=pack({mix(c.r,28),mix(c.g,26),mix(c.b,50)});
  }
  return pixels;
}
}  // namespace Anime
