# Phase 58 — Shell keyboard shortcuts

PS/2 set-1 decoding tracks left and right Ctrl independently. Ctrl+A/E move to the beginning/end, Ctrl+U clears the entire input, Ctrl+K clears the suffix, and Ctrl+W erases the previous space-delimited word. These are line-editing controls, not process signals. Unsupported Ctrl chords do not insert ordinary printable characters.

Tests exercise both Ctrl keys, release ordering and in-line deletion without changing the buffer capacity.
