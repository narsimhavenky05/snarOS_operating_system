#ifndef SHELL51_H
#define SHELL51_H
#define SHELL51_WELCOME "Welcome to snarOS\n\nType 'help' for available commands.\n\n"
struct history51 {char lines[16][128],draft[128];unsigned count,pos;};
static inline void history51_copy(char *d,const char *s)
{
    unsigned i=0;while(i<127&&s[i]){d[i]=s[i];i++;}d[i]=0;
}
static inline void history51_add(struct history51 *h,const char *s)
{
    if(*s){
        if(h->count==16){
            for(unsigned i=1;i<16;i++)history51_copy(h->lines[i-1],h->lines[i]);
            h->count--;
        }
        history51_copy(h->lines[h->count++],s);
    }
    h->pos=h->count;h->draft[0]=0;
}
static inline const char *history51_nav(struct history51 *h,const char *draft,int up)
{
    if(up){
        if(!h->pos)return 0;
        if(h->pos==h->count)history51_copy(h->draft,draft);
        h->pos--;
    }else{
        if(h->pos>=h->count)return 0;
        h->pos++;
    }
    return h->pos==h->count?h->draft:h->lines[h->pos];
}
#endif
