"""Fresh 128 MiB account-policy checks. Credentials stay in the test process."""
CHECKS130 = ('deletion', 'rename', 'groups', 'memberships', 'metadata',
             'chmod', 'ownership', 'switch', 'delegated sync', 'reload')

def cases130(rootpw, peerpw):
    saved = 'Policy saved.'
    denied = 'Denied or invalid request.'
    password = 'Password: '
    return [
        (122,'root',password), (122,rootpw,'Signed in as root'),
        (122,'useradd trial','New password: '),
        (122,peerpw,'Confirm password: '), (122,peerpw,'User created.'),
        (122,'usermod trial tester',saved),
        (123,'groupadd ops',saved), (124,'groupjoin ops tester',saved),
        (125,'write /shared/demo.txt ok','Saved.'),
        (126,'chmod 640 /shared/demo.txt',saved),
        (127,'chown tester /shared/demo.txt',saved),
        (127,'chgrp ops /shared/demo.txt',saved),
        (125,'perm /shared/demo.txt','uid=1001 gid=200 mode=640'),
        (128,'su tester',password), (128,peerpw,'Signed in as tester'),
        (124,'groups','\nusers ops\n'), (122,'pwd','/HOME/TRIAL'),
        (129,'sudo sync',password), (129,peerpw,'Storage synced.'),
        (130,'userdel root',denied), (130,'logout','login: '),
        (130,'root',password), (130,rootpw,'Signed in as root'),
        (130,'perm /shared/demo.txt','uid=1001 gid=200 mode=640'),
        (121,'userdel tester',saved), (121,'users','\nroot alice\n'),
        (123,'groupdel ops',denied), (125,'unprotect /shared/demo.txt',saved),
        (123,'groupdel ops',saved), (130,'logout','login: ')]

def report_policy(build):
    host = (build/'host-111-120.log').read_text().splitlines()
    serial = (build/'serial-128M.log').read_text(errors='replace')
    start = serial.find('Signed in as alice')
    if start < 0:
        raise SystemExit('Missing initial account session')
    for phase, _, marker in cases130('', ''):
        pos = serial.find(marker, start)
        if pos == -1:
            raise SystemExit(f'PHASE {phase} missing ordered QEMU evidence {marker!r}')
        start = pos + len(marker)
    for phase, name in enumerate(CHECKS130,121):
        if host.count(f'P{phase} {name} OK') != 1:
            raise SystemExit(f'PHASE {phase} missing or duplicate host evidence')
        print(f'PHASE {phase} {name} PASS (host + QEMU 128M)')
