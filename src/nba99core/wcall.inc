/* ------------------------------------------------------------------------- */
/* Calls into the game's own code, and callbacks it can call (0.6.0)         */
/*                                                                           */
/* The exe was built with Watcom's register convention: arguments in EAX,    */
/* EDX, EBX, ECX, then on the stack (pushed in order, the callee removes     */
/* them: "ret 4", "ret 8"); every register except EAX is kept. Variadic      */
/* functions (nbapopup_init) take everything on the stack and the caller     */
/* removes it, which is cdecl.                                               */
/*                                                                           */
/* wcall(fn, eax, edx, ebx, ecx, n, s1, s2) calls fn with those registers    */
/* and n stack arguments (s1 pushed first). WCB(name, c_fn) makes a function */
/* the game can call (a click function, a message monitor, a screen's enter  */
/* or exit function): it keeps every register, passes EAX, EDX, EBX, ECX to  */
/* c_fn and returns c_fn's result in EAX.                                    */
/* ------------------------------------------------------------------------- */

extern "C" uint32_t __cdecl nba99_wcall(uint32_t fn, uint32_t eax, uint32_t edx, uint32_t ebx, uint32_t ecx, int n,
                                        uint32_t s1, uint32_t s2) __asm__("nba99_wcall");
__asm__(".text\n"
        "nba99_wcall:\n"
        "  pushl %ebp\n"
        "  movl %esp, %ebp\n"
        "  pushl %ebx\n"
        "  pushl %esi\n"
        "  pushl %edi\n"
        "  movl 28(%ebp), %ecx\n"         /* n */
        "  cmpl $1, %ecx\n"
        "  jb 2f\n"
        "  pushl 32(%ebp)\n"              /* s1 */
        "  cmpl $2, %ecx\n"
        "  jb 2f\n"
        "  pushl 36(%ebp)\n"              /* s2 */
        "2:\n"
        "  movl 12(%ebp), %eax\n"
        "  movl 16(%ebp), %edx\n"
        "  movl 20(%ebp), %ebx\n"
        "  movl 24(%ebp), %ecx\n"
        "  call *8(%ebp)\n"               /* the callee removes its stack arguments */
        "  leal -12(%ebp), %esp\n"
        "  popl %edi\n"
        "  popl %esi\n"
        "  popl %ebx\n"
        "  popl %ebp\n"
        "  ret\n");

static uint32_t wcall(uint32_t fn, uint32_t a, uint32_t d, uint32_t b, uint32_t c)
{
    return nba99_wcall(fn, a, d, b, c, 0, 0, 0);
}

/* a function the game calls: all registers kept, EAX = the C function's result */
#define WCB(name, cfn)                                                                             \
    extern "C" uint32_t __cdecl cfn(uint32_t eax, uint32_t edx, uint32_t ebx, uint32_t ecx)        \
        __asm__("nba99_c_" #name);                                                                 \
    __asm__(".text\n"                                                                              \
            "nba99_w_" #name ":\n"                                                                 \
            "  pushal\n"                                                                           \
            "  pushl %ecx\n"                                                                       \
            "  pushl %ebx\n"                                                                       \
            "  pushl %edx\n"                                                                       \
            "  pushl %eax\n"                                                                       \
            "  call nba99_c_" #name "\n"                                                           \
            "  addl $16, %esp\n"                                                                   \
            "  movl %eax, 28(%esp)\n"                                                              \
            "  popal\n"                                                                            \
            "  ret\n");                                                                            \
    extern "C" void w_##name(void) __asm__("nba99_w_" #name);

#define WFN(name) ((uint32_t)(uintptr_t)w_##name)
