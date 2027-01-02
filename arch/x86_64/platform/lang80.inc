/* Included by shell55.c. One foreground shell owns this session state. */
struct binding80 { char key[16], value[96]; };
static struct binding80 vars80[16];

static int same80(const char *a,const char *b)
{
    while(*a && *a==*b){a++;b++;}
    return *a==*b;
}
static int alpha80(char c)
{
    return c=='_' || (c>='A'&&c<='Z') || (c>='a'&&c<='z');
}
static int digit80(char c){return c>='0'&&c<='9';}
static int valid80(const char *name)
{
    if(!alpha80(*name))return 0;
    for(unsigned i=1;name[i];i++)
        if(i>=16||(!alpha80(name[i])&&!digit80(name[i])))return 0;
    return 1;
}
static struct binding80 *lookup80(const char *key)
{
    for(unsigned i=0;i<16;i++)
        if(same80(vars80[i].key,key))return &vars80[i];
    return 0;
}
static int store80(const char *key,const char *value)
{
    if(!valid80(key)||size55(value)>95)return 0;
    struct binding80 *slot=lookup80(key);
    if(!slot)slot=lookup80("");
    if(!slot)return 0;
    unsigned i=0;
    do{slot->key[i]=key[i];}while(key[i++]);
    i=0;
    do{slot->value[i]=value[i];}while(value[i++]);
    return 1;
}
/* Append as data. Never feed expanded bytes back into the operator lexer. */
static int expand80(const char **line,char *buf,unsigned *n,int run)
{
    char key[16];
    unsigned len=0;
    const char *p=*line;
    int braces=*p=='{';
    if(braces)p++;
    if(!alpha80(*p))return 0;
    while(alpha80(*p)||digit80(*p)){
        if(len==15)return 0;
        key[len++]=*p++;
    }
    key[len]=0;
    if(braces&&*p++!='}')return 0;
    *line=p;
    struct binding80 *slot=lookup80(key);
    if(run&&!slot){console64_write("Undefined variable.\n");return 0;}
    const char *v=run?slot->value:"0";
    while(*v){
        if(*n>=127)return 0;
        buf[(*n)++]=*v++;
    }
    return 1;
}
static char *word80(char **p)
{
    char *s=*p;
    while(**p&&**p!=' ')(*p)++;
    if(**p)*(*p)++=0;
    while(**p==' ')(*p)++;
    return s;
}
static int number80(const char *s,int64_t *out)
{
    if(valid80(s)){
        struct binding80 *v=lookup80(s);
        if(!v)return 0;
        s=v->value;
    }
    int neg=*s=='-';
    if(neg)s++;
    if(!*s)return 0;
    int64_t n=0;
    while(*s){
        if(!digit80(*s))return 0;
        n=n*10+(*s++-'0');
        if(n>2147483647LL+neg)return 0;
    }
    *out=neg?-n:n;
    return 1;
}
static char *decimal80(char end[16],int64_t n)
{
    char *p=end+15;
    *p=0;
    int neg=n<0;
    if(neg)n=-n;
    do{*--p='0'+n%10;n/=10;}while(n);
    if(neg)*--p='-';
    return p;
}
static int math80(const char *a,const char *op,const char *b,int64_t *result)
{
    int64_t x,y;
    if(!number80(a,&x)||!number80(b,&y)||!op[0]||op[1])return 0;
    /* Sign-extended 32-bit operands make every intermediate fit in 64 bits. */
    switch(*op){
    case '+':*result=x+y;break;
    case '-':*result=x-y;break;
    case '*':*result=x*y;break;
    case '/':if(!y)return 0;*result=x/y;break;
    case '%':if(!y)return 0;*result=x%y;break;
    default:return 0;
    }
    return *result>=-2147483648LL&&*result<=2147483647;
}
static int compare80(const char *a,const char *op,const char *b)
{
    if(same80(op,"eq"))return same80(a,b);
    if(same80(op,"ne"))return !same80(a,b);
    int64_t x,y;
    if(!number80(a,&x)||!number80(b,&y))return -1;
    if(same80(op,"lt"))return x<y;
    if(same80(op,"le"))return x<=y;
    if(same80(op,"gt"))return x>y;
    if(same80(op,"ge"))return x>=y;
    return -1;
}
static int language80(const char *s)
{
    return is(s,"set")||is(s,"get")||is(s,"unset")||is(s,"env")||
           is(s,"calc")||is(s,"let")||is(s,"test")||is(s,"assert")||
           is(s,"if")||is(s,"repeat");
}
static int simple80(char *line,int run)
{
    if(!language80(line)){
        if(run)shell55_builtin(line);
        return 1;
    }
    char *cmd=word80(&line);
    if(run)shell55_trace(cmd);
    if(same80(cmd,"env")){
        if(*line)return 0;
        if(run)for(unsigned i=0;i<16;i++)if(vars80[i].key[0]){
            console64_write(vars80[i].key);console64_char('=');
            console64_write(vars80[i].value);console64_char('\n');
        }
        return 1;
    }
    char *key=0;
    if(same80(cmd,"set")||same80(cmd,"get")||same80(cmd,"unset")||same80(cmd,"let")){
        key=word80(&line);
        if(!valid80(key))return 0;
        if(same80(cmd,"set"))return *line&&size55(line)<=95&&(!run||store80(key,line));
        if(!same80(cmd,"let")){
            if(*line)return 0;
            if(!run)return 1;
            struct binding80 *v=lookup80(key);
            if(!v){console64_write("Undefined variable.\n");return 0;}
            if(same80(cmd,"unset")){v->key[0]=0;v->value[0]=0;}
            else{console64_write(v->value);console64_char('\n');}
            return 1;
        }
    }
    char *a=word80(&line);
    char *op=word80(&line);
    char *b=word80(&line);
    if(!*a||!*op||!*b||*line)return 0;
    if(same80(cmd,"test")||same80(cmd,"assert")){
        int truth=compare80(run?a:"0",op,run?b:"0");
        if(truth<0)return 0;
        if(!run)return 1;
        if(same80(cmd,"test")){shell90_result(!truth);console64_write(truth?"true\n":"false\n");}
        else if(!truth){console64_write("Assertion failed.\n");return 0;}
        return 1;
    }
    int64_t value;
    if(!math80(run?a:"0",op,run?b:"1",&value)){
        if(run)console64_write("Arithmetic error.\n");
        return 0;
    }
    if(!run)return 1;
    char digits[16];
    char *str=decimal80(digits,value);
    if(key&&!store80(key,str))return 0;
    console64_write(str);console64_char('\n');
    return 1;
}
/* Control bodies are single commands. Never recursively invoke the shell. */
static int execute80(char *line,int run)
{
    if(!is(line,"if")&&!is(line,"repeat"))return simple80(line,run);
    char *cmd=word80(&line);
    if(run)shell55_trace(cmd);
    char *a=word80(&line);
    if(!*a)return 0;
    int64_t times=1;
    if(same80(cmd,"if")){
        char *op=word80(&line);
        char *b=word80(&line);
        if(!*op||!*b)return 0;
        times=compare80(run?a:"0",op,run?b:"0");
        if(times<0)return 0;
    }else if(run&&(!number80(a,&times)||times<0||times>32))return 0;
    if(!*line||is(line,"if")||is(line,"repeat")||!allowed(line))return 0;
    if(!run)return simple80(line,0);
    for(int64_t i=0;i<times;i++){
        char body[128];
        for(unsigned j=0;;j++){body[j]=line[j];if(!line[j])break;}
        if(!simple80(body,1))return 0;
    }
    return 1;
}
