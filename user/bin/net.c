/* Network tools in one program, chosen by argv[0]: ifconfig, dhcp, ping, host, fetch, httpd. */
#include <sanguinalis.h>

static const char *me;
static int fail(const char *what)
{
	dprintf(2, "%s: %s: %s\n", me, what, strerror(errno));
	return 1;
}
static int usage(const char *s)
{
	dprintf(2, "usage: %s %s\n", me, s);
	return 2;
}
static int nif(struct netif *n, int set) /* read or write the interface settings */
{
	int s = socket(AF_INET, SOCK_DGRAM, 0), r = s < 0 ? -1 : ioctl(s, set ? NETSET : NETGET, n);
	close(s);
	return r;
}

static int ifconfig(int c, char **v)
{
	struct netif n;
	char b[16];
	uint32_t *f[] = { &n.ip, &n.mask, &n.gw, &n.dns };
	if (nif(&n, 0) < 0)
		return fail("interface");
	for (int i = 1; i < c; i++)
		if (i > 4 || !inet_ip(v[i], f[i - 1]))
			return usage("[address [netmask [gateway [dns]]]]");
	if (c > 1)
		return nif(&n, 1) < 0 ? fail("set") : 0;
	static const char *kind[] = { "none", "virtio", "realtek" };
	printf("net0: %s, link %s, %02x:%02x:%02x:%02x:%02x:%02x\n", kind[n.kind % 3], n.link ? "up" : "down", n.mac[0], n.mac[1], n.mac[2], n.mac[3], n.mac[4], n.mac[5]);
	printf("  address %s", ip_str(n.ip, b));
	printf(" netmask %s", ip_str(n.mask, b));
	printf(" gateway %s", ip_str(n.gw, b));
	printf(" dns %s\n", ip_str(n.dns, b));
	return 0;
}

static int dhcp(int c, char **v)
{
	static uint8_t p[600], r[600];
	struct netif n;
	int s = socket(AF_INET, SOCK_DGRAM, 0), type = 1;
	struct sockaddr_in any = ipv4(0, 68), all = ipv4(0xffffffff, 67);
	uint32_t id = nanotime(), ask = 0, srv = 0;
	if (s < 0 || bind(s, &any, sizeof any) < 0 || ioctl(s, NETGET, &n) < 0)
		return fail("socket");
	if (!n.kind) {
		errno = ENXIO;
		return fail("no interface");
	}
	n.ip = n.mask = n.gw = n.dns = 0;
	ioctl(s, NETSET, &n);
	for (int t = 0; t < 8; t++) { /* DISCOVER until an OFFER, then REQUEST until the ACK */
		uint8_t *o = p + 240;
		memset(p, 0, sizeof p);
		p[0] = 1, p[1] = 1, p[2] = 6, p[10] = 0x80; /* broadcast the answer */
		memcpy(p + 4, &id, 4);
		memcpy(p + 28, n.mac, 6);
		memcpy(p + 236, "\x63\x82\x53\x63", 4);
		*o++ = 53, *o++ = 1, *o++ = type;
		if (type == 3) {
			uint32_t a = htonl(ask), b = htonl(srv);
			*o++ = 50, *o++ = 4, memcpy(o, &a, 4), o += 4;
			*o++ = 54, *o++ = 4, memcpy(o, &b, 4), o += 4;
		}
		*o++ = 55, *o++ = 3, *o++ = 1, *o++ = 3, *o++ = 6; /* wanted: netmask, router, dns */
		*o = 255;
		if (sendto(s, p, 300, 0, &all, sizeof all) < 0)
			return fail("send");
		struct pollfd f = { s, POLLIN };
		while (poll(&f, 1, 1000) > 0) {
			int m = recv(s, r, sizeof r, 0), got = 0;
			uint32_t opt[256] = { 0 };
			if (m < 244 || r[0] != 2 || memcmp(r + 4, &id, 4))
				continue;
			for (int i = 240; i + 1 < m && r[i] != 255; i += r[i] ? r[i + 1] + 2 : 1) {
				if (r[i] == 53 && i + 2 < m)
					got = r[i + 2];
				if (r[i] && r[i + 1] >= 4 && i + 5 < m)
					opt[r[i]] = r[i + 2] << 24 | r[i + 3] << 16 | r[i + 4] << 8 | r[i + 5];
			}
			ask = r[16] << 24 | r[17] << 16 | r[18] << 8 | r[19];
			if (type == 1 && got == 2) {
				srv = opt[54], type = 3;
				break;
			}
			if (type == 3 && got == 5) {
				n.ip = ask, n.mask = opt[1], n.gw = opt[3], n.dns = opt[6];
				return ioctl(s, NETSET, &n) < 0 ? fail("set") : 0;
			}
			if (got == 6)
				type = 1;
		}
	}
	errno = ETIMEDOUT;
	return fail("no server");
}

