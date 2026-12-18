"""Compile the actual makeKey() helper against both API name variants.
Host-only: mocks Mbed TLS API signatures using OpenSSL SHA1/base64 to
validate the exact RFC6455 accept-hash test vector and error handling.
Requires Python 3, g++ and OpenSSL development headers.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
header = (root / "PocketGPT/direct_ws.h").read_text()
helper = header[header.index("inline bool makeKey("):header.index("// Return HTTP code")]
prefix = r'''
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cassert>
#include <openssl/sha.h>
#include <openssl/evp.h>
// Only the API exposed by the selected version is defined.
static bool hashFailure=false;
#if MBEDTLS_VERSION_NUMBER >= 0x03000000
static int mbedtls_sha1(const unsigned char *p,size_t n,unsigned char *out){
#else
static int mbedtls_sha1_ret(const unsigned char *p,size_t n,unsigned char *out){
#endif
  if(hashFailure)return -1;
  return SHA1(p,n,out)?0:-1;
}
static int mbedtls_base64_encode(unsigned char *out,size_t capacity,size_t *n,const unsigned char *p,size_t len){
  if(capacity<4*((len+2)/3)+1)return -1;
  *n=EVP_EncodeBlock(out,p,int(len));return 0;
}
// RFC6455 section 1.3 uses the nonce "the sample nonce".
static size_t offset=0;
static uint32_t esp_random(){
  const char nonce[]="the sample nonce";
  uint32_t word;memcpy(&word,nonce+offset,4);offset=(offset+4)%16;return word;
}
'''
main = r'''
int main(){
  char key[25],accept[29];
  assert(makeKey(key,accept));
  assert(!strcmp(key,"dGhlIHNhbXBsZSBub25jZQ=="));
  assert(!strcmp(accept,"s3pPLMBiTxaQ9kYGzzhZRbK+xOo="));
  hashFailure=true;assert(!makeKey(key,accept));
  printf("Mbed TLS API branch 0x%08X: RFC6455 accept vector and SHA-1 error propagation passed.\n",MBEDTLS_VERSION_NUMBER);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    cpp=Path(tmp)/"compat.cpp"
    cpp.write_text(prefix+helper+main)
    for version in ("0x021C0000","0x03060000"):
        exe=Path(tmp)/("test_"+version)
        subprocess.run(["g++","-std=c++11",f"-DMBEDTLS_VERSION_NUMBER={version}",str(cpp),"-lcrypto","-o",str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
