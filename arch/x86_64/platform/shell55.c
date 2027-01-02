#include "shell55.h"
#include "console64.h"
#include "heap64.h"
#include "storage64.h"

static unsigned size55(const char *s){unsigned n=0;while(s[n])n++;return n;}
static int is(const char *s,const char *word)
{
    while(*word&&*word==*s){word++;s++;}
    return !*word&&(!*s||*s==' ');
}
static char *trim(char *s)
{
    while(*s==' ')s++;
    unsigned n=size55(s);
    while(n&&s[n-1]==' ')s[--n]=0;
    return s;
}
static const char *args55(const char *cmd)
{
    while(*cmd&&*cmd!=' ')cmd++;
    while(*cmd==' ')cmd++;
    return cmd;
}
static int path55(const char *arg,char *path)
{
    return *arg&&vfs64_resolve(storage64_cwd(),arg,path);
}
static int read55(const char *arg,char *out,unsigned *len)
{
    char path[VFS64_PATH_LIMIT+1];
    struct vfs64_node node;
    if(!path55(arg,path)||!vfs64_lookup(path,&node)||node.directory||node.size>4096||
       !vfs64_read(&node,out,node.size))return 0;
    *len=node.size;
    out[*len]=0;
    return 1;
}
static int redirect(const char *cmd,const char *dest,int append)
{
    char path[VFS64_PATH_LIMIT+1];
    if(!path55(dest,path)||!path[1]||!vfs64_writable())return 0;
    char *text=kmalloc(4098);
    if(!text)return 0;
    unsigned n=0;
    int ok=0;
    if(is(cmd,"cat")){
        const char *src=args55(cmd);
        if(!read55(src,text,&n))goto done;
        for(unsigned i=0;i<n;i++)
            if(text[i]!='\n'&&(text[i]<32||text[i]>126))text[i]='?';
        if(n&&text[n-1]!='\n')text[n++]='\n';
    }else{
        const char *src=is(cmd,"pwd")?storage64_cwd():args55(cmd);
        while(*src==' ')src++;
        while(*src)text[n++]=*src++;
        text[n++]='\n';
    }
    struct vfs64_node old;
    if(append&&vfs64_lookup(path,&old)){
        if(old.directory||old.size>VFS64_FILE_LIMIT-n)goto done;
        char *both=kmalloc(old.size+n);
        if(!both)goto done;
        if(vfs64_read(&old,both,old.size)){
            for(unsigned i=0;i<n;i++)both[old.size+i]=text[i];
            ok=vfs64_write(path,both,old.size+n);
        }
        kfree(both);
    }else if(append)ok=vfs64_create(path,text,n);
    else ok=vfs64_write(path,text,n);
done:
    kfree(text);
    return ok;
}
static int script(const char *arg);
static int allowed(const char *s);
#include "lang80.inc"
static int allowed(const char *s)
{
    if(language80(s))return 1;
    return is(s,"head")||is(s,"tail")||is(s,"grep")||is(s,"cmp")||
           is(s,"hexdump")||is(s,"strings")||is(s,"find")||is(s,"crc32")||is(s,"wc")||is(s,"echo")||is(s,"pwd")||is(s,"cat")||is(s,"ls")||is(s,"stat")||
           is(s,"tree")||is(s,"time")||is(s,"version")||is(s,"help")||is(s,"mem")||is(s,"ps");
}
/* Parse twice so a malformed tail never executes an earlier command. */
static int parse(const char *line,int in_script,int run)
{
    unsigned count=0;
    while(*line){
        char buf[128],*dest=0;
        unsigned n=0,quote=0,append=0;
        if(++count>8)return 0;
        while(*line){
            char c=*line++;
            if(c=='\\'&&quote!='\''){
                if(!*line||n>=127)return 0;
                buf[n++]=*line++;
                continue;
            }
            if(c=='\''||c=='"'){
                if(!quote){quote=(unsigned)c;continue;}
                if(quote==(unsigned)c){quote=0;continue;}
            }
            if(c=='$'&&quote!='\''&&(alpha80(*line)||*line=='{')){
                unsigned k=0;
                while(k<n&&buf[k]==' ')k++;
                while(k<n&&buf[k]!=' '&&buf[k])k++;
                if(k==n||!expand80(&line,buf,&n,run))return 0;
                continue;
            }
            if(!quote&&c==';'){if(!*line)return 0;break;}
            if(!quote&&(c=='|'||c=='&'||c=='<'))return 0;
            if(!quote&&c=='>'){
                if(dest||n>=127)return 0;
                append=(*line=='>');
                line+=append;
                buf[n++]=0;dest=buf+n;continue;
            }
            if(n>=127)return 0;
            buf[n++]=c;
        }
        buf[n]=0;
        char *cmd=trim(buf);
        if(quote||!*cmd||(in_script&&!allowed(cmd)))return 0;
        if(dest){
            dest=trim(dest);
            char path[VFS64_PATH_LIMIT+1];
            if(!(is(cmd,"echo")||is(cmd,"pwd")||is(cmd,"cat"))||
               (is(cmd,"pwd")&&*args55(cmd))||
               (is(cmd,"cat")&&!*args55(cmd))||
               !path55(dest,path)||!path[1])return 0;
            if(run&&!redirect(cmd,dest,append)){
                console64_write("Redirection failed.\n");return 0;
            }
        }else if(is(cmd,"source")){
            if(run)shell55_trace("source");
            char *arg=trim(cmd+6);
            if(!*arg||(run&&!script(arg)))return 0;
        }else if(!execute80(cmd,run))return 0;
    }
    return 1;
}
static int script(const char *arg)
{
    char *file=kmalloc(4097);
    unsigned len=0;
    int ok=0;
    unsigned rowno=0;
    if(!file||!read55(arg,file,&len)){
        console64_write("Cannot load script.\n");goto done;
    }
    rowno=1;
    for(unsigned i=0;i<len;i++){
        if(file[i]=='\n')rowno++;
        if(file[i]=='\r'&&file[i+1]=='\n')file[i]=' ';
        if(file[i]=='\t')file[i]=' ';
        if(file[i]!='\n'&&(file[i]<32||file[i]>126))goto done;
    }
    for(unsigned pass=0;pass<2;pass++){
        unsigned lines=0;
        for(unsigned i=0;i<len;){
            unsigned start=i;
            while(i<len&&file[i]!='\n')i++;
            rowno=++lines;
            if(i-start>127||lines>64)goto done;
            char row[128];
            for(unsigned j=start;j<i;j++)row[j-start]=file[j];
            row[i-start]=0;i++;
            char *s=trim(row);
            if(*s&&*s!='#'&&!parse(s,1,pass))goto done;
        }
    }
    ok=1;
done:
    if(!ok&&rowno){
        console64_write("Script error at line ");console64_number(rowno);console64_char('\n');
    }
    if(file)kfree(file);
    return ok;
}
void shell55_line(char *line)
{
    if(size55(line)>127){console64_write("Command exceeds 127 characters.\n");return;}
    char *s=trim(line);
    if(!parse(s,0,0)||!parse(s,0,1))console64_write("Check shell syntax, script or command limits.\n");
}
