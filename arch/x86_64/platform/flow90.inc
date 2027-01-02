#include "jobs90.inc"
static int status90;
void shell90_result(int value){status90=value;}
static int filter90(const char *s)
{
    return same80(s,"upper")||same80(s,"lower")||same80(s,"wc")||
           same80(s,"cat")||(is(s,"grep")&&*args55(s));
}
static int contains90(const char *text,unsigned len,const char *word)
{
    unsigned n=size55(word);
    for(unsigned i=0;i+n<=len;i++){
        unsigned j=0;
        while(j<n&&text[i+j]==word[j])j++;
        if(j==n)return 1;
    }
    return 0;
}
static void number90(char *p,unsigned *n,unsigned v)
{
    char digits[16];
    const char *s=decimal80(digits,v);
    while(*s)p[(*n)++]=*s++;
}
static int apply90(const char *cmd,char *p,unsigned *length)
{
    unsigned n=*length;
    if(same80(cmd,"wc")){
        unsigned lines=0,words=0,inside=0;
        for(unsigned i=0;i<n;i++){
            if(p[i]=='\n')lines++;
            unsigned text=p[i]>32;
            if(text&&!inside)words++;
            inside=text;
        }
        unsigned j=0;
        number90(p,&j,lines);p[j++]=' ';
        number90(p,&j,words);p[j++]=' ';
        number90(p,&j,n);p[j++]='\n';*length=j;
    }else if(is(cmd,"grep")){
        unsigned w=0;
        for(unsigned i=0;i<n;){
            unsigned start=i;
            while(i<n&&p[i]!='\n')i++;
            int match=contains90(p+start,i-start,args55(cmd));
            if(i<n)i++;
            if(match)while(start<i)p[w++]=p[start++];
        }
        *length=w;
        if(!w)return 1;
    }else if(!same80(cmd,"cat")){
        int upper=same80(cmd,"upper");
        for(unsigned i=0;i<n;i++){
            if(upper&&p[i]>='a'&&p[i]<='z')p[i]-=32;
            if(!upper&&p[i]>='A'&&p[i]<='Z')p[i]+=32;
        }
    }
    return 0;
}
static int pipe90(char **stages,unsigned total,char *input,char *dest,int append,int run)
{
    char *first=stages[0];
    const char *src=0,*literal=0;
    unsigned begin=1;
    if(input){
        if(!*input)return 2;
        src=input;begin=0;
    }else if(is(first,"echo"))literal=args55(first);
    else if(same80(first,"pwd"))literal=storage64_cwd();
    else if(is(first,"cat")&&*args55(first))src=args55(first);
    else return 2;
    for(unsigned i=begin;i<total;i++)if(!filter90(stages[i]))return 2;
    char path[VFS64_PATH_LIMIT+1];
    if(dest&&(!path55(dest,path)||!path[1]))return 2;
    if(!run)return 0;
    char trace[128];unsigned t=0;
    while(first[t]&&first[t]!=' '){trace[t]=first[t];t++;}
    trace[t]=0;shell55_trace(trace);
    char *p=kmalloc(4098);
    if(!p)return 1;
    unsigned n=0;
    int result=1;
    if(src){
        if(!read55(src,p,&n)){console64_write("Cannot read input.\n");goto out;}
        for(unsigned i=0;i<n;i++)if(p[i]!='\n'&&p[i]!='\t'&&(p[i]<32||p[i]>126))p[i]='?';
    }else{
        while(*literal)p[n++]=*literal++;
        p[n++]='\n';
    }
    for(unsigned i=begin;i<total;i++)if(apply90(stages[i],p,&n))goto out;
    if(dest){
        if(!save90(path,p,n,append)){console64_write("Redirection failed.\n");goto out;}
    }else{
        for(unsigned i=0;i<n;i++)console64_char(p[i]);
        if(n&&p[n-1]!='\n')console64_char('\n');
    }
    result=0;
out:
    kfree(p);return result;
}
