/* Native system-call numbers; the kernel half is kernel/native.blood. Arguments: rdi rsi rdx r10 r8 r9.
 * The result is in rax; -4095..-1 are negated errnos. rcx and r11 are clobbered. */
#ifndef _SANGUINALIS_SYSCALL_H
#define _SANGUINALIS_SYSCALL_H
enum {
	SYS_exit, SYS_read, SYS_write, SYS_open, SYS_close, SYS_seek, SYS_stat, SYS_readdir, SYS_pipe, SYS_dup2,
	SYS_fork, SYS_exec, SYS_wait, SYS_map, SYS_unmap, SYS_protect, SYS_chdir, SYS_getcwd, SYS_getpid, SYS_kill,
	SYS_clock, SYS_sleep, SYS_poll, SYS_ctl, SYS_mkdir, SYS_unlink, SYS_rename, SYS_sync, SYS_power, SYS_info,
	SYS_socket, SYS_bind, SYS_listen, SYS_accept, SYS_connect, SYS_sendto, SYS_recvfrom, SYS_sockopt,
	SYS_setpgid,
};
static inline long __syscall(long n, long a, long b, long c, long d, long e, long f)
{
	register long r10 __asm__("r10") = d, r8 __asm__("r8") = e, r9 __asm__("r9") = f;
	__asm__ volatile("syscall" : "+a"(n) : "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9) : "rcx", "r11", "memory");
	return n;
}
#endif
