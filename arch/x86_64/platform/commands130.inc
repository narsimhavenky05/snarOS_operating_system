static char *take130(char **input)
{
    char *p=*input;
    while(*p==' ')p++;
    char *word=p;
    while(*p&&*p!=' ')p++;
    if(*p)*p++=0;
    *input=p;return word;
}
static int mode130(const char *s)
{
    unsigned m=0;
    if(length(s)!=3)return -1;
    for(int i=0;i<3;i++){
        if(s[i]<'0'||s[i]>'6'||((s[i]-'0')&1))return -1;
        m=m*8+(s[i]-'0');
    }
    return (int)m;
}
static int metadata130(const char *cmd,const char *value,const char *file)
{
    char path[121];struct vfs64_node n;
    if(!*file||!vfs64_resolve(storage64_cwd(),file,path)||!direct130(path)||
       !vfs64_lookup(path,&n)||n.directory)return 0;
    struct rule130 *r=rule130(path);
    if(same(cmd,"perm")){
        if(!r){console64_write("Shared default");return 2;}
        console64_write("uid=");console64_number(uid(r->owner));
        console64_write(" gid=");console64_number(r->gid);
        console64_write(" mode=");
        for(int shift=6;shift>=0;shift-=3)console64_number((r->mode>>shift)&7);
        return 2;
    }
    if(selected&&(!r||r->owner!=(unsigned)selected||!same(cmd,"chmod")))return 0;
    if(same(cmd,"unprotect")){
        if(!r||selected)return 0;
        *r=(struct rule130){0};return 1;
    }
    struct rule130 next={.mode=0660,.gid=100};
    if(r)next=*r;
    if(same(cmd,"chmod")){
        int m=mode130(value);if(m<0)return 0;
        next.mode=(unsigned)m;
    }else if(same(cmd,"chown")){
        int i=active_user(value);if(i<0)return 0;
        next.owner=(unsigned)i;
    }else if(same(cmd,"chgrp")){
        int gid=group130(value);if(gid<0)return 0;
        next.gid=(unsigned)gid;
    }else return 0;
    if(!r)r=rule130("");
    if(!r)return 0;
    copy130(next.path,path);*r=next;return 1;
}
static int admin130(const char *cmd,const char *a,const char *b)
{
    if(!*a)return 0;
    if(same(cmd,"perm")||same(cmd,"unprotect"))return !*b?metadata130(cmd,"",a):0;
    if(same(cmd,"chmod")||same(cmd,"chown")||same(cmd,"chgrp"))return metadata130(cmd,a,b);
    if(same(cmd,"su")){
        int target=active_user(a);
        if(*b||!verify(target))return 0;
        pending130=target;cleanjobs120();reset120();selected=-1;console64_clear();return 3;
    }
    if(same(cmd,"sudo")){
        /* One operation. No evaluation of shell input with elevated rights. */
        int op=group130("ops");
        if(!same(a,"sync")||*b||(selected&&(op<200||!member130(selected,op)))||
           !verify(selected)||!storage64_sync())return 0;
        console64_write("Storage synced.");return 2;
    }
    if(selected)return 0;
    int i=active_user(a),g=group130(a);
    if(same(cmd,"userdel")&&i>0&&!*b){
        db.disabled|=1u<<i;db.members[i]=0;
        wipe120(db.a[i].salt,16);wipe120(db.a[i].digest,32);return 1;
    }
    if(same(cmd,"usermod")&&i>0&&valid(b)&&find(b)<0){
        copy130(db.a[i].name,b);return 1;
    }
    if(same(cmd,"groupadd")&&valid(a)&&g<0&&!*b){
        for(int j=0;j<8;j++)if(!db.groups[j][0]){copy130(db.groups[j],a);return 1;}
    }
    if(same(cmd,"groupdel")&&g>=200&&!*b){
        for(unsigned j=0;j<db.count;j++)if(member130(j,g))return 0;
        for(unsigned j=0;j<16;j++)if(db.rules[j].path[0]&&db.rules[j].gid==(unsigned)g)return 0;
        db.groups[g-200][0]=0;return 1;
    }
    if(g>=200&&(i=active_user(b))>0){
        unsigned mask=1u<<(g-200);
        if(same(cmd,"groupjoin")){db.members[i]|=mask;return 1;}
        if(same(cmd,"groupleave")){db.members[i]&=~mask;return 1;}
    }
    return 0;
}
static int dispatch130(const char *s)
{
    if(length(s)>127)return 0;
    char buf[128];copy130(buf,s);char *p=buf;
    char *cmd=take130(&p);
    if(!same(cmd,"userdel")&&!same(cmd,"usermod")&&!same(cmd,"groupadd")&&
       !same(cmd,"groupdel")&&!same(cmd,"groupjoin")&&!same(cmd,"groupleave")&&
       !same(cmd,"perm")&&!same(cmd,"chmod")&&!same(cmd,"chown")&&!same(cmd,"chgrp")&&
       !same(cmd,"unprotect")&&!same(cmd,"su")&&!same(cmd,"sudo"))return 0;
    char *a=take130(&p);char *b=take130(&p);
    int rc=*take130(&p)?0:admin130(cmd,a,b);
    if(rc==1){commit(0);console64_write("Policy saved.");}
    if(!rc)console64_write("Denied or invalid request.");
    if(rc!=3){console64_char('\n');shell90_result(rc?0:1);}
    return 1;
}
