#include "shell55.h"
#include "console64.h"
#include "storage64.h"

static void move(struct edit55 *e,unsigned pos)
{
    console64_move((int)pos-(int)e->pos);
    e->pos=pos;
}
void edit55_end(struct edit55 *e){move(e,e->len);}
void edit55_replace(struct edit55 *e,const char *text)
{
    edit55_end(e);
    while(e->len){console64_char('\b');e->len--;}
    while(e->len<127&&text[e->len]){
        e->text[e->len]=text[e->len];
        console64_char(text[e->len++]);
    }
    e->text[e->len]=0;
    e->pos=e->len;
}
struct match {const char *prefix;char result[128];unsigned count,len;};
static char lower(char c){return c>='A'&&c<='Z'?c+32:c;}
static void consider(struct match *m,const char *s,unsigned n,int dir)
{
    unsigned i=0;
    while(m->prefix[i]){
        if(i>=n||lower(s[i])!=lower(m->prefix[i]))return;
        i++;
    }
    if(!m->count++){
        for(i=0;i<n;i++)m->result[i]=s[i];
        if(dir)m->result[i++]='/';
        m->len=i;
    }else{
        i=0;
        while(i<n&&i<m->len&&lower(s[i])==lower(m->result[i]))i++;
        m->len=i;
    }
    m->result[m->len]=0;
}
static __attribute__((used)) int candidate(void *ctx,const struct vfs64_node *node)
{
    unsigned n=0;
    while(node->name[n])n++;
    consider(ctx,node->name,n,node->directory);
    return 1;
}
static void complete(struct edit55 *e)
{
    if(e->pos!=e->len)return;
    char *start=e->text;
    for(char *p=start;*p;p++)if(*p==';')start=p+1;
    while(*start==' ')start++;
    char *word=start;
    for(char *p=start;*p;p++)if(*p==' '||*p=='>')word=p+1;
    struct match m={.prefix=word};
    if(word==start){
        const char *p="help mem time ps echo clear version run disk ls cat wc crc32 stat cd pwd mkdir rmdir touch write append rm cp mv history tree exit shutdown reboot source head tail grep cmp hexdump strings find set get unset env calc let test if repeat assert upper lower status jobs start stop bg fg wait kill";
        while(*p){
            unsigned n=0;
            while(p[n]&&p[n]!=' ')n++;
            consider(&m,p,n,0);
            p+=n;if(*p)p++;
        }
    }else{
        char dir[128],path[VFS64_PATH_LIMIT+1];
        for(char *p=word;*p;p++)if(*p=='/')m.prefix=p+1;
        unsigned n=(unsigned)(m.prefix-word);
        for(unsigned i=0;i<n;i++)dir[i]=word[i];
        dir[n]=0;
        vfs64_visit_fn visit;
        __asm__ volatile("leaq candidate(%%rip),%0":"=r"(visit));
        if(!vfs64_resolve(storage64_cwd(),dir,path)||!vfs64_list(path,visit,&m))return;
    }
    unsigned off=(unsigned)(m.prefix-e->text);
    if(!m.count||off+m.len>127)return;
    char next[128];
    for(unsigned i=0;i<off;i++)next[i]=e->text[i];
    for(unsigned i=0;i<=m.len;i++)next[off+i]=m.result[i];
    edit55_replace(e,next);
}
void edit55_key(struct edit55 *e,int c)
{
    if(c==KEY64_KILL_LINE){edit55_replace(e,"");return;}
    if(c==KEY64_KILL_END){
        unsigned old=e->len;
        e->text[e->pos]=0;
        e->len=e->pos;
        for(unsigned i=e->pos;i<old;i++)console64_char(' ');
        console64_move((int)e->pos-(int)old);
        return;
    }
    if(c==KEY64_KILL_WORD){
        unsigned start=e->pos;
        while(start&&e->text[start-1]==' ')start--;
        while(start&&e->text[start-1]!=' ')start--;
        while(e->pos>start)edit55_key(e,'\b');
        return;
    }
    if(c=='\t'){complete(e);return;}
    if(c==KEY64_HOME){move(e,0);return;}
    if(c==KEY64_END){edit55_end(e);return;}
    if(c==KEY64_LEFT){if(e->pos)move(e,e->pos-1);return;}
    if(c==KEY64_RIGHT){if(e->pos<e->len)move(e,e->pos+1);return;}
    if(c=='\b'||c==KEY64_DELETE){
        if(c=='\b'){
            if(!e->pos)return;
            if(e->pos==e->len){
                console64_char('\b');e->text[--e->len]=0;e->pos--;return;
            }
            move(e,e->pos-1);
        }
        if(e->pos==e->len)return;
        for(unsigned i=e->pos;i<e->len;i++)e->text[i]=e->text[i+1];
        e->len--;
        console64_write(e->text+e->pos);console64_char(' ');
        console64_move((int)e->pos-(int)e->len-1);
    }else if(c>=32&&c<=126&&e->len<127){
        for(unsigned i=e->len+1;i>e->pos;i--)e->text[i]=e->text[i-1];
        e->text[e->pos]=(char)c;e->len++;
        console64_write(e->text+e->pos);
        e->pos++;
        console64_move((int)e->pos-(int)e->len);
    }
}
