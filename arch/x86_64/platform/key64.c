#include "console64.h"
char key64_decode(struct key64 *k,unsigned byte)
{
    static const char normal[]="\0\0331234567890-=\b\tqwertyuiop[]\n\0asdfghjkl;'\x60\0\\zxcvbnm,./\0*\0 ";
    static const char shifted[]="\0\033!@#$%^&*()_+\b\tQWERTYUIOP{}\n\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";
    if(byte>255)return 0;
    if(k->pause_bytes){k->pause_bytes--;return 0;}
    if(byte==0xe1){k->pause_bytes=5;return 0;}
    if(byte==0xe0){k->extended=1;return 0;}
    unsigned code=byte&127,up=byte&128;
    if(k->extended){
        k->extended=0;
        if(code==0x1d){if(up)k->ctrl&=~2u;else k->ctrl|=2u;return 0;}
        if(up)return 0;
        if(code==0x4b)return KEY64_LEFT;
        if(code==0x4d)return KEY64_RIGHT;
        if(code==0x47)return KEY64_HOME;
        if(code==0x4f)return KEY64_END;
        if(code==0x53)return KEY64_DELETE;
        if(code==0x48)return KEY64_UP;
        if(code==0x50)return KEY64_DOWN;
        if(code==0x1c)return '\n';
        if(code==0x35)return '/';
        return 0;
    }
    if(code==0x1d){if(up)k->ctrl&=~1u;else k->ctrl|=1u;return 0;}
    if(code==0x2a||code==0x36){unsigned bit=code==0x2a?1:2;if(up)k->shift&=~bit;else k->shift|=bit;return 0;}
    if(code==0x3a){if(!up&&!k->caps_down)k->caps^=1;k->caps_down=!up;return 0;}
    if(code==0x45){if(!up&&!k->num_down)k->num^=1;k->num_down=!up;return 0;}
    if(up)return 0;
    if(k->ctrl){
        switch(code){
        case 0x2e:return 3;
        case 0x20:return 4;
        case 0x1e:return KEY64_HOME;
        case 0x12:return KEY64_END;
        case 0x16:return KEY64_KILL_LINE;
        case 0x25:return KEY64_KILL_END;
        case 0x11:return KEY64_KILL_WORD;
        default:return 0;
        }
    }
    if(code>=0x47&&code<=0x53){
        static const char pad[]="789-456+1230.";
        if(code==0x4a||code==0x4e||(!!k->shift^k->num))return pad[code-0x47];
        return 0;
    }
    if(code>=sizeof normal-1)return 0;
    char c=normal[code];
    if(c>='a'&&c<='z')return (!!k->shift^k->caps)?(char)(c-'a'+'A'):c;
    return k->shift?shifted[code]:c;
}
