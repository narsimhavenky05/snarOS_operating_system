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
static int save90(const char *path,const char *text,unsigned n,int append)
{
    if(!vfs64_writable())return 0;
    int ok=0;
    struct vfs64_node old;
    if(append&&vfs64_lookup(path,&old)){
        if(old.directory||old.size>VFS64_FILE_LIMIT-n)return 0;
        char *both=kmalloc(old.size+n);
        if(!both)return 0;
        if(vfs64_read(&old,both,old.size)){
            for(unsigned i=0;i<n;i++)both[old.size+i]=text[i];
            ok=vfs64_write(path,both,old.size+n);
        }
        kfree(both);
    }else if(append)ok=vfs64_create(path,text,n);
    else ok=vfs64_write(path,text,n);
    return ok;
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
    ok=save90(path,text,n,append);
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
#include "flow90.inc"
/* Parse twice so a malformed tail never executes an earlier command. */
static int parse(const char *line,int in_script,int run)
{
    unsigned count=0;
    char gate=0;
    while(*line){
        char buf[128],*dest=0;
        char *parts[4]={buf},*input=0;
        unsigned total=1,n=0,quote=0,append=0,background=0;
        int active=run&&(!gate||(gate=='&'?!status90:status90));
        gate=0;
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
            if(c=='$'&&*line=='?'&&quote!='\''){
                char digits[16];line++;
                const char *v=decimal80(digits,status90);
                while(*v){if(n==127)return 0;buf[n++]=*v++;}
                continue;
            }
            if(c=='$'&&quote!='\''&&(alpha80(*line)||*line=='{')){
                unsigned k=0;
                while(k<n&&buf[k]==' ')k++;
                while(k<n&&buf[k]!=' '&&buf[k])k++;
                if(k==n||!expand80(&line,buf,&n,active))return 0;
                continue;
            }
            if(!quote&&c==';'){if(!*line)return 0;break;}
            if(!quote&&(c=='|'||c=='&')&&*line==c){
                if(!*++line)return 0;
                gate=c;break;
            }
            if(!quote&&c=='&'){
                while(*line==' ')line++;
                if(*line||in_script||total!=1||dest||input)return 0;
                background=1;break;
            }
            if(!quote&&c=='|'){
                if(dest||total>=4||n>=127)return 0;
                buf[n++]=0;parts[total++]=buf+n;continue;
            }
            if(!quote&&c=='<'){
                if(dest||input||total!=1||n>=127)return 0;
                buf[n++]=0;input=buf+n;continue;
            }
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
        for(unsigned i=0;i<total;i++){
            parts[i]=trim(parts[i]);
            if(!*parts[i])return 0;
        }
        char *cmd=parts[0];
        if(quote)return 0;
        if(dest)dest=trim(dest);
        if(input)input=trim(input);
        int rc=0,strict=0;
        if(total>1||input){
            if(is(cmd,"run")){
                if(in_script||input||dest||total<2)return 0;
                const char *names[4];
                for(unsigned i=0;i<total;i++){
                    if(!is(parts[i],"run")||!*args55(parts[i]))return 0;
                    names[i]=args55(parts[i]);
                }
                if(active){shell55_trace("run");rc=shell100_launch(names,total);}
            }else rc=pipe90(parts,total,input,dest,append,active);
        }else if(in_script&&!allowed(cmd)&&!same80(cmd,"status"))return 0;
        else if(dest){
            char path[VFS64_PATH_LIMIT+1];
            if(!(is(cmd,"echo")||is(cmd,"pwd")||is(cmd,"cat"))||
               (is(cmd,"pwd")&&*args55(cmd))||
               (is(cmd,"cat")&&!*args55(cmd))||
               !path55(dest,path)||!path[1])return 0;
            if(active&&!redirect(cmd,dest,append)){
                console64_write("Redirection failed.\n");rc=1;strict=1;
            }
        }else if(background||jobcmd90(cmd)){
            rc=job90(cmd,background,active);
            if(active&&rc==1)console64_write("Job failed.\n");
        }else if(same80(cmd,"status")){
            if(active){shell55_trace("status");console64_number(status90);console64_char('\n');}
        }else if(is(cmd,"source")){
            char *arg=trim(cmd+6);
            if(!*arg)return 0;
            if(active){
                shell55_trace("source");
                if(!script(arg)){rc=1;strict=1;}
            }
        }else{
            if(active)status90=0;
            if(!execute80(cmd,active)){
                if(!active)return 0;
                rc=1;strict=1;
            }else if(active)rc=status90;
        }
        if(!active&&rc)return 0;
        if(active){
            status90=rc;
            if(strict&&!gate)return 0;
        }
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
    if(!parse(s,0,0)||!parse(s,0,1)){
        status90=2;console64_write("Check shell syntax, script or command limits.\n");
    }
}

const char *shell110_var(const char *key)
{
    struct binding80 *v=valid80(key)?lookup80(key):0;
    return v?v->value:0;
}

void reset120(void)
{
    for(unsigned i=0;i<16;i++)vars80[i]=(struct binding80){0};
    for(unsigned i=0;i<TASK64_MAX;i++)for(unsigned j=0;j<128;j++)job_name90[i][j]=0;
    status90=0;
}
