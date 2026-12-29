#include "../InkAnime/renderer.h"
#include <cstdio>
#include <initializer_list>
using namespace Anime;
int main(int argc, char** argv) {
  if (argc != 3) return 1;
  FILE *in=fopen(argv[1],"rb"), *out=fopen(argv[2],"wb");
  if (!in || !out) return 2;
  uint16_t src[pixels], dst[pixels];
  if (fread(src,sizeof(src),1,in)!=1) return 3;
  for (int mode : {2,1,0}) {
    apply(src,dst,mode);
    fwrite(dst,sizeof(dst),1,out);
  }
  fwrite(maps.gray,1,pixels,out);
  fwrite(maps.ink,1,pixels,out);
  fclose(in);
  return fclose(out);
}
