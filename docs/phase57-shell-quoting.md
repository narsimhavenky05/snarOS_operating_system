# Phase 57 — Double quotes and escaping

The bounded shell lexer accepts matching double quotes as well as existing single quotes. Outside single quotes, a backslash protects the next character from interpretation. Quoted or escaped operators are literal text; unmatched quotes and trailing backslashes reject the whole line before execution.

Examples: `echo "one; two" > notes.txt` and `echo three\;four >> notes.txt`. No variable expansion or POSIX compatibility is implied. VFS filename restrictions remain unchanged.
