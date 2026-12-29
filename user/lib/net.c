/* Sockets, addresses and a small DNS client. */
#include <sanguinalis.h>

static long ret(long r)
{
	if (r < 0 && r > -4096) {
		errno = -r;
		return -1;
	}
	return r;
}
#define S(n, a, b, c, d, e, f) ret(__syscall(SYS_##n, (long)(a), (long)(b), (long)(c), (long)(d), (long)(e), (long)(f)))

int socket(int d, int t, int p) { return S(socket, d, t, p, 0, 0, 0); }
int bind(int s, const void *a, socklen_t n) { return S(bind, s, a, n, 0, 0, 0); }
int listen(int s, int n) { return S(listen, s, n, 0, 0, 0, 0); }
int accept(int s, void *a, socklen_t *n) { return S(accept, s, a, n, 0, 0, 0); }
int connect(int s, const void *a, socklen_t n) { return S(connect, s, a, n, 0, 0, 0); }
ssize_t sendto(int s, const void *b, size_t n, int f, const void *a, socklen_t l) { return S(sendto, s, b, n, f, a, l); }
ssize_t recvfrom(int s, void *b, size_t n, int f, void *a, socklen_t *l) { return S(recvfrom, s, b, n, f, a, l); }
ssize_t send(int s, const void *b, size_t n, int f) { return S(sendto, s, b, n, f, 0, 0); }
ssize_t recv(int s, void *b, size_t n, int f) { return S(recvfrom, s, b, n, f, 0, 0); }
int setsockopt(int s, int l, int o, const void *v, socklen_t n) { return S(sockopt, s, l, o, v, n, 0); }
int getsockopt(int s, int l, int o, void *v, socklen_t *n) { return S(sockopt, s, l | 0x80000000u, o, v, n, 0); }
int shutdown(int s, int how) { return S(sockopt, s, 0x80000000u, how, 0, 0, 0); }

struct sockaddr_in ipv4(uint32_t ip, int port)
{
	return (struct sockaddr_in){ sizeof(struct sockaddr_in), AF_INET, htons(port), { htonl(ip) } };
}
int inet_ip(const char *s, uint32_t *ip) /* dotted quad to host order; 1 if it is one */
{
	uint32_t v = 0;
	for (int i = 0; i < 4; i++) {
		char *e;
		long n = strtol(s, &e, 10);
		if (e == s || n < 0 || n > 255 || *e != (i < 3 ? '.' : 0))
			return 0;
		v = v << 8 | n;
		s = e + 1;
	}
	*ip = v;
	return 1;
}
char *ip_str(uint32_t ip, char b[16])
{
	snprintf(b, 16, "%u.%u.%u.%u", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255);
	return b;
}

/* Host name or dotted quad to an address in host order: one A query to the configured server, three tries. */
int resolve(const char *name, uint32_t *ip)
{
	static uint8_t q[512];
	struct netif nif;
	int n = 12, s, ok = 0;
	if (inet_ip(name, ip))
		return 0;
	if ((s = socket(AF_INET, SOCK_DGRAM, 0)) < 0)
		return -1;
	if (ioctl(s, NETGET, &nif) < 0 || !nif.dns || strlen(name) > 250)
		goto out;
	uint16_t id = nanotime() >> 10;
	memset(q, 0, sizeof q);
	q[0] = id >> 8, q[1] = id, q[2] = 1, q[5] = 1; /* recursion desired, one question */
	for (const char *p = name; *p;) {
		const char *e = strchr(p, '.');
		int l = e ? e - p : (int)strlen(p);
		if (l < 1 || l > 63)
			goto out;
		q[n++] = l;
		memcpy(q + n, p, l);
		n += l;
		p += l + !!e;
	}
	n++, q[n + 1] = 1, q[n + 3] = 1, n += 4; /* type A, class IN */
	struct sockaddr_in to = ipv4(nif.dns, 53);
	if (connect(s, &to, sizeof to) < 0)
		goto out;
	for (int t = 0; t < 3 && !ok; t++) {
		static uint8_t r[512];
		struct pollfd p = { s, POLLIN };
		send(s, q, n, 0);
		while (!ok && poll(&p, 1, 2000) > 0) {
			int m = recv(s, r, sizeof r, 0), at = n;
			if (m < n || r[0] != q[0] || r[1] != q[1] || memcmp(r + 12, q + 12, n - 12))
				continue;
			for (int a = r[6] << 8 | r[7]; a > 0; a--) {
				while (at < m && r[at] && r[at] < 192)
					at += r[at] + 1;
				at += at < m && r[at] ? 2 : 1;
				if (at + 10 > m)
					break;
				int len = r[at + 8] << 8 | r[at + 9];
				if (r[at + 1] == 1 && len == 4 && at + 14 <= m) {
					*ip = r[at + 10] << 24 | r[at + 11] << 16 | r[at + 12] << 8 | r[at + 13];
					ok = 1;
					break;
				}
				at += 10 + len;
			}
			if (!ok)
				goto out; /* answered: no such address */
		}
	}
out:
	close(s);
	if (!ok)
		errno = EHOSTUNREACH;
	return ok ? 0 : -1;
}
