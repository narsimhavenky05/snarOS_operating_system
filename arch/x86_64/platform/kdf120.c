/* PBKDF2-HMAC-SHA256, one 32-byte block. Inputs restricted to passwords
   of at most 63 bytes and 16-byte salts. Compare with Python hashlib in tests. */
#include "account120.h"
typedef uint32_t word;
typedef uint8_t byte;
void wipe120(void *p,unsigned n)
{
    volatile byte *d=p;
    while(n--)*d++=0;
}
static word rotate(word x,unsigned n){return (x>>n)|(x<<(32-n));}
static void block(word state[8],const byte *p)
{
    static const word k[64]={
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,
        0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
        0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0xfc19dc6,0x240ca1cc,
        0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,
        0xc6e00bf3,0xd5a79147,0x6ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
        0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,
        0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,
        0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
        0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2,
    };
    word w[64];
    for(unsigned i=0;i<16;i++,p+=4)w[i]=(word)p[0]<<24|(word)p[1]<<16|(word)p[2]<<8|p[3];
    for(unsigned i=16;i<64;i++){
        word x=w[i-15],y=w[i-2];
        w[i]=w[i-16]+(rotate(x,7)^rotate(x,18)^(x>>3))+w[i-7]+(rotate(y,17)^rotate(y,19)^(y>>10));
    }
    word a=state[0],b=state[1],c=state[2],d=state[3],e=state[4],f=state[5],g=state[6],h=state[7];
    for(unsigned i=0;i<64;i++){
        word t=h+(rotate(e,6)^rotate(e,11)^rotate(e,25))+((e&f)^(~e&g))+k[i]+w[i];
        word u=(rotate(a,2)^rotate(a,13)^rotate(a,22))+((a&b)^(a&c)^(b&c));
        h=g;g=f;f=e;e=d+t;d=c;c=b;b=a;a=t+u;
    }
    state[0]+=a;state[1]+=b;state[2]+=c;state[3]+=d;
    state[4]+=e;state[5]+=f;state[6]+=g;state[7]+=h;
    wipe120(w,sizeof w);
}
static void finish(const word *base,const byte *message,unsigned n,byte *out)
{
    byte buf[64]={0};
    word s[8];
    for(unsigned i=0;i<8;i++)s[i]=base[i];
    for(unsigned i=0;i<n;i++)buf[i]=message[i];
    buf[n]=128;buf[62]=(64+n)>>5;buf[63]=(64+n)<<3;
    block(s,buf);
    for(unsigned i=0;i<32;i++)out[i]=s[i/4]>>(24-8*(i%4));
    wipe120(buf,64);wipe120(s,sizeof s);
}
void derive120(const char *password,const byte *salt,word rounds,byte *out)
{
    static const word initial[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                                  0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    byte pad[64]={0},u[32]={0};
    word base[2][8];
    for(unsigned i=0;i<63&&password[i];i++)pad[i]=password[i];
    for(unsigned j=0;j<2;j++){
        for(unsigned i=0;i<64;i++)pad[i]^=j?0x36^0x5c:0x36;
        for(unsigned i=0;i<8;i++)base[j][i]=initial[i];
        block(base[j],pad);
    }
    for(unsigned i=0;i<16;i++)u[i]=salt[i];
    u[19]=1;
    for(unsigned i=0;i<32;i++)out[i]=0;
    for(word i=0;i<rounds;i++){
        finish(base[0],u,i?32:20,u);
        finish(base[1],u,32,u);
        for(unsigned j=0;j<32;j++)out[j]^=u[j];
    }
    wipe120(u,sizeof u);wipe120(pad,sizeof pad);wipe120(base,sizeof base);
}
