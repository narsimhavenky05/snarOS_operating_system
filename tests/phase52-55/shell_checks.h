#include "shell55.h"
#include "console64.h"
static unsigned calls;
static char last_cmd[128];
void shell55_builtin(char *line){calls++;snprintf(last_cmd,sizeof last_cmd,"%s",line);}
void console64_move(int delta){(void)delta;}
static void input55(const char *s)
{
    char line[128];assert(strlen(s)<128);strcpy(line,s);shell55_line(line);
    assert(!allocations);
}
static void checks55(void)
{
    struct edit55 e={0};struct key64 k={0};
    assert(!key64_decode(&k,0xe0)&&key64_decode(&k,0x4b)==KEY64_LEFT);
    assert(!key64_decode(&k,0xe0)&&!key64_decode(&k,0xcb));
    assert(!key64_decode(&k,0x1d)&&key64_decode(&k,0x1e)==KEY64_HOME);
    assert(!key64_decode(&k,0xe0)&&!key64_decode(&k,0x1d));
    assert(!key64_decode(&k,0x9d)&&key64_decode(&k,0x25)==KEY64_KILL_END);
    assert(!key64_decode(&k,0xe0)&&!key64_decode(&k,0x9d)&&key64_decode(&k,0x1e)=='a');
    edit55_replace(&e,"echo words tail");
    edit55_key(&e,KEY64_KILL_WORD);
    assert(!strcmp(e.text,"echo words ")&&e.pos==11);
    edit55_key(&e,KEY64_HOME);edit55_key(&e,KEY64_RIGHT);
    edit55_key(&e,KEY64_KILL_END);
    assert(!strcmp(e.text,"e")&&e.pos==1&&e.len==1);
    edit55_key(&e,KEY64_KILL_LINE);assert(!e.len&&!e.pos&&!e.text[0]);
    puts("PASS: Phase 58 Ctrl shortcuts");
    edit55_replace(&e,"eco");edit55_key(&e,KEY64_LEFT);edit55_key(&e,'h');
    assert(!strcmp(e.text,"echo")&&e.pos==3);
    edit55_key(&e,KEY64_HOME);edit55_key(&e,KEY64_DELETE);
    edit55_key(&e,KEY64_RIGHT);edit55_key(&e,'\b');
    assert(!strcmp(e.text,"ho")&&!e.pos);
    edit55_replace(&e,"his");edit55_key(&e,'\t');assert(!strcmp(e.text,"history"));
    edit55_replace(&e,"cat /docs/ch");edit55_key(&e,'\t');assert(!strcmp(e.text,"cat /docs/CHAIN.TXT"));
    edit55_replace(&e,"ls /do");edit55_key(&e,'\t');assert(!strcmp(e.text,"ls /DOCS/"));
    for(unsigned i=0;i<200;i++)edit55_key(&e,'z');
    assert(e.len==127&&e.pos==127&&!e.text[127]);
    input55("echo > /blank.txt");
    struct vfs64_node blank;char one[4]={0};
    assert(vfs64_lookup("/BLANK.TXT",&blank)&&blank.size==1&&vfs64_read(&blank,one,sizeof one)&&one[0]=='\n');
    input55("echo bad > /blank.txt; cat > /other.txt");
    input55("echo bad > /blank.txt; pwd extra > /other.txt");
    assert(vfs64_lookup("/BLANK.TXT",&blank)&&blank.size==1&&!vfs64_lookup("/OTHER.TXT",&blank));
    assert(vfs64_remove("/BLANK.TXT",0));
    puts("PASS: Phase 56 redirection bounds");
    input55("echo \"one; two\" > /quoted.txt");
    input55("echo three\\;four >> /quoted.txt");
    input55("echo broken > /quoted.txt; echo \"open");
    input55("echo broken > /quoted.txt; echo trailing\\");
    char quoted[64];struct vfs64_node q;
    assert(vfs64_lookup("/QUOTED.TXT",&q)&&q.size==20&&vfs64_read(&q,quoted,sizeof quoted));
    assert(!memcmp(quoted,"one; two\nthree;four\n",20));
    assert(vfs64_remove("/QUOTED.TXT",0));
    puts("PASS: Phase 57 shell quoting");
    input55("echo one; echo two");assert(calls==2&&!strcmp(last_cmd,"echo two"));
    input55("echo first > a.txt; echo second >> a.txt");
    input55("echo lost > a.txt; echo bad >>> b.txt");
    struct vfs64_node item;char buf[64];
    assert(vfs64_lookup("/A.TXT",&item)&&item.size==13&&vfs64_read(&item,buf,sizeof buf));
    assert(!memcmp(buf,"first\nsecond\n",13));
    input55("echo 'echo from-script; pwd' > go.sh");
    input55("source go.sh");assert(calls==4&&!strcmp(last_cmd,"pwd"));
    input55("echo 'echo forbidden; reboot' > go.sh");input55("source go.sh");assert(calls==4);
    input55("echo 'source go.sh' > go.sh");input55("source go.sh");assert(calls==4);
    input55("cat a.txt > go.sh");
    assert(vfs64_lookup("/GO.SH",&item)&&item.size==13&&vfs64_read(&item,buf,sizeof buf));
    assert(!memcmp(buf,"first\nsecond\n",13));
    assert(vfs64_remove("/A.TXT",0)&&vfs64_remove("/GO.SH",0));
    puts("PASS: Phase 52-55 editing, completion, chaining, FAT32 redirection and bounded scripts");
}
