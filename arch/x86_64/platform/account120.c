#include "account120.h"
#include "storage64.h"
#include "console64.h"
#include "task64.h"
#include "shell55.h"
#define ROUNDS120 600000u
#define MAX120 8
struct account {char name[9];uint8_t salt[16],digest[32];unsigned gid;};
struct rule130 {char path[121];unsigned owner,gid,mode;};
struct store {
    unsigned magic,count,rounds,revision;struct account a[MAX120];
    unsigned disabled,members[8];char homes[8][9],groups[8][9];
    struct rule130 rules[16];
};
_Static_assert(offsetof(struct store,disabled)==528,"legacy account layout");
static struct store db;
static int selected=-1;
static char home[16];
static unsigned failures;
extern int load120(void *,unsigned);
extern int save120(const void *,unsigned,int);
static int same(const char *s,const char *t)
{
    while(*s&&*s==*t){s++;t++;}
    return *s==*t;
}
static unsigned length(const char *s){unsigned n=0;while(s[n])n++;return n;}
static int under(const char *s,const char *prefix)
{
    while(*prefix)if(*s++!=*prefix++)return 0;
    return !*s||*s=='/';
}
static unsigned uid(unsigned i){return i?999+i:0;}
static int find(const char *s)
{
    for(unsigned i=0;i<db.count;i++)if(same(db.a[i].name,s))return (int)i;
    return -1;
}
static int valid(const char *s)
{
    if(!s[0]||s[0]<'a'||s[0]>'z')return 0;
    for(unsigned i=0;s[i];i++)if(i>=8||!((s[i]>='a'&&s[i]<='z')||(s[i]>='0'&&s[i]<='9')))return 0;
    return 1;
}
#include "policy130.inc"
static void pathfor(unsigned i,char out[16])
{
    const char *s=db.homes[i];
    unsigned j=0;
    for(;j<6;j++)out[j]="/HOME/"[j];
    while(*s){out[j++]=*s>='a'?*s-32:*s;s++;}
    out[j]=0;
}
struct credential120 active120(void)
{
    if(selected<0)return (struct credential120){~0u,~0u};
    return (struct credential120){uid(selected),db.a[selected].gid};
}
int ended120(void){return selected<0;}
const char *name120(void){return selected<0?"":db.a[selected].name;}
const char *home120(void){return home;}
/* Policy applies to absolute canonical names. Files inherit their parent tree.
   The kernel boot probes use task zero while no interactive session exists. */
