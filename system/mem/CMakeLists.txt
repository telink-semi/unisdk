# _sbrk() for the picolibc malloc, bounded by the heap (the libgloss one is bounded by sp)
if(CONFIG_TLK_MEMORY_HEAP OR CONFIG_TLK_MEMORY_STACK_PROTECTION)
    target_sources(Telink PRIVATE mem.c)
endif()
