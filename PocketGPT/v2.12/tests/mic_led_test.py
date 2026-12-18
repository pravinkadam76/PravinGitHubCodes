"""Exercise the sketch's actual LED function with a mock pixel."""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[1]
sketch=(root/'PocketGPT/PocketGPT.ino').read_text()
color=sketch[sketch.index('void color('):sketch.index('void errorFlash(')]
source=r'''
#include <cstdint>
#include <cassert>
namespace MicPrivacy { bool muted=false; }
struct Pixel {
  uint32_t last=0;
  uint32_t Color(uint8_t r,uint8_t g,uint8_t b){return (r<<16)|(g<<8)|b;}
  void setPixelColor(unsigned i,uint32_t v){assert(i==0);last=v;}
  void show(){}
} pixel;
''' + color + r'''
int main(){
  color(0,180,0);assert(pixel.last==0x00b400);
  MicPrivacy::muted=true;
  for(int i=0;i<256;i++){color(i,255-i,i);assert(pixel.last==0xff0000);}
  color(0,0,0);assert(pixel.last==0xff0000);
  MicPrivacy::muted=false;
  color(0,0,255);assert(pixel.last==255);
}
'''
with tempfile.TemporaryDirectory() as t:
    path=Path(t)/'led'
    subprocess.run(['g++','-std=gnu++11','-x','c++','-','-o',str(path)],input=source,text=True,check=True)
    subprocess.run([str(path)],check=True)
print('Mute overrides requested LED colours with solid red and releases correctly.')
