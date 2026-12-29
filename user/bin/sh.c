/* A small shell: pipelines, < > >> 2> 2>&1, ; && || &, 'q' "q" \c, $? $$ $NAME, NAME=value, # comments,
 * cd, exit, wait. `sh -c CMD`, `sh FILE`, or interactive. No globbing, functions or control flow. */
#include <sanguinalis.h>

#define MAXARG 64
static int status, interactive;
static char vars[16][64]; /* NAME=value; exported as the environment */
static char *envp[17];

static const char *getvar(const char *n, size_t len)
{
	for (int i = 0; envp[i]; i++)
		if (!strncmp(envp[i], n, len) && envp[i][len] == '=')
			return envp[i] + len + 1;
	return "";
}
static void setvar(const char *kv)
{
	size_t len = strchr(kv, '=') - kv + 1;
	int i = 0;
	while (i < 16 && envp[i] && strncmp(envp[i], kv, len))
		i++;
	if (i == 16) {
		dprintf(2, "sh: too many variables\n");
		return;
	}
	snprintf(vars[i], sizeof vars[i], "%s", kv);
	envp[i] = vars[i];
}
static int isname(int c) { return (c | 32) >= 'a' && (c | 32) <= 'z' || c >= '0' && c <= '9' || c == '_'; }

struct cmd { char *argv[MAXARG + 1], *in, *out, *err; int argc, append, errout; };

/* Parse one word at *p into *o (advancing both). Returns 0 at an operator or the end. */
static int word(const char **p, char **o, char *lim)
{
	const char *s = *p;
	char q = 0, *w = *o;
	int any = 0;
	for (;; s++) {
		if (!*s || (!q && strchr(" \t\n;|&<>", *s)))
			break;
		any = 1;
		if (q ? *s == q : *s == '\'' || *s == '"') {
			q = q ? 0 : *s;
			continue;
		}
		if (*s == '\\' && q != '\'' && s[1])
			s++;
		else if (*s == '$' && q != '\'' && (isname(s[1]) || s[1] == '?' || s[1] == '$')) {
			char num[12];
			const char *v = num;
			if (*++s == '?')
				snprintf(num, sizeof num, "%d", status);
			else if (*s == '$')
				snprintf(num, sizeof num, "%d", getpid());
			else {
				size_t n = 0;
				while (isname(s[n]))
					n++;
				v = getvar(s, n);
				s += n - 1;
			}
			while (*v && w < lim - 1)
				*w++ = *v++;
			continue;
		}
		if (w < lim - 1)
			*w++ = *s;
	}
	*w++ = 0;
	*p = s;
	*o = w;
	return any;
}

static int redirect(struct cmd *c)
{
	struct { char *f; int fd, fl; } r[] = { { c->in, 0, O_RDONLY }, { c->out, 1, O_WRONLY | O_CREAT | (c->append ? O_APPEND : O_TRUNC) },
		{ c->err, 2, O_WRONLY | O_CREAT | O_TRUNC } };
	for (int i = 0; i < 3; i++) {
		if (!r[i].f)
			continue;
		int fd = open(r[i].f, r[i].fl);
		if (fd < 0) {
			dprintf(2, "sh: %s: %s\n", r[i].f, strerror(errno));
			return -1;
		}
		dup2(fd, r[i].fd);
		close(fd);
	}
	if (c->errout)
		dup2(1, 2);
	return 0;
}

static int builtin(struct cmd *c)
{
	char **a = c->argv;
	if (!strcmp(a[0], "cd")) {
		if (!(status = chdir(a[1] ? a[1] : "/") < 0))
			return 1;
		dprintf(2, "cd: %s: %s\n", a[1], strerror(errno));
	} else if (!strcmp(a[0], "exit"))
		exit(a[1] ? atoi(a[1]) : status);
	else if (!strcmp(a[0], "wait")) {
		while (waitpid(-1, 0, 0) > 0)
			;
		status = 0;
	} else if (c->argc == 1 && strchr(a[0], '=') > a[0]) {
		setvar(a[0]);
		status = 0;
	} else
		return 0;
	return 1;
}

