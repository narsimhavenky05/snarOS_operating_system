/* Fixed-size policy extension. IDs are slots and are never reassigned to
   another user. A custom group cannot be removed while referenced. */
static int pending130=-1;
static int active_user(const char *name)
{
    int i=find(name);
    return i>=0&&!(db.disabled&(1u<<i))?i:-1;
}
static void copy130(char *out,const char *s)
{
    while((*out++=*s++)){}
}
static int group130(const char *s)
{
    if(!*s)return -1;
    if(same(s,"root"))return 0;
    if(same(s,"users"))return 100;
    if(same(s,"guests"))return 101;
    for(int j=0;j<8;j++)if(same(db.groups[j],s))return 200+j;
    return -1;
}
static int member130(unsigned i,unsigned gid)
{
    return db.a[i].gid==gid||(gid>=200&&gid<208&&(db.members[i]&(1u<<(gid-200))));
}
static struct rule130 *rule130(const char *path)
{
    for(unsigned i=0;i<16;i++)if(same(path,db.rules[i].path))return &db.rules[i];
    return 0;
}
static int direct130(const char *path)
{
    if(!under(path,"/SHARED")||path[7]!='/'||!path[8])return 0;
    for(unsigned j=8;path[j];j++)if(path[j]=='/')return 0;
    return 1;
}
int pinned130(const char *p)
{
    char path[121];
    return !vfs64_resolve("/",p,path)||rule130(path)!=0;
}
static int allowed130(const char *path,int write)
{
    if(db.a[selected].gid!=100)return 0;
    struct rule130 *r=rule130(path);
    if(!r)return !write||!same(path,"/SHARED");
    unsigned shift=r->owner==(unsigned)selected?6:member130(selected,r->gid)?3:0;
    return !!((r->mode>>shift)&(write?2:4));
}
static int policy_valid(void)
{
    if(db.disabled&1u||db.disabled>>db.count)return 0;
    for(unsigned i=0;i<db.count;i++){
        if(db.homes[i][8]||!valid(db.homes[i]))return 0;
        for(unsigned k=0;k<i;k++)if(same(db.homes[i],db.homes[k]))return 0;
    }
    for(int j=0;j<8;j++){
        if(db.groups[j][0]){
            if(db.groups[j][8]||!valid(db.groups[j])||group130(db.groups[j])!=200+j)return 0;
        }else for(unsigned i=0;i<db.count;i++)if(member130(i,200+j))return 0;
    }
    for(unsigned i=0;i<16;i++){
        struct rule130 *r=&db.rules[i];char path[121];
        if(!*r->path)continue;
        if(r->path[120]||!direct130(r->path)||!vfs64_resolve("/",r->path,path)||
           !same(path,r->path)||rule130(path)!=r||r->owner>=db.count||(r->mode&~0666u))return 0;
        if(r->gid!=0&&r->gid!=100&&r->gid!=101&&
           (r->gid<200||r->gid>=208||!db.groups[r->gid-200][0]))return 0;
    }
    return 1;
}
