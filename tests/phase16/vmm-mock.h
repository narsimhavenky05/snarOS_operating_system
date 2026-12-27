/* Hosted-only mapping/invalidation hooks; not a CPU/TLB emulation. */
static unsigned char mapped[VMM_CAPACITY];
static unsigned int invalidations;
int vmm_test_enable(unsigned int address)
{
    assert(!(address & 4095u));
    assert(physical_of(directory) == address);
    return 1;
}
void vmm_test_invalidate(unsigned int va, unsigned int pte)
{
    assert(in_arena(va));
    ++invalidations;
    unsigned int slot = (va - VMM_BASE) >> 12;
    void *page = (void *)(__UINTPTR_TYPE__)va;
    if (!(pte & PRESENT)) {
        assert(mapped[slot]);
        assert(!munmap(page, 4096));
        mapped[slot] = 0;
        return;
    }
    if (!mapped[slot]) {
        assert(mmap(page, 4096, PROT_READ | PROT_WRITE,
                    MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                    -1, 0) == page);
        memset(page, 0xA5, 4096); /* Verify the allocator really zeroes its frames. */
        mapped[slot] = 1;
    }
    assert(!mprotect(page, 4096, PROT_READ | ((pte & WRITABLE) ? PROT_WRITE : 0)));
}