static int ping(int c, char **v)
{
	static struct { uint8_t type, code; uint16_t sum, id, seq; uint64_t t; uint8_t pad[48]; } p, r;
	int count = 4, i = 1, got = 0;
	uint32_t ip;
	if (c > 3 && !strcmp(v[1], "-c"))
		count = atoi(v[2]), i = 3;
	if (i != c - 1)
		return usage("[-c count] host");
	if (resolve(v[i], &ip) < 0)
		return fail(v[i]);
	int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_ICMP);
	struct sockaddr_in to = ipv4(ip, 0);
	for (int q = 1; q <= count; q++) {
		struct pollfd f = { s, POLLIN };
		p.type = 8, p.seq = htons(q), p.t = nanotime();
		if (sendto(s, &p, sizeof p, 0, &to, sizeof to) < 0)
			return fail("send");
		while (poll(&f, 1, 1000) > 0) {
			struct sockaddr_in from;
			socklen_t l = sizeof from;
			char b[16];
			int n = recvfrom(s, &r, sizeof r, 0, &from, &l);
			if (n != sizeof r || r.seq != p.seq)
				continue;
			unsigned us = (nanotime() - r.t) / 1000;
			printf("%d bytes from %s: seq %d time %u.%03u ms\n", n, ip_str(ntohl(from.sin_addr.s_addr), b), q, us / 1000, us % 1000);
			got++;
			break;
		}
		if (q < count)
			nanosleep_ns(200000000);
	}
	printf("%d sent, %d received\n", count, got);
	return got ? 0 : 1;
}

static int host(int c, char **v)
{
	uint32_t ip;
	char b[16];
	if (c != 2)
		return usage("name");
	if (resolve(v[1], &ip) < 0)
		return fail(v[1]);
	printf("%s has address %s\n", v[1], ip_str(ip, b));
	return 0;
}

static int all(int fd, const char *b, ssize_t n)
{
	for (ssize_t w; n > 0; b += w, n -= w)
		if ((w = write(fd, b, n)) <= 0)
			return -1;
	return 0;
}

static int fetch(int c, char **v) /* HTTP/1.0 GET; the body goes to stdout or a file */
{
	static char b[16384];
	char name[128];
	int port = 80, out = 1, len = 0, head = 0;
	uint32_t ip;
	if (c < 2 || c > 3 || strncmp(v[1], "http://", 7))
		return usage("http://host[:port]/path [file]");
	const char *p = v[1] + 7, *path = strchr(p, '/');
	snprintf(name, sizeof name, "%.*s", path ? (int)(path - p) : 127, p);
	char *colon = strchr(name, ':');
	if (colon)
		*colon = 0, port = atoi(colon + 1);
	if (resolve(name, &ip) < 0)
		return fail(name);
	int s = socket(AF_INET, SOCK_STREAM, 0);
	struct sockaddr_in to = ipv4(ip, port);
	if (s < 0 || connect(s, &to, sizeof to) < 0)
		return fail(name);
	dprintf(s, "GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n", path ? path : "/", name);
	for (ssize_t n; (n = read(s, b + len, sizeof b - 1 - len)) != 0;) {
		if (n < 0)
			return fail("read");
		if (head) {
			if (all(out, b, n) < 0)
				return fail("write");
			continue;
		}
		len += n, b[len] = 0;
		char *e = 0;
		for (char *q = b; (q = strchr(q, '\r')); q++)
			if (!memcmp(q, "\r\n\r\n", 4)) {
				e = q + 4;
				break;
			}
		if (!e) {
			if (len == sizeof b - 1)
				return usage("(answer without end of header)");
			continue;
		}
		if (strncmp(b, "HTTP/1.", 7) || strncmp(b + 8, " 200", 4)) {
			dprintf(2, "fetch: %.*s\n", (int)(strchr(b, '\r') - b), b);
			return 1;
		}
		if (c == 3 && (out = open(v[2], O_WRONLY | O_CREAT | O_TRUNC)) < 0)
			return fail(v[2]);
		if (all(out, e, b + len - e) < 0)
			return fail("write");
		head = 1, len = 0;
	}
	return head ? 0 : usage("(empty answer)");
}

static int httpd(int c, char **v) /* serve files read-only; with a count, stop after that many requests */
{
	int s = socket(AF_INET, SOCK_STREAM, 0), left = c > 2 ? atoi(v[2]) : -1;
	struct sockaddr_in a = ipv4(0, c > 1 ? atoi(v[1]) : 80);
	if (s < 0 || bind(s, &a, sizeof a) < 0 || listen(s, 8) < 0)
		return fail("listen");
	printf("httpd: ready\n");
	while (left--) {
		static char b[8192];
		int f = accept(s, 0, 0), n = 0;
		if (f < 0)
			return fail("accept");
		for (ssize_t m; n < 1023 && (m = read(f, b + n, 1023 - n)) > 0;) {
			n += m, b[n] = 0;
			if (n >= 4 && !memcmp(b + n - 4, "\r\n\r\n", 4))
				break;
		}
		char *e = !strncmp(b, "GET /", 5) ? strchr(b + 5, ' ') : 0;
		int in = -1;
		struct stat st;
		if (e)
			*e = 0, in = open(b + 4, O_RDONLY);
		if (in < 0 || fstat(in, &st) < 0 || st.mode >> 12 != S_IFREG)
			dprintf(f, "HTTP/1.0 404 Not Found\r\n\r\nnot found\n");
		else {
			dprintf(f, "HTTP/1.0 200 OK\r\nContent-Length: %lu\r\n\r\n", st.size);
			for (ssize_t m; (m = read(in, b, sizeof b)) > 0;)
				if (all(f, b, m) < 0)
					break;
		}
		close(in);
		close(f);
	}
	return 0;
}

int main(int argc, char **argv)
{
	static const struct { const char *name; int (*fn)(int, char **); } t[] = { { "ifconfig", ifconfig }, { "dhcp", dhcp },
		{ "ping", ping }, { "host", host }, { "fetch", fetch }, { "httpd", httpd } };
	me = strrchr(argv[0], '/') ? strrchr(argv[0], '/') + 1 : argv[0];
	for (unsigned i = 0; i < sizeof t / sizeof *t; i++)
		if (!strcmp(me, t[i].name))
			return t[i].fn(argc, argv);
	return 2;
}
