/* Phase 63-69. Synchronous reads with one cache per open file. */
#include "stream64.h"
#include "console64.h"
#include "shell55.h"

static void report90(const char *message)
{
    shell90_result(1);
    console64_write(message);
}
static int open_file(struct stream64 *s,const char *name)
{
    char path[VFS64_PATH_LIMIT+1];
    return name && *name && vfs64_resolve(storage64_cwd(),name,path)
        && stream64_open(s,path);
}

/* Return -1 on error, 0 at EOF and 1 for a byte (including NUL). */
static int next_byte(struct stream64 *s,uint8_t *c)
{
    size_t got;
    return stream64_read(s,c,1,&got)?(int)got:-1;
}
static void show(uint8_t c)
{
    console64_char(c=='\n'||(c>=32&&c<=126)?(char)c:'?');
}
static void failed(void){report90("Read failed.\n");}

int storage64_measure(const char *path,struct storage64_counts *out)
{
    struct stream64 s;
    if(!out||!open_file(&s,path))return 0;
    struct storage64_counts total={0};
    int word=0,status;
    uint8_t c;
    while((status=next_byte(&s,&c))>0){
        total.bytes++;
        if(c=='\n')total.lines++;
        if(c==' '||(c>=9&&c<=13))word=0;
        else if(!word){word=1;total.words++;}
    }
    stream64_close(&s);
    if(status<0)return 0;
    *out=total;
    return 1;
}

int storage64_crc32(const char *path,uint32_t *out)
{
    struct stream64 s;
    if(!out||!open_file(&s,path))return 0;
    uint32_t crc=~0u;
    uint8_t c;
    int status;
    while((status=next_byte(&s,&c))>0){
        crc^=c;
        for(unsigned bit=0;bit<8;bit++)crc=(crc>>1)^((crc&1)?0xedb88320u:0u);
    }
    stream64_close(&s);
    if(status<0)return 0;
    *out=~crc;
    return 1;
}

/* Print at most limit logical lines. A final newline never adds an empty line. */
static int display(struct stream64 *s,unsigned limit)
{
    int status=0;
    uint8_t c=0;
    while(limit&&(status=next_byte(s,&c))>0){
        show(c);
        if(c=='\n')limit--;
    }
    if(s->position&&c!='\n')console64_char('\n');
    return status>=0;
}
void storage64_cat(const char *path)
{
    struct stream64 s;
    if(!open_file(&s,path)){report90("Path not found.\n");return;}
    if(!display(&s,VFS64_FILE_LIMIT))failed();
    stream64_close(&s);
}
static const char *split(const char *arg,char first[128])
{
    unsigned i=0;
    while(*arg&&*arg!=' '){
        if(i==127)return 0;
        first[i++]=*arg++;
    }
    first[i]=0;
    while(*arg==' ')arg++;
    return i&&*arg?arg:0;
}
void storage64_lines(const char *arg,int tail)
{
    char number[128];
    const char *path=split(arg,number);
    unsigned limit=10;
    if(!path)path=arg;
    else{
        limit=0;
        for(unsigned i=0;number[i];i++){
            if(number[i]<'0'||number[i]>'9'||(limit=limit*10+number[i]-'0')>65536){
                report90("Use [0-65536] path.\n");return;
            }
        }
    }
    struct stream64 s;
    if(!open_file(&s,path)){report90("Path not found.\n");return;}
    if(tail&&limit){
        /* Walk backwards using the aligned cache. Skip the terminal delimiter. */
        size_t end=s.node.size,start=0;
        unsigned lines=0;
        for(size_t pos=end;pos>0;pos--){
            uint8_t c;
            if(!stream64_seek(&s,pos-1)||next_byte(&s,&c)!=1)goto error;
            if(c=='\n'&&pos!=end&&++lines==limit){start=pos;break;}
        }
        if(!stream64_seek(&s,start))goto error;
    }
    if(!display(&s,limit))goto error;
    stream64_close(&s);return;
error:
    stream64_close(&s);failed();
}

/* Match one literal token. Replay each hit once, even for very long lines. */
void storage64_grep(const char *arg)
{
    char needle[128];
    const char *path=split(arg,needle);
    if(!path){report90("Use grep word path.\n");return;}
    struct stream64 s;
    if(!open_file(&s,path)){report90("Path not found.\n");return;}
    int matched=0;
    unsigned prefix[128]={0};
    for(unsigned i=1,j=0;needle[i];i++){
        while(j&&needle[i]!=needle[j])j=prefix[j-1];
        if(needle[i]==needle[j])j++;
        prefix[i]=j;
    }
    unsigned j=0;
    size_t start=0;
    uint8_t c;
    int status;
    while((status=next_byte(&s,&c))>0){
        if(c=='\n'){start=s.position;j=0;continue;}
        while(j&&c!=(uint8_t)needle[j])j=prefix[j-1];
        if(c==(uint8_t)needle[j])j++;
        if(!needle[j]){
            matched=1;
            if(!stream64_seek(&s,start)||!display(&s,1)){status=-1;break;}
            start=s.position;j=0;
        }
    }
    if(status<0)failed();
    else if(!matched)shell90_result(1);
    stream64_close(&s);
}
void storage64_cmp(const char *arg)
{
    char left[128];
    const char *right=split(arg,left);
    struct stream64 a,b;
    if(!right||!open_file(&a,left)){report90("Check both file paths.\n");return;}
    if(!open_file(&b,right)){stream64_close(&a);report90("Check both file paths.\n");return;}
    for(unsigned offset=0;;offset++){
        uint8_t x,y;
        int ax=next_byte(&a,&x),by=next_byte(&b,&y);
        if(ax<0||by<0){failed();break;}
        if(!ax&&!by){console64_write("Identical.\n");break;}
        if(ax!=by||x!=y){
            report90("Different at offset ");console64_number(offset);console64_char('\n');break;
        }
    }
    stream64_close(&a);stream64_close(&b);
}
static void hex(unsigned value,unsigned digits)
{
    while(digits)console64_char("0123456789abcdef"[(value>>(4*--digits))&15]);
}
void storage64_hex(const char *arg)
{
    struct stream64 s;
    if(!open_file(&s,arg)){report90("Path not found.\n");return;}
    uint8_t row[16];
    size_t n;
    while(!stream64_eof(&s)){
        unsigned offset=(unsigned)s.position;
        if(!stream64_read(&s,row,sizeof row,&n)){failed();break;}
        hex(offset,8);
        for(unsigned i=0;i<16;i++){
            console64_char(' ');
            if(i<n)hex(row[i],2);else console64_write("  ");
        }
        console64_write("  ");
        for(unsigned i=0;i<n;i++)console64_char(row[i]>=32&&row[i]<=126?row[i]:'.');
        console64_char('\n');
    }
    stream64_close(&s);
}
void storage64_strings(const char *arg)
{
    struct stream64 s;
    if(!open_file(&s,arg)){report90("Path not found.\n");return;}
    uint8_t c,first[4];
    unsigned len=0;
    int status;
    while((status=next_byte(&s,&c))>0){
        if(c<32||c>126){
            if(len>=4)console64_char('\n');
            len=0;continue;
        }
        if(len<4)first[len]=c;
        len++;
        if(len==4)for(unsigned i=0;i<4;i++)console64_char(first[i]);
        if(len>4)console64_char(c);
    }
    if(len>=4)console64_char('\n');
    if(status<0)failed();
    stream64_close(&s);
}
