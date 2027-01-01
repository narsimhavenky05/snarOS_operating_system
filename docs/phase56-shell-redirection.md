# Phase 56 — Safe shell redirection

Bare `echo > file` writes exactly a newline. Command argument extraction now stops at the first terminator rather than stepping past it into the destination. Reject missing `cat` operands and extra `pwd` operands in the validation pass, before any chained command runs. Reject input longer than 127 characters at the public shell entry point.

Hosted FAT32 tests cover empty echo and malformed chained redirections. Existing file contents must survive rejected syntax.
