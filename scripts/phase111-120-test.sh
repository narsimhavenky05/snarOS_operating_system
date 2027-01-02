#!/usr/bin/env bash
set -euo pipefail
b=$1
mkdir -p "$b/host"
a=arch/x86_64
flags=(-std=gnu11 -Wall -Wextra -Werror -O2 -I"$a/include")
"${HOST_CC:-gcc}" "${flags[@]}" -fPIC -shared "$a/platform/kdf120.c" -o "$b/host/kdf120.so"
python3 - "$b/host/kdf120.so" <<'PY'
from ctypes import CDLL, create_string_buffer, c_char_p, c_uint32
from hashlib import pbkdf2_hmac
import sys
derive=CDLL(sys.argv[1]).derive120
derive.argtypes=[c_char_p,c_char_p,c_uint32,c_char_p]
derive.restype=None
for pwd,n in [(b'abc',1),(b'a'*63,2),(b'testing12345',600000)]:
    out=create_string_buffer(32)
    salt=bytes(range(16))
    derive(pwd,salt,n,out)
    if out.raw!=pbkdf2_hmac("sha256",pwd,salt,n):
        raise SystemExit("KDF mismatch")
print("PASS PBKDF2 interoperability")
PY
"${HOST_CC:-gcc}" "${flags[@]}" -DSNAROS_ACCOUNT=1 -DSALT120=0 -fsanitize=undefined -fno-sanitize-recover=all tests/phase111-120/accounts.c "$a/platform/kdf120.c" "$a/storage/"{block64,partition64,fat64,vfs64}.c -o "$b/host/accounts120"
"$b/host/accounts120" "$b/snarOS-data.img"
echo 'Account host checks complete'
