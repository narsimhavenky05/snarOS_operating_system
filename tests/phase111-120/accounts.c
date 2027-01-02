#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "../../arch/x86_64/platform/account120.c"
static char *keys,cwd[128],logbuf[4096];
static unsigned pos,reset,clean,as_task;
static struct credential120 owner;
static int rd(void *m,uint64_t l,void *p){memcpy(p,(char*)m+l*512,512);return 1;}
static int wr(void *m,uint64_t l,const void *p){memcpy((char*)m+l*512,p,512);return 1;}
static int syncdisk(void *m){return !!m;}
int keyboard64_get(void){assert(*keys);return *keys++;}
void task64_sleep(uint64_t n){assert(n>1);}
unsigned task64_current(void){return as_task;}
struct credential120 caller120(void){return as_task?owner:active120();}
void console64_clear(void){}
void console64_char(char c){assert(pos<sizeof logbuf-1);logbuf[pos++]=c;}
void console64_write(const char *s){while(*s)console64_char(*s++);}
void console64_number(uint64_t x){char b[32];sprintf(b,"%llu",(unsigned long long)x);console64_write(b);}
void storage64_cd(const char *s){struct vfs64_node n;assert(vfs64_lookup(s,&n)&&n.directory);strcpy(cwd,s);}
const char *storage64_cwd(void){return cwd;}
int storage64_sync(void){return 1;}
void cleanjobs120(void){clean++;}
void reset120(void){reset++;}
void shell90_result(int n){(void)n;}
void shell55_builtin(char *s){(void)s;abort();}
int main(int argc,char **argv)
{
    assert(argc==2);
    FILE *file=fopen(argv[1],"rb");assert(file);
    fseek(file,0,SEEK_END);long n=ftell(file);rewind(file);
    void *m=malloc(n);assert(m&&fread(m,1,n,file)==(size_t)n);fclose(file);
    struct block64 disk={n/512,rd,m,wr,syncdisk};
    assert(vfs64_mount(&disk));
    keys="mockroot1234\nmockroot1234\n";login120();
    assert(!selected&&valid_db()&&!strcmp(name120(),"root"));
    puts("CHECK identity and UID OK");
    assert(!vfs64_write("/auth.dat","x",1));
    keys="samplepass123\nsamplepass123\n";command120("useradd alice");
    assert(find("alice")==1&&db.a[1].gid==100);
    command120("logout");assert(ended120()&&reset==1&&clean==1);
    puts("CHECK login and logout OK");
    wipe120(&db,sizeof db);
    keys="alice\nbad\nalice\nsamplepass123\n";login120();
    assert(selected==1&&!strcmp(home120(),"/HOME/ALICE")&&active120().uid==1000);
    puts("CHECK FAT32 account persistence OK");
    assert(strstr(logbuf,"Authentication failed.")&&!strstr(logbuf,"samplepass123"));
    assert(vfs64_write("/HOME/ALICE/ONE.TXT","ok",2)&&vfs64_write("/SHARED/TEST.TXT","s",1));
    assert(!allow120("/HOME/ALICE2/C",1)&&!allow120("/HOME/ALICE/../../AUTH.DAT",0));
    assert(!vfs64_remove("/README.TXT",0)&&!vfs64_mkdir("/HOME/BOB"));
    puts("CHECK file access policy OK");
    as_task=1;owner=active120();assert(allow120("/HOME/ALICE/X",1));
    owner.uid=0;assert(!allow120("/HOME/ALICE/X",1));as_task=0;
    puts("CHECK process credentials OK");
    assert(command120("guest alice")&&db.a[1].gid==100);
    puts("CHECK privilege enforcement OK");
    keys="samplepass123\nreplacement123\nreplacement123\n";command120("passwd");
    command120("logout");keys="root\nmockroot1234\n";login120();
    command120("guest alice");command120("logout");
    keys="alice\nsamplepass123\nalice\nreplacement123\n";login120();
    assert(!*keys&&selected==1&&active120().gid==101&&!allow120("/SHARED/X",0));
    puts("CHECK primary groups OK");
    struct vfs64_node node;
    assert(vfs64_lookup("/HOME/ALICE/ONE.TXT",&node)&&node.size==2);
    puts("CHECK home directories OK");
    assert(!vfs64_lookup("/AUTH.DAT",&node));
    assert(!strstr(logbuf,"replacement123")&&!strstr(logbuf,"mockroot1234"));
    puts("CHECK password verification OK");
#include "policy130.inc"
    db.count=MAX120+1;assert(!valid_db());
    assert(clean==4&&reset==4);
    puts("CHECK session isolation OK");
    free(m);
    puts("PASS FAT32 accounts, password updates, process credentials, path and group checks");
}