int allow120(const char *p,int write)
{
    char path[VFS64_PATH_LIMIT+1];
    if(!p||*p!='/'||!vfs64_resolve("/",p,path)||under(path,"/AUTH.DAT"))return 0;
    if(selected<0)return !task64_current()&&!write;
    struct credential120 c=caller120();
    if(c.uid!=uid(selected)||c.gid!=db.a[selected].gid)return 0;
    if(!c.uid)return 1;
    if(under(path,home))return !write||!same(path,home);
    if(under(path,"/SHARED"))return allowed130(path,write);
    return !write&&(same(path,"/README.TXT")||under(path,"/DOCS")||under(path,"/BIN"));
}
static int readline120(const char *prompt,char *s,unsigned cap,int secret)
{
    unsigned n=0,over=0;
    console64_write(prompt);
    for(;;){
        int c=keyboard64_get();
        if(c<0){task64_sleep(1);continue;}
        if(c==3||c==4){over=1;break;}
        if(c=='\n')break;
        if(c=='\b'&&n){n--;if(!secret)console64_char('\b');}
        if(c>=32&&c<=126){
            if(n+1>=cap){over=1;continue;}
            s[n++]=c;if(!secret)console64_char((char)c);
        }
    }
    s[n]=0;console64_char('\n');return !over&&n;
}
static int verify(int index)
{
    char pass[64]={0};uint8_t digest[32];
    int ok=readline120("Password: ",pass,sizeof pass,1);
    const struct account *a=&db.a[index<0?0:index];
    derive120(pass,a->salt,ROUNDS120,digest);
    unsigned diff=0;
    for(unsigned i=0;i<32;i++)diff|=digest[i]^a->digest[i];
    wipe120(pass,sizeof pass);wipe120(digest,32);
    if(!ok||index<0||diff){
        if(failures<5)failures++;
        console64_write("Authentication failed.\n");task64_sleep(20u<<failures);return 0;
    }
    failures=0;return 1;
}
static int change(unsigned i)
{
    char pass[64]={0},again[64]={0};
    int ok=readline120("New password: ",pass,64,1)&&length(pass)>=12&&
        readline120("Confirm password: ",again,64,1)&&same(pass,again);
    if(ok){
        static const uint8_t seed[16]={SALT120};
        uint64_t t;unsigned lo,hi;
        __asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));
        t=(uint64_t)hi<<32|lo;
        struct account *a=&db.a[i];
        for(unsigned j=0;j<16;j++)a->salt[j]=seed[j]^(j<8?(uint8_t)(t>>(8*j)):
                j<12?(uint8_t)(db.revision>>(8*(j-8))):j==12?i:0);
        derive120(pass,a->salt,ROUNDS120,a->digest);
    }else console64_write("Use matching passwords of 12 to 63 ASCII characters.\n");
    wipe120(pass,sizeof pass);wipe120(again,sizeof again);return ok;
}
static void stop(void)
{
    console64_write("Account storage unavailable or invalid. Login locked.\n");
    for(;;)task64_sleep(100);
}
static void commit(int fresh)
{
    if(!++db.revision||!save120(&db,sizeof db,fresh)||!storage64_sync())stop();
}
static int directory(const char *path)
{
    struct vfs64_node n;
    return vfs64_lookup(path,&n)?n.directory:vfs64_mkdir(path);
}
static void enter(unsigned i)
{
    selected=(int)i;
    if(!i){home[0]='/';home[1]=0;}
    else pathfor(i,home);
    storage64_cd(home);
    if(!same(storage64_cwd(),home))stop();
    console64_write("Signed in as ");console64_write(name120());console64_char('\n');
}
static int valid_db(void)
{
    if(db.magic!=0x31333053||db.rounds!=ROUNDS120||!db.revision||!db.count||db.count>MAX120)return 0;
    for(unsigned i=0;i<db.count;i++){
        struct account *a=&db.a[i];
        if(a->name[8]||!valid(a->name)||find(a->name)!=(int)i)return 0;
        if(i?(a->gid!=100&&a->gid!=101):(!same(a->name,"root")||a->gid))return 0;
    }
    return policy_valid();
}
void login120(void)
{
    selected=-1;
    if(!vfs64_writable())stop();
    wipe120(&db,sizeof db);
    int r=load120(&db,sizeof db);
    if(r==2){
        if(db.magic!=0x31323053||!db.count||db.count>MAX120)stop();
        for(unsigned i=0;i<db.count;i++){
            if(db.a[i].name[8])stop();
            copy130(db.homes[i],db.a[i].name);
        }
        db.magic=0x31333053;
    }
    if(r<0||(r&&!valid_db()))stop();
    if(r==2)commit(0);
    if(pending130>=0){
        int target=pending130;pending130=-1;
        if(!r||(unsigned)target>=db.count||db.disabled&(1u<<target))stop();
        enter((unsigned)target);return;
    }
    if(!r){
        db.magic=0x31333053;db.count=1;db.rounds=ROUNDS120;
        copy130(db.a[0].name,"root");copy130(db.homes[0],"root");
        console64_write("First boot. Set root password (12-63 characters).\n");
        while(!change(0)){}
        commit(1);
        enter(0);
    }else for(;;){
        char user[9];
        int i=readline120("login: ",user,sizeof user,0)?active_user(user):-1;
        if(verify(i)){enter((unsigned)i);break;}
    }
}
static void add(const char *name)
{
    if(selected||db.count>=MAX120||!valid(name)||find(name)>=0){
        console64_write("Cannot add user.\n");return;
    }
    unsigned i=db.count;
    struct account *a=&db.a[i];
    *a=(struct account){.gid=100};
    for(unsigned j=0;name[j];j++)a->name[j]=name[j];
    for(unsigned j=0;j<i;j++)if(same(name,db.homes[j])){console64_write("Reserved home.\n");return;}
    copy130(db.homes[i],name);
    char path[16];pathfor(i,path);
    struct vfs64_node node;
    if(!directory("/HOME")||!directory("/SHARED")||vfs64_lookup(path,&node)){
        console64_write("Home unavailable.\n");return;
    }
    if(!change(i))return;
    if(!vfs64_mkdir(path)){wipe120(a,sizeof *a);console64_write("Home failed.\n");return;}
    db.count++;commit(0);console64_write("User created.\n");
}
static const char *group(unsigned g){return !g?"root":g==100?"users":"guests";}
static int begins(const char *s,const char *p)
{
    while(*p)if(*s++!=*p++)return 0;
    return 1;
}
#include "commands130.inc"
int command120(char *s)
{
    if(selected<0)return 1;
    if(dispatch130(s))return 1;
    struct credential120 c=active120();
    if(!selected&&!same(s,"whoami")&&!same(s,"id")&&!same(s,"groups")&&!same(s,"users")&&!same(s,"passwd")&&!same(s,"logout")&&!same(s,"login")&&!begins(s,"useradd ")&&!begins(s,"guest ")&&!begins(s,"member "))return 0;
    shell90_result(0);
    if(same(s,"whoami"))console64_write(name120());
    else if(same(s,"id")){
        console64_write("uid=");console64_number(c.uid);console64_write(" gid=");console64_number(c.gid);
    }else if(same(s,"groups")){
        console64_write(group(c.gid));
        for(unsigned j=0;j<8;j++)if(member130(selected,200+j)){
            console64_char(' ');console64_write(db.groups[j]);
        }
    }
    else if(same(s,"users")){
        for(unsigned j=0;j<db.count;j++)if(!(db.disabled&(1u<<j))){if(j)console64_char(' ');console64_write(db.a[j].name);}
    }else if(same(s,"logout")||same(s,"login")){
        cleanjobs120();reset120();selected=-1;console64_clear();return 1;
    }else if(same(s,"passwd")){
        if(verify(selected)&&change(selected)){commit(0);console64_write("Password changed.");}
        else shell90_result(1);
    }else if(!selected&&begins(s,"useradd ")){add(s+8);return 1;}
    else if(!selected&&(begins(s,"guest ")||begins(s,"member "))){
        int i=active_user(s+(s[0]=='g'?6:7));
        if(i>0){db.a[i].gid=s[0]=='g'?101:100;commit(0);console64_write("Group updated.");}
        else{console64_write("Unknown user.");shell90_result(1);}
    }else if(!selected)return 0;
    else {
        /* Restricted users get direct single commands only. No scripts, jobs
           or chained evaluation by the privileged legacy parser. */
        char cmd[16];unsigned i=0;
        while(s[i]&&s[i]!=' '&&i<15){cmd[i]=s[i];i++;}
        cmd[i]=0;
        if(same(cmd,"pwd")||same(cmd,"ls")||same(cmd,"cd")||same(cmd,"stat")||
           same(cmd,"cat")||same(cmd,"write")||same(cmd,"append")||same(cmd,"mkdir")||
           same(cmd,"rm")||same(cmd,"touch")||same(cmd,"version")||same(cmd,"echo")||
           same(cmd,"clear")){shell55_builtin(s);return 1;}
        if(same(cmd,"help"))console64_write("whoami id users groups passwd logout pwd cd ls cat write mkdir rm apps exec shellinfo perm chmod su sudo sync");
        else{shell90_result(126);console64_write("Permission denied.");}
    }
    console64_char('\n');return 1;
}