static void pipeline(struct cmd *c, int n, int bg)
{
	int in = -1, p[2], st = 0;
	pid_t last = 0, job = 0;
	if (n == 1 && builtin(c))
		return;
	for (int i = 0; i < n; i++) {
		if (i < n - 1 && pipe(p) < 0) {
			dprintf(2, "sh: pipe: %s\n", strerror(errno));
			break;
		}
		if ((last = fork()) < 0) {
			dprintf(2, "sh: fork: %s\n", strerror(errno));
			break;
		}
		if (interactive && !job)
			job = last ? last : getpid();
		if (interactive) { /* both sides, so neither has to win a race */
			setpgid(last, job);
			if (!bg)
				ioctl(0, TIOCSPGRP, &job);
		}
		if (!last) {
			interactive = 0;
			if (in >= 0) {
				dup2(in, 0);
				close(in);
			}
			if (i < n - 1) {
				dup2(p[1], 1);
				close(p[0]);
				close(p[1]);
			}
			if (redirect(&c[i]) < 0)
				_exit(1);
			if (builtin(&c[i]))
				_exit(status);
			environ = envp;
			execvp(c[i].argv[0], c[i].argv);
			dprintf(2, "sh: %s: %s\n", c[i].argv[0], strerror(errno));
			_exit(errno == ENOENT ? 127 : 126);
		}
		if (in >= 0)
			close(in);
		in = -1;
		if (i < n - 1) {
			close(p[1]);
			in = p[0];
		}
	}
	if (in >= 0)
		close(in);
	if (bg) {
		status = 0;
		return;
	}
	for (pid_t w; last > 0 && (w = waitpid(-1, &st, 0)) > 0;)
		if (w == last) {
			status = WTERMSIG(st) ? 128 + WTERMSIG(st) : WEXITSTATUS(st);
			break;
		}
}

static void run(const char *s)
{
	static char buf[4096];
	static struct cmd c[8];
	int skip = 0; /* set after `false &&` or `true ||` */
	while (*s) {
		char *o = buf, *lim = buf + sizeof buf;
		int n = 0;
		memset(c, 0, sizeof c);
		for (;;) {
			while (*s == ' ' || *s == '\t')
				s++;
			if (*s == '#')
				while (*s && *s != '\n')
					s++;
			struct cmd *k = &c[n];
			if (s[0] == '2' && s[1] == '>' && s[2] == '&' && s[3] == '1') {
				s += 4;
				k->errout = 1;
			} else if (*s == '<' || *s == '>' || (s[0] == '2' && s[1] == '>')) {
				char **t = *s == '<' ? &k->in : *s == '2' ? &k->err : &k->out;
				s += *s == '2' ? 2 : 1;
				if (*s == '>') {
					k->append = 1;
					s++;
				}
				while (*s == ' ')
					s++;
				*t = o;
				if (!word(&s, &o, lim)) {
					dprintf(2, "sh: missing file name\n");
					status = 2;
					return;
				}
			} else if (*s == '|' && s[1] != '|' && k->argc && n < 7) {
				s++;
				n++;
			} else {
				char *w = o;
				if (!word(&s, &o, lim))
					break;
				if (k->argc < MAXARG)
					k->argv[k->argc++] = w;
			}
		}
		int op = *s, two = *s && s[1] == *s;
		if (*s)
			s += two && op != ';' && op != '\n' ? 2 : 1;
		if (c[n].argc && !skip)
			pipeline(c, n + 1, op == '&' && !two);
		else if (n || (!c[n].argc && op && op != '\n' && op != ';')) {
			dprintf(2, "sh: syntax error\n");
			status = 2;
			return;
		}
		skip = two && op == '&' ? status != 0 : two && op == '|' ? status == 0 : 0;
	}
}

int main(int argc, char **argv)
{
	static char line[4096];
	int fd = 0, n = 0;
	setvar("PATH=/bin");
	for (char **e = environ; *e; e++)
		if (strchr(*e, '='))
			setvar(*e);
	if (argc > 2 && !strcmp(argv[1], "-c")) {
		run(argv[2]);
		return status;
	}
	if (argc > 1 && (fd = open(argv[1], O_RDONLY | O_CLOEXEC)) < 0) {
		dprintf(2, "sh: %s: %s\n", argv[1], strerror(errno));
		return 127;
	}
	interactive = argc < 2;
	for (;;) { /* a line at a time, so children share the rest of stdin */
		if (interactive && !n) {
			char d[256];
			ioctl(0, TIOCSPGRP, &(int){ 0x7fffffff }); /* ^C at the prompt only clears the line */
			printf(*getvar("TERM", 4) ? "\033[1;31m%s\033[0m $ " : "%s $ ", getcwd(d, sizeof d) ? d : "?");
		}
		ssize_t r = read(fd, line + n, fd ? 1 : sizeof line - 1 - n);
		if (r < 0)
			return 1;
		n += r;
		if (r && n < (int)sizeof line - 1 && line[n - 1] != '\n')
			continue;
		line[n] = 0;
		run(line);
		if (!r)
			return status;
		n = 0;
	}
}
