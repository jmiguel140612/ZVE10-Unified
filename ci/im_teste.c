/* Substituto do im.elf: usa a glibc 2.11 de verdade e dorme N segundos. */
extern int printf(const char *, ...);
extern int atoi(const char *);
extern unsigned sleep(unsigned);
extern void *malloc(unsigned);
extern void exit(int) __attribute__((noreturn));
extern int fflush(void *);

__attribute__((used, noreturn)) void principal(long *sp)
{
    char **argv = (char **)(sp + 1);
    char *m = malloc(100000);
    if (!m)
        exit(9);
    m[99999] = 1;
    printf("vivo\n");
    fflush(0);
    unsigned falta = sp[0] > 1 ? (unsigned)atoi(argv[1]) : 0;
    while (falta)
        falta = sleep(falta);
    exit(7);
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__("mov r0, sp\n bic sp, sp, #7\n mov lr, #0\n b principal\n");
}
