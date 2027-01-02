static void expect80(const char *line,const char *result)
{
    capture();input55(line);
    assert(!strcmp(screen,result));
}
static void checks80(void)
{
    expect80("set name Nani; get name","Nani\n");
    capture();input55("set 8bad value");assert(shown);
    expect80("set name Narsimha; get name","Narsimha\n");
    puts("PASS: Phase 71 session variables");
    expect80("env","name=Narsimha\n");
    expect80("unset name; env","");
    capture();input55("get name");assert(strstr(screen,"Undefined"));
    for(int i=0;i<16;i++){
        char cmd[48];snprintf(cmd,sizeof cmd,"set a%d abc",i);expect80(cmd,"");
    }
    capture();input55("set extra xyz");assert(shown);
    for(int i=0;i<16;i++){
        char cmd[48];snprintf(cmd,sizeof cmd,"unset a%d",i);expect80(cmd,"");
    }
    puts("PASS: Phase 72 environment");
    unsigned old=calls;
    input55("set n 'one; reboot'; echo \"hi ${n}!\"");
    assert(calls==old+1&&!strcmp(last_cmd,"echo hi one; reboot!"));
    input55("echo '$n'");assert(!strcmp(last_cmd,"echo $n"));
    input55("echo \\$n");assert(!strcmp(last_cmd,"echo $n"));
    input55("echo $unknown");assert(calls==old+3);
    input55("set n abcdefghijklmnopqrstuvwxyz; echo $n$n$n$n$n");
    assert(calls==old+3);
    puts("PASS: Phase 73 expansion");
    expect80("calc 6 * -7","-42\n");
    expect80("calc -7 / 3","-2\n");
    expect80("calc -7 % 3","-1\n");
    expect80("calc -2147483648 - 0","-2147483648\n");
    capture();input55("calc 2147483647 + 1");assert(strstr(screen,"Arithmetic error"));
    capture();input55("calc -2147483648 / -1");assert(strstr(screen,"Arithmetic error"));
    puts("PASS: Phase 74 arithmetic");
    expect80("let n 2 + 3; let n n * 4; get n","5\n20\n20\n");
    capture();input55("let n n / 0");assert(strstr(screen,"Arithmetic error"));
    expect80("get n","20\n");
    puts("PASS: Phase 75 computed assignments");
    expect80("test a eq a; test a ne a; test n ge 20; test -1 gt 0","true\nfalse\ntrue\nfalse\n");
    puts("PASS: Phase 76 comparisons");
    expect80("if n lt 30 get n; if n gt 30 get n","20\n");
    old=calls;input55("if a eq a reboot");assert(calls==old);
    puts("PASS: Phase 77 conditions");
    expect80("repeat 3 let n n + 1","21\n22\n23\n");
    expect80("repeat 0 get n","");
    capture();input55("repeat 33 get n");assert(shown&&!strstr(screen,"23"));
    input55("repeat 2 repeat 2 echo a");assert(calls==old);
    puts("PASS: Phase 78 bounded loops");
    expect80("assert n ge 23","");
    capture();input55("assert a eq b; echo forbidden");assert(calls==old&&strstr(screen,"Assertion failed"));
    puts("PASS: Phase 79 assertions");
    const char script[]="# test\r\nset n 1\nrepeat 2 let n n + 1\nassert $n eq 3\nget n\n";
    assert(vfs64_create("/LANG.SH",script,sizeof script-1));
    expect80("source /lang.sh","2\n3\n3\n");
    const char bad[]="set n 4\nassert n gt 8\nset n 9\n";
    assert(vfs64_write("/LANG.SH",bad,sizeof bad-1));
    capture();input55("source /lang.sh");assert(strstr(screen,"Script error at line 2"));
    expect80("get n","4\n");
    const char unsafe[]="set n 8\nrepeat 1 shutdown\n";
    assert(vfs64_write("/LANG.SH",unsafe,sizeof unsafe-1));
    capture();input55("source /lang.sh");assert(strstr(screen,"Script error at line 2"));
    expect80("get n; unset n","4\n");
    assert(vfs64_remove("/LANG.SH",0));
    capturing=0;
    puts("PASS: Phase 80 script diagnostics");
}
