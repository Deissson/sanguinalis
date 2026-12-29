/* The desktop: compositor, dock, terminal, file manager and system monitor in one program.
 * Everything is painted back to front into a buffer in memory, but only inside the rectangles that changed;
 * those are then copied to the screen. Input comes as events from /dev/input0. */
#include <sanguinalis.h>
#include "font.h"

typedef uint32_t px;
struct rect { int x0, y0, x1, y1; };
enum { BAR = 28, EDGE = 12, DOCK = 48, NWIN = 12, GLYPHW = 8, GLYPHH = 16 };
enum { INK = 0xece6df, DIM = 0x9a92a0, WINDOW = 0x1b1920, TITLE = 0x2c2833, TITLE_OFF = 0x232028, LINE = 0x403a49, ACCENT = 0xc8324a, GOLD = 0xe0a83c, FIELD = 0x26232d };

static int W, H, pitch, fbfd, infd;
static px *fb, *back, *paper;
static struct rect clip, dirty[24];
static int ndirty, mx, my, quit, away; /* away: another program shows its picture through /dev/dri */

static int min(int a, int b) { return a < b ? a : b; }
static int max(int a, int b) { return a > b ? a : b; }

/* ---- painting; everything is limited to `clip` ---- */

static px mix(px a, px b, int t) /* t = 0: a, 256: b */
{
	px rb = ((a & 0xff00ff) * (256 - t) + (b & 0xff00ff) * t) >> 8 & 0xff00ff;
	return rb | (((a & 0xff00) * (256 - t) + (b & 0xff00) * t) >> 8 & 0xff00);
}
static void damage(int x, int y, int w, int h)
{
	struct rect r = { max(x, 0), max(y, 0), min(x + w, W), min(y + h, H) };
	if (r.x0 >= r.x1 || r.y0 >= r.y1)
		return;
	for (int i = 0; i < ndirty; i++) { /* merge with whatever it touches */
		struct rect *d = &dirty[i];
		if (r.x0 <= d->x1 && d->x0 <= r.x1 && r.y0 <= d->y1 && d->y0 <= r.y1 || ndirty == 24) {
			r = (struct rect){ min(r.x0, d->x0), min(r.y0, d->y0), max(r.x1, d->x1), max(r.y1, d->y1) };
			*d = dirty[--ndirty];
			i = -1;
		}
	}
	dirty[ndirty++] = r;
}
static void shade(int x, int y, int w, int h, px c, int t) /* blend a rectangle */
{
	int x1 = min(x + w, clip.x1), y1 = min(y + h, clip.y1);
	x = max(x, clip.x0);
	for (y = max(y, clip.y0); y < y1; y++)
		for (int i = x; i < x1; i++)
			back[y * W + i] = t == 256 ? c : mix(back[y * W + i], c, t);
}
static void fill(int x, int y, int w, int h, px c) { shade(x, y, w, h, c, 256); }
static void glyph(int x, int y, int g, px c, int scale)
{
	if (x >= clip.x1 || y >= clip.y1 || x + 8 * scale <= clip.x0 || y + 16 * scale <= clip.y0)
		return;
	for (int j = 0; j < 16; j++)
		for (int i = 0, b = font_bits[g][j]; b; i++, b = b << 1 & 255)
			if (b & 128) {
				if (scale > 1)
					fill(x + i * scale, y + j * scale, scale, scale, c);
				else if (x + i >= clip.x0 && x + i < clip.x1 && y + j >= clip.y0 && y + j < clip.y1)
					back[(y + j) * W + x + i] = c;
			}
}
static int find(uint32_t code) /* glyph number of a character */
{
	if (code >= 32 && code < 127)
		return code - 32;
	for (int i = 95; i < NGLYPH; i++)
		if (font_code[i] == code)
			return i;
	return '?' - 32;
}
static int text(int x, int y, const char *s, int most, px c) /* at most `most` characters; returns the end */
{
	for (; *s && most > 0; s++, most--, x += GLYPHW)
		glyph(x, y, find((uint8_t)*s), c, 1);
	return x;
}
/* A filled rectangle with smooth round corners; `corners` bit 0 top, bit 1 bottom. */
static void box(int x, int y, int w, int h, int r, int corners, px c, int t)
{
	for (int j = 0; j < r; j++) {
		int part = j < r ? 1 : 0;
		for (int b = 0; b < 2; b++) {
			int yy = b ? y + h - 1 - j : y + j;
			if (yy < clip.y0 || yy >= clip.y1)
				continue;
			if (!(corners >> b & 1) || !part) {
				shade(x, yy, w, 1, c, t);
				continue;
			}
			for (int i = 0; i < r; i++) { /* 4 x 4 samples per pixel */
				int in = 0;
				for (int k = 0; k < 16; k++) {
					int dx = 8 * r - (8 * i + 1 + k % 4 * 2), dy = 8 * r - (8 * j + 1 + k / 4 * 2);
					in += dx * dx + dy * dy <= 64 * r * r;
				}
				if (in) {
					shade(x + i, yy, 1, 1, c, t * in / 16);
					shade(x + w - 1 - i, yy, 1, 1, c, t * in / 16);
				}
			}
			shade(x + r, yy, w - 2 * r, 1, c, t);
		}
	}
	shade(x, y + r, w, h - 2 * r, c, t);
}
static void icon(int x, int y, const uint16_t *b, px c)
{
	for (int j = 0; j < 16; j++)
		for (int i = 0; i < 16; i++)
			if (b[j] >> (15 - i) & 1)
				fill(x + i, y + j, 1, 1, c);
}
static const uint16_t i_term[16] = { 0, 0x7ffe, 0x8001, 0x8001, 0x8001, 0x9001, 0x8801, 0x8401, 0x8801, 0x9001, 0x80f1, 0x8001, 0x8001, 0x7ffe, 0, 0 },
	i_files[16] = { 0, 0, 0x3c00, 0x4200, 0x81fe, 0x8001, 0x8001, 0xffff, 0x8001, 0x8001, 0x8001, 0x8001, 0x8001, 0x7ffe, 0, 0 },
	i_mon[16] = { 0, 0x8000, 0x8000, 0x8008, 0x8008, 0x8014, 0x8214, 0x8222, 0x8522, 0x8542, 0x88c0, 0x8880, 0x9000, 0x8000, 0xffff, 0 },
	i_loud[16] = { 0, 0x0100, 0x0308, 0x0504, 0x0922, 0xf112, 0x8152, 0x8152, 0x8152, 0x8152, 0xf112, 0x0922, 0x0504, 0x0308, 0x0100, 0 },
	i_mute[16] = { 0, 0x0100, 0x0300, 0x0500, 0x0900, 0xf111, 0x810a, 0x8104, 0x8104, 0x810a, 0xf111, 0x0900, 0x0500, 0x0300, 0x0100, 0 },
	i_power[16] = { 0, 0x0180, 0x0180, 0x1998, 0x318c, 0x6186, 0x6186, 0xc183, 0xc003, 0xc003, 0xc003, 0x6006, 0x6006, 0x300c, 0x1ff8, 0x07e0 },
	i_dir[16] = { 0, 0, 0x7800, 0xfc00, 0xfffe, 0xfffe, 0xfffe, 0xfffe, 0xfffe, 0xfffe, 0xfffe, 0xfffe, 0xfffe, 0, 0, 0 },
	i_doc[16] = { 0, 0x3fc0, 0x2060, 0x2050, 0x2078, 0x2008, 0x2fe8, 0x2008, 0x2fe8, 0x2008, 0x2fe8, 0x2008, 0x2008, 0x3ff8, 0, 0 };
static const uint16_t cur_in[19] = { 0, 0x4000, 0x6000, 0x7000, 0x7800, 0x7c00, 0x7e00, 0x7f00, 0x7f80, 0x7fc0, 0x7e00, 0x6600, 0x4300, 0x0300, 0x0180, 0x0180, 0, 0, 0 },
	cur_out[19] = { 0xc000, 0xa000, 0x9000, 0x8800, 0x8400, 0x8200, 0x8100, 0x8080, 0x8040, 0x8020, 0x81f0, 0x9900, 0xac80, 0xcc80, 0x0640, 0x0640, 0x0380, 0, 0 };

static double wave(double x) /* sine of x turns */
{
	x -= (long)x;
	x = (x > 0.75 ? x - 1 : x > 0.25 ? 0.5 - x : x) * 6.283185307179586;
	double y = x * x;
	return x * (1 - y / 6 * (1 - y / 20 * (1 - y / 42)));
}
static void wallpaper(void) /* dusk with the eight-petalled flower of Sanguinaria */
{
	uint32_t rnd = 1;
	for (int y = 0; y < H; y++) {
		px c0 = mix(0x17131d, 0x47182a, y * 256 / H);
		for (int x = 0; x < W; x++) {
			rnd = rnd * 1103515245 + 12345; /* a little noise hides the steps of the gradient */
			paper[y * W + x] = c0 + (rnd >> 28 & 1) * 0x010101;
		}
	}
	int R = min(W, H) * 2 / 5, cx = W - R * 9 / 10, cy = H - R - DOCK / 2;
	for (int p = 0; p < 9; p++) { /* eight petals, then the centre */
		double s = wave(p / 8.0 + 0.03), c = wave(p / 8.0 + 0.28), len = p & 1 ? 0.86 : 1;
		int m = p == 8 ? R / 6 : R;
		for (int y = max(cy - m, 0); y < min(cy + m, H); y++)
			for (int x = max(cx - m, 0); x < min(cx + m, W); x++) {
				double dx = (double)(x - cx) / R, dy = (double)(y - cy) / R;
				double u = (dx * c + dy * s - 0.54 * len) / (0.44 * len), v = (dy * c - dx * s) / 0.165, d = 1 - u * u - v * v;
				if (p == 8)
					d = (dx * dx + dy * dy < 0.0225) * (0.6 + 0.4 * ((x ^ y) & 2));
				if (d > 0)
					paper[y * W + x] = mix(paper[y * W + x], p == 8 ? GOLD : 0xf4ece6, p == 8 ? 90 * d : min(d * 900, 26 + 22 * d));
			}
	}
}

/* ---- terminal emulator ---- */

enum { BOLD = 1, UNDER = 2, INVERSE = 4, FGSET = 8, BGSET = 16, BACKLOG = 400 };
struct cell { uint8_t g, fg, bg, at; };
struct term {
	int fd, pid, cols, rows, x, y, sx, sy, top, bot, state, np, par[8], hide, back, nlog, wrap, u8, un, alt, sel;
	struct cell pen, *c, *save, *log; /* the log is a ring of lines that scrolled away */
	int d0, d1; /* changed rows */
};
static px colour(int n, px def, int set)
{
	static const px ansi[16] = { 0x2a2730, 0xe0526a, 0x7fb069, 0xe0a83c, 0x6b9ac4, 0xb57ab8, 0x62b5a9, 0xd8d2cb,
		0x6a6372, 0xff7d90, 0xa3d08b, 0xf5c869, 0x92bce0, 0xd6a0d8, 0x8bd8cc, 0xffffff };
	if (!set)
		return def;
	if (n < 16)
		return ansi[n];
	if (n >= 232)
		return (8 + (n - 232) * 10) * 0x010101;
	n -= 16;
	return (n / 36 ? n / 36 * 40 + 55 : 0) << 16 | (n / 6 % 6 ? n / 6 % 6 * 40 + 55 : 0) << 8 | (n % 6 ? n % 6 * 40 + 55 : 0);
}
static void touch(struct term *t, int a, int b) { t->d0 = min(t->d0, a), t->d1 = max(t->d1, b + 1); }
static void blank(struct term *t, int y, int x0, int x1)
{
	struct cell e = t->pen;
	e.g = 0, e.at &= BGSET;
	for (int x = x0; x < x1; x++)
		t->c[y * t->cols + x] = e;
	touch(t, y, y);
}
static void scroll(struct term *t, int top, int bot, int n) /* n > 0: up */
{
	int w = t->cols * sizeof(struct cell), k = min(n < 0 ? -n : n, bot - top);
	if (n > 0) {
		if (!top && !t->alt)
			for (int i = 0; i < k; i++)
				memcpy(t->log + t->nlog++ % BACKLOG * t->cols, t->c + i * t->cols, w);
		memmove(t->c + top * t->cols, t->c + (top + k) * t->cols, (bot - top - k) * w);
	} else
		memmove(t->c + (top + k) * t->cols, t->c + top * t->cols, (bot - top - k) * w);
	for (int i = 0; i < k; i++)
		blank(t, n > 0 ? bot - 1 - i : top + i, 0, t->cols);
	touch(t, top, bot - 1);
}
static void down(struct term *t)
{
	if (t->y == t->bot - 1)
		scroll(t, t->top, t->bot, 1);
	else if (t->y < t->rows - 1)
		t->y++;
}
static void put(struct term *t, uint32_t code)
{
	if (t->wrap)
		t->x = 0, t->wrap = 0, down(t);
	t->pen.g = find(code);
	t->c[t->y * t->cols + t->x] = t->pen;
	if (t->x == t->cols - 1)
		t->wrap = 1;
	else
		t->x++;
}
static void sgr(struct term *t)
{
	for (int i = 0; i < max(t->np, 1); i++) {
		int p = t->par[i];
		struct cell *c = &t->pen;
		if (p == 0)
			c->at = 0;
		else if (p == 1)
			c->at |= BOLD;
		else if (p == 4)
			c->at |= UNDER;
		else if (p == 7)
			c->at |= INVERSE;
		else if (p == 22 || p == 24 || p == 27)
			c->at &= p == 22 ? ~BOLD : p == 24 ? ~UNDER : ~INVERSE;
		else if (p >= 30 && p < 38 || p >= 90 && p < 98)
			c->fg = p < 90 ? p - 30 : p - 82, c->at |= FGSET;
		else if (p >= 40 && p < 48 || p >= 100 && p < 108)
			c->bg = p < 100 ? p - 40 : p - 92, c->at |= BGSET;
		else if (p == 39 || p == 49)
			c->at &= p == 39 ? ~FGSET : ~BGSET;
		else if ((p == 38 || p == 48) && i + 2 < t->np && t->par[i + 1] == 5) {
			*(p == 38 ? &c->fg : &c->bg) = t->par[i + 2], c->at |= p == 38 ? FGSET : BGSET;
			i += 2;
		} else if ((p == 38 || p == 48) && i + 4 < t->np && t->par[i + 1] == 2) { /* true colour: nearest cube entry */
			int v = 16 + t->par[i + 2] * 6 / 256 * 36 + t->par[i + 3] * 6 / 256 * 6 + t->par[i + 4] * 6 / 256;
			*(p == 38 ? &c->fg : &c->bg) = v, c->at |= p == 38 ? FGSET : BGSET;
			i += 4;
		}
	}
}
static void csi(struct term *t, int c, int priv)
{
	int a = t->par[0], n = max(a, 1), last = t->rows - 1;
	touch(t, t->y, t->y);
	switch (c) {
	case 'A': t->y = max(t->y - n, t->y >= t->top ? t->top : 0); break;
	case 'B': case 'e': t->y = min(t->y + n, t->y < t->bot ? t->bot - 1 : last); break;
	case 'C': case 'a': t->x = min(t->x + n, t->cols - 1); break;
	case 'D': t->x = max(t->x - n, 0); break;
	case 'E': t->y = min(t->y + n, last), t->x = 0; break;
	case 'F': t->y = max(t->y - n, 0), t->x = 0; break;
	case 'G': case '`': t->x = min(n, t->cols) - 1; break;
	case 'd': t->y = min(n, t->rows) - 1; break;
	case 'H': case 'f': t->y = min(n, t->rows) - 1, t->x = min(max(t->par[1], 1), t->cols) - 1; break;
	case 'J':
		if (a == 0)
			blank(t, t->y, t->x, t->cols);
		if (a == 1)
			blank(t, t->y, 0, t->x + 1);
		for (int y = a == 0 ? t->y + 1 : 0; y < (a == 1 ? t->y : t->rows); y++)
			blank(t, y, 0, t->cols);
		break;
	case 'K': blank(t, t->y, a ? 0 : t->x, a == 1 ? t->x + 1 : t->cols); break;
	case 'L': case 'M':
		if (t->y >= t->top && t->y < t->bot) {
			int keep = t->alt;
			t->alt = 1; /* lines deleted here are not history */
			scroll(t, t->y, t->bot, c == 'M' ? n : -n);
			t->alt = keep;
		}
		break;
	case 'P': case '@': {
		struct cell *l = t->c + t->y * t->cols;
		int k = min(n, t->cols - t->x), m = t->cols - t->x - k;
		memmove(l + t->x + (c == '@' ? k : 0), l + t->x + (c == 'P' ? k : 0), m * sizeof *l);
		blank(t, t->y, c == 'P' ? t->cols - k : t->x, c == 'P' ? t->cols : t->x + k);
		break;
	}
	case 'X': blank(t, t->y, t->x, min(t->x + n, t->cols)); break;
	case 'S': scroll(t, t->top, t->bot, n); break;
	case 'T': scroll(t, t->top, t->bot, -n); break;
	case 'm': sgr(t); break;
	case 'r':
		t->top = min(n, t->rows) - 1, t->bot = t->par[1] ? min(t->par[1], t->rows) : t->rows;
		if (t->bot <= t->top)
			t->top = 0, t->bot = t->rows;
		t->x = t->y = 0;
		break;
	case 's': t->sx = t->x, t->sy = t->y; break;
	case 'u': t->x = min(t->sx, t->cols - 1), t->y = min(t->sy, last); break;
	case 'n':
		if (a == 6)
			dprintf(t->fd, "\033[%d;%dR", t->y + 1, t->x + 1);
		break;
	case 'c': write(t->fd, "\033[?6c", 5); break;
	case 'h': case 'l':
		if (priv && a == 25)
			t->hide = c == 'l';
		if (priv && (a == 1049 || a == 47) && t->alt != (c == 'h')) { /* the second screen of full-screen programs */
			size_t sz = t->cols * t->rows * sizeof(struct cell);
			t->alt = c == 'h';
			if (t->alt) {
				t->sx = t->x, t->sy = t->y;
				memcpy(t->save, t->c, sz);
				for (int y = 0; y < t->rows; y++)
					blank(t, y, 0, t->cols);
			} else {
				memcpy(t->c, t->save, sz);
				t->x = min(t->sx, t->cols - 1), t->y = min(t->sy, last);
			}
			touch(t, 0, last);
		}
	}
	if (!strchr("m", c))
		t->wrap = 0;
}
static void feed(struct term *t, const uint8_t *s, int n)
{
	touch(t, t->y, t->y);
	if (t->back)
		t->back = 0, touch(t, 0, t->rows - 1);
	for (; n--; s++) {
		int c = *s;
		if (t->state == 3) { /* OSC: ignored up to BEL or ESC \ */
			if (c == 7 || c == 27)
				t->state = c == 27;
			continue;
		}
		if (c == 27) {
			t->state = 1;
			continue;
		}
		if (c < 32) {
			if (c == '\r')
				t->x = t->wrap = 0;
			if (c == '\n' || c == 11 || c == 12)
				touch(t, t->y, t->y), down(t), t->wrap = 0;
			if (c == '\b' && t->x)
				t->x -= !t->wrap, t->wrap = 0;
			if (c == '\t')
				t->x = min((t->x + 8) & ~7, t->cols - 1);
			touch(t, t->y, t->y);
			continue;
		}
		if (t->state == 0) {
			if (c >= 0x80) { /* UTF-8 */
				if (c >= 0xc0)
					t->un = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1, t->u8 = c & (0x3f >> t->un);
				else if (t->un && (t->u8 = t->u8 << 6 | (c & 63), !--t->un))
					put(t, t->u8);
			} else if (c != 127)
				t->un = 0, put(t, c);
			touch(t, t->y, t->y);
			continue;
		}
		if (t->state == 1) {
			t->state = 0;
			if (c == '[')
				t->state = 2, t->np = 0, memset(t->par, 0, sizeof t->par);
			else if (c == ']')
				t->state = 3;
			else if (c == '(' || c == ')' || c == '#')
				t->state = 5;
			else if (c == '7')
				t->sx = t->x, t->sy = t->y;
			else if (c == '8')
				t->x = min(t->sx, t->cols - 1), t->y = min(t->sy, t->rows - 1);
			else if (c == 'D' || c == 'E')
				down(t), t->x = c == 'E' ? 0 : t->x;
			else if (c == 'M') {
				if (t->y == t->top)
					scroll(t, t->top, t->bot, -1);
				else if (t->y)
					t->y--;
			} else if (c == 'c') {
				t->pen.at = t->x = t->y = t->top = t->hide = 0, t->bot = t->rows;
				for (int y = 0; y < t->rows; y++)
					blank(t, y, 0, t->cols);
			}
			touch(t, t->y, t->y);
			continue;
		}
		if (t->state == 5) {
			t->state = 0;
			continue;
		}
		if (c >= '0' && c <= '9') {
			t->np = max(t->np, 1);
			t->par[t->np - 1] = min(t->par[t->np - 1] * 10 + c - '0', 9999);
		} else if (c == ';' || c == ':')
			t->np = min(max(t->np, 1) + 1, 8);
		else if (c == '?' || c == '>' || c == '=')
			t->state = 4;
		else if (c >= 64) {
			csi(t, c, t->state == 4);
			t->state = 0;
			touch(t, t->y, t->y);
		}
	}
}
static int term_size(struct term *t, int cols, int rows) /* (re)allocate, keeping the lower left part */
{
	struct cell *c = calloc(cols * rows, sizeof *c), *s = calloc(cols * rows, sizeof *c), *l = calloc(cols * BACKLOG, sizeof *c);
	struct winsize ws = { rows, cols, cols * GLYPHW, rows * GLYPHH };
	if (!c || !s || !l)
		return free(c), free(s), free(l), 0;
	int cut = t->c ? max(t->y + 1 - rows, 0) : 0;
	if (t->c)
		for (int y = 0; y < min(rows, t->rows - cut); y++)
			memcpy(c + y * cols, t->c + (y + cut) * t->cols, min(cols, t->cols) * sizeof *c);
	free(t->c), free(t->save), free(t->log);
	t->c = c, t->save = s, t->log = l;
	t->nlog = t->back = t->top = t->wrap = 0;
	t->cols = cols, t->rows = t->bot = rows;
	t->x = min(t->x, cols - 1), t->y = min(t->y - cut, rows - 1);
	touch(t, 0, rows - 1);
	ioctl(t->fd, TIOCSWINSZ, &ws);
	return 1;
}
static int term_open(struct term *t, int cols, int rows)
{
	char pts[16];
	int n;
	if ((t->fd = open("/dev/ptmx", O_RDWR | O_NONBLOCK | O_CLOEXEC)) < 0)
		return 0;
	ioctl(t->fd, TIOCGPTN, &n);
	snprintf(pts, sizeof pts, "/dev/pts/%d", n);
	if (!term_size(t, cols, rows) || (t->pid = fork()) < 0) {
		close(t->fd);
		return 0;
	}
	if (t->pid == 0) {
		char *argv[] = { "sh", 0 }, *env[] = { "TERM=xterm-256color", "HOME=/data", "PATH=/bin", 0 };
		setpgid(0, 0);
		int s = open(pts, O_RDWR);
		ioctl(s, TIOCSCTTY, 0);
		for (int i = 0; i < 3; i++)
			dup2(s, i);
		if (s > 2)
			close(s);
		execve("/bin/sh", argv, env);
		_exit(127);
	}
	return 1;
}

/* ---- windows ---- */

enum { TERM = 1, FILES, MONITOR, POWER };
struct ent { char name[60]; uint8_t dir; uint64_t size; };
struct files { char path[200], note[80]; int n, sel, top, len, bin; struct ent e[256]; char view[6000]; };
struct win { int kind, x, y, w, h; struct term *t; struct files *f; };
static struct win pool[NWIN], *order[NWIN]; /* order: back to front */
static int nwin;
static struct win *held; /* what the mouse button is doing: */
static struct audioctl snd;
static struct sysinfo now, before;
static int cpu[120], mem[120], ncpu;

static struct win *top(void) { return nwin ? order[nwin - 1] : 0; }
static void damage_win(struct win *w) { damage(w->x - EDGE, w->y - EDGE, w->w + 2 * EDGE, w->h + BAR + 2 * EDGE); }
static void damage_in(struct win *w, int x, int y, int cw, int ch) { damage(w->x + x, w->y + BAR + y, cw, ch); }
static void raise_win(struct win *w)
{
	int i = 0;
	if (top())
		damage_win(top());
	while (order[i] != w)
		i++;
	for (; i < nwin - 1; i++)
		order[i] = order[i + 1];
	order[nwin - 1] = w;
	damage_win(w);
}
static void close_win(struct win *w)
{
	damage_win(w);
	raise_win(w);
	nwin--;
	if (w->t) {
		close(w->t->fd); /* hangs up the shell */
		free(w->t->c), free(w->t->save), free(w->t->log), free(w->t);
	}
	free(w->f);
	if (held == w)
		held = 0;
	w->kind = 0;
	if (top())
		damage_win(top());
}

static void list(struct files *f)
{
	static struct dirent d[64];
	int fd = open(f->path, O_RDONLY | O_DIRECTORY);
	f->n = f->sel = f->top = f->len = 0;
	f->note[0] = 0;
	if (strcmp(f->path, "/"))
		f->e[f->n++] = (struct ent){ "..", 1, 0 };
	if (fd < 0) {
		snprintf(f->note, sizeof f->note, "%s", strerror(errno));
		return;
	}
	for (ssize_t n; (n = readdir(fd, d, sizeof d)) > 0;)
		for (int i = 0; i < n / (int)sizeof *d && f->n < 256; i++) {
			struct ent e = { .dir = d[i].kind == S_IFDIR };
			struct stat st;
			char p[270];
			if (d[i].name[0] == '.' && (!d[i].name[1] || d[i].name[1] == '.' && !d[i].name[2]))
				continue;
			snprintf(e.name, sizeof e.name, "%.*s", d[i].len, d[i].name);
			snprintf(p, sizeof p, "%s/%s", f->path, e.name);
			if (!e.dir && stat(p, &st) == 0)
				e.size = st.size;
			int j = f->n++; /* keep the list sorted: directories first */
			for (; j > 0 && (f->e[j - 1].dir < e.dir || f->e[j - 1].dir == e.dir && strcmp(f->e[j - 1].name, e.name) > 0) && strcmp(f->e[j - 1].name, ".."); j--)
				f->e[j] = f->e[j - 1];
			f->e[j] = e;
		}
	close(fd);
}
static void preview(struct files *f)
{
	struct ent *e = &f->e[f->sel];
	char p[270];
	int fd;
	f->len = f->bin = 0;
	f->note[0] = 0;
	if (f->sel >= f->n || e->dir)
		return;
	snprintf(p, sizeof p, "%s/%s", f->path, e->name);
	struct stat st;
	if (stat(p, &st) == 0 && st.mode >> 12 != S_IFREG) {
		snprintf(f->note, sizeof f->note, "device");
		return;
	}
	if ((fd = open(p, O_RDONLY)) < 0 || (f->len = read(fd, f->view, sizeof f->view)) < 0)
		snprintf(f->note, sizeof f->note, "%s", strerror(errno)), f->len = 0;
	close(fd);
	for (int i = 0; i < f->len; i++)
		f->bin |= (uint8_t)f->view[i] < 32 && !strchr("\n\r\t\033", f->view[i]);
}
static void enter(struct files *f) /* open the selected directory */
{
	struct ent *e = &f->e[f->sel];
	if (f->sel >= f->n || !e->dir)
		return;
	if (!strcmp(e->name, "..")) {
		char *s = strrchr(f->path, '/');
		s[s == f->path] = 0;
	} else if (strlen(f->path) + strlen(e->name) + 2 < sizeof f->path)
		snprintf(f->path + strlen(f->path), sizeof f->path - strlen(f->path), "%s%s", f->path[1] ? "/" : "", e->name);
	list(f);
}

static struct win *open_win(int kind)
{
	static int step;
	struct win *w = 0;
	for (int i = 0; i < NWIN; i++) {
		if (pool[i].kind == kind && kind >= MONITOR) { /* one is enough */
			raise_win(&pool[i]);
			return &pool[i];
		}
		if (!pool[i].kind)
			w = &pool[i];
	}
	if (!w)
		return 0;
	static const int size[][2] = { { 0, 0 }, { 80 * GLYPHW + 16, 24 * GLYPHH + 16 }, { 720, 420 }, { 380, 420 }, { 320, 130 } };
	*w = (struct win){ .kind = kind, .w = min(size[kind][0], W - 20), .h = min(size[kind][1], H - DOCK - BAR - 40) };
	w->x = max((W - w->w) / 3 - 100 + step % 6 * 36, 10), w->y = max((H - DOCK - w->h) / 4 - 40 + step % 6 * 30, 10);
	if (kind == POWER)
		w->x = (W - w->w) / 2, w->y = (H - w->h) / 3;
	if (kind == MONITOR)
		w->x = W - w->w - 40, w->y = 40;
	step++;
	if (kind == TERM && !((w->t = calloc(1, sizeof *w->t)) && term_open(w->t, (w->w - 16) / GLYPHW, (w->h - 16) / GLYPHH))) {
		free(w->t);
		w->kind = 0;
		return 0;
	}
	if (kind == FILES) {
		if (!(w->f = calloc(1, sizeof *w->f)))
			return w->kind = 0, (struct win *)0;
		w->f->path[0] = '/';
		list(w->f);
	}
	if (top())
		damage_win(top());
	order[nwin++] = w;
	damage_win(w);
	return w;
}

/* ---- drawing the windows; (x, y) is the corner of the content ---- */

static void draw_term(struct win *w, int x, int y, int focus)
{
	struct term *t = w->t;
	fill(x, y, w->w, w->h, 0x141217);
	x += 8, y += 8;
	for (int r = max((clip.y0 - y) / GLYPHH, 0); r < t->rows && y + r * GLYPHH < clip.y1; r++) {
		int line = r - t->back; /* negative: from the log */
		struct cell *l = line >= 0 ? t->c + line * t->cols : t->log + (t->nlog + line) % BACKLOG * t->cols;
		for (int c = max((clip.x0 - x) / GLYPHW, 0); c < t->cols && x + c * GLYPHW < clip.x1; c++) {
			struct cell e = l[c];
			px f = colour(e.at & BOLD && e.fg < 8 ? e.fg + 8 : e.fg, e.at & BOLD ? 0xffffff : 0xd8d2cb, e.at & FGSET), b = colour(e.bg, 0x141217, e.at & BGSET);
			if (e.at & INVERSE) {
				px s = f;
				f = b, b = s;
			}
			if (!t->hide && line == t->y && c == t->x) {
				if (focus)
					f = 0x141217, b = GOLD;
				else
					fill(x + c * GLYPHW, y + r * GLYPHH + 14, GLYPHW, 2, GOLD);
			}
			if (b != 0x141217)
				fill(x + c * GLYPHW, y + r * GLYPHH, GLYPHW, GLYPHH, b);
			if (e.g)
				glyph(x + c * GLYPHW, y + r * GLYPHH, e.g, f, 1);
			if (e.at & UNDER)
				fill(x + c * GLYPHW, y + r * GLYPHH + 14, GLYPHW, 1, f);
		}
	}
	if (t->back)
		fill(x + t->cols * GLYPHW + 3, y + (w->h - 16) * (min(t->nlog, BACKLOG) - t->back) / (min(t->nlog, BACKLOG) + t->rows), 3, 24, DIM);
}
static void human(char *b, int n, uint64_t v)
{
	const char *u = "BKMGT";
	while (v >= 10000 && u[1])
		v = (v + 512) / 1024, u++;
	snprintf(b, n, "%lu %c", v, *u);
}
enum { ROW = 20 };
static int rows_of(struct win *w) { return (w->h - 36) / ROW; }
static void draw_files(struct win *w, int x, int y, int focus)
{
	struct files *f = w->f;
	int half = w->w * 2 / 5;
	fill(x, y, w->w, w->h, WINDOW);
	fill(x, y, w->w, 32, FIELD);
	text(x + 12, y + 8, f->path, (w->w - 24) / GLYPHW, INK);
	fill(x + half, y + 32, 1, w->h - 32, LINE);
	for (int i = f->top; i < f->n && i < f->top + rows_of(w); i++) {
		int ry = y + 36 + (i - f->top) * ROW;
		char b[16];
		if (i == f->sel)
			fill(x + 4, ry, half - 8, ROW, focus ? ACCENT : LINE);
		icon(x + 10, ry + 2, f->e[i].dir ? i_dir : i_doc, f->e[i].dir ? GOLD : DIM);
		human(b, sizeof b, f->e[i].size);
		int sw = f->e[i].dir ? 0 : (int)strlen(b) * GLYPHW + 12;
		text(x + 32, ry + 2, f->e[i].name, (half - 40 - sw) / GLYPHW, INK);
		if (sw)
			text(x + half - sw, ry + 2, b, 16, i == f->sel ? INK : DIM);
	}
	int px0 = x + half + 12, py = y + 42, cols = (w->w - half - 20) / GLYPHW, line = 0, col = 0, lines = (w->h - 50) / GLYPHH;
	if (f->note[0] || !f->len) {
		const char *s = f->note[0] ? f->note : f->sel < f->n && f->e[f->sel].dir ? "Double-click or Enter to open" : f->sel < f->n && f->e[f->sel].name[0] ? "Select a file to preview it" : "Empty";
		text(px0, py, s, cols, DIM);
	} else if (f->bin)
		for (; line < lines && line * 8 < f->len; line++) { /* hexadecimal */
			char b[16];
			snprintf(b, sizeof b, "%04x", line * 8);
			text(px0, py + line * GLYPHH, b, cols, DIM);
			for (int i = 0; i < 8 && line * 8 + i < f->len; i++) {
				snprintf(b, sizeof b, "%02x", (uint8_t)f->view[line * 8 + i]);
				if (6 + i * 3 + 2 <= cols)
					text(px0 + (6 + i * 3) * GLYPHW, py + line * GLYPHH, b, 2, INK);
			}
		}
	else
		for (int i = 0; i < f->len && line < lines; i++) {
			int c = (uint8_t)f->view[i];
			if (c == '\n' || col >= cols)
				line++, col = 0;
			if (c == '\t')
				col = (col + 8) & ~7;
			else if (c >= 32 && line < lines)
				glyph(px0 + col++ * GLYPHW, py + line * GLYPHH, find(c), INK, 1);
		}
}
static void graph(int x, int y, int w, const int *v, px c)
{
	fill(x, y, w, 60, FIELD);
	for (int i = 0; i < w / 3 && i < min(ncpu, 120); i++) {
		int h = v[(ncpu - 1 - i) % 120] * 60 / 100;
		fill(x + w - 3 - i * 3, y + 60 - max(h, 1), 2, max(h, 1), c);
	}
}
static void draw_monitor(struct win *w, int x, int y, int focus)
{
	char b[80], u[16], t[16];
	long s = now.uptime / 1000000000;
	fill(x, y, w->w, w->h, WINDOW);
	x += 16;
	int in = w->w - 32, last = ncpu ? (ncpu - 1) % 120 : 0;
	snprintf(b, sizeof b, "Processor %d%%", cpu[last]);
	text(x, y + 14, b, 40, INK);
	graph(x, y + 34, in, cpu, ACCENT);
	human(u, sizeof u, now.used), human(t, sizeof t, now.ram);
	snprintf(b, sizeof b, "Memory    %s of %s", u, t);
	text(x, y + 106, b, 40, INK);
	graph(x, y + 126, in, mem, GOLD);
	snprintf(b, sizeof b, "Uptime    %ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
	text(x, y + 202, b, 40, INK);
	snprintf(b, sizeof b, "Processes %lu", now.procs);
	text(x, y + 224, b, 40, INK);
	struct netif n;
	int fd = socket(AF_INET, SOCK_DGRAM, 0);
	if (fd >= 0 && ioctl(fd, NETGET, &n) == 0 && n.kind)
		snprintf(b, sizeof b, "Network   %s", n.ip ? ip_str(n.ip, t) : n.link ? "no address" : "no link");
	else
		snprintf(b, sizeof b, "Network   none");
	close(fd);
	text(x, y + 246, b, 40, INK);
	snprintf(b, sizeof b, "Volume    %u%%%s", snd.master * 100 / 256, snd.mute ? ", muted" : snd.kind ? "" : ", no sound card");
	text(x, y + 280, b, 40, INK);
	box(x, y + 310, in, 8, 4, 3, FIELD, 256); /* slider */
	box(x, y + 310, max(in * (int)snd.master / 256, 8), 8, 4, 3, snd.mute ? DIM : ACCENT, 256);
	box(x + (in - 16) * (int)snd.master / 256, y + 306, 16, 16, 8, 3, INK, 256);
	box(x, y + 344, 120, 32, 8, 3, FIELD, 256);
	text(x + 60 - (snd.mute ? 6 : 4) * GLYPHW / 2, y + 352, snd.mute ? "Unmute" : "Mute", 8, INK);
	box(x + 132, y + 344, 120, 32, 8, 3, FIELD, 256);
	text(x + 132 + 24, y + 352, "Test tone", 9, INK);
}
static void draw_power(struct win *w, int x, int y, int focus)
{
	static const char *l[] = { "Shut down", "Restart" };
	fill(x, y, w->w, w->h, WINDOW);
	text(x + 20, y + 20, "End this session?", 40, INK);
	for (int i = 0; i < 2; i++) {
		box(x + 20 + i * 146, y + 66, 134, 40, 8, 3, i ? FIELD : ACCENT, 256);
		text(x + 20 + i * 146 + 67 - strlen(l[i]) * 4, y + 78, l[i], 12, INK);
	}
}
static void draw_win(struct win *w)
{
	static const char *name[] = { "", "Terminal", "Files", "System monitor", "Power" };
	int x = w->x, y = w->y, focus = w == top(), h = w->h + BAR;
	if (x - EDGE >= clip.x1 || y - EDGE >= clip.y1 || x + w->w + EDGE <= clip.x0 || y + h + EDGE <= clip.y0)
		return;
	for (int i = EDGE; i > 0; i -= 2) /* a soft shadow */
		box(x - i, y - i + 4, w->w + 2 * i, h + 2 * i - 4, i + 6, 3, 0, focus ? 22 : 12);
	box(x - 1, y - 1, w->w + 2, h + 2, 9, 1, LINE, 256);
	box(x, y, w->w, BAR, 8, 1, focus ? TITLE : TITLE_OFF, 256);
	text(x + 12, y + 6, name[w->kind], 40, focus ? INK : DIM);
	if (w->kind == FILES)
		text(x + 12 + 7 * GLYPHW, y + 6, w->f->path, (w->w - 110) / GLYPHW, DIM);
	int cx = x + w->w - 22, cy = y + 7;
	box(cx, cy, 14, 14, 7, 3, focus ? ACCENT : LINE, 256);
	if (w->kind == TERM)
		draw_term(w, x, y + BAR, focus);
	if (w->kind == FILES)
		draw_files(w, x, y + BAR, focus);
	if (w->kind == MONITOR)
		draw_monitor(w, x, y + BAR, focus);
	if (w->kind == POWER)
		draw_power(w, x, y + BAR, focus);
	if (w->kind <= FILES)
		for (int i = 0; i < 3; i++) /* the resize grip */
			for (int j = 0; j <= i; j++)
				fill(x + w->w - 5 - j * 4, y + h - 13 + i * 4, 2, 2, DIM);
}

/* The dock: launch buttons, volume, clock and power. */
enum { DW = 520, NBTN = 5 };
static const int btn_x[NBTN][2] = { { 8, 112 }, { 124, 88 }, { 216, 104 }, { 334, 40 }, { 472, 40 } };
static int dock_x(void) { return (W - DW) / 2; }
static int dock_y(void) { return H - DOCK - 8; }
static void draw_dock(void)
{
	static const char *label[] = { "Terminal", "Files", "Monitor" };
	static const uint16_t *pic[] = { i_term, i_files, i_mon };
	int x = dock_x(), y = dock_y();
	if (y >= clip.y1 || y + DOCK <= clip.y0 || x >= clip.x1 || x + DW <= clip.x0)
		return;
	box(x, y, DW, DOCK, 14, 3, 0x131016, 215);
	for (int i = 0; i < NBTN; i++) {
		int bx = x + btn_x[i][0], hot = mx >= bx && mx < bx + btn_x[i][1] && my >= y + 6 && my < y + DOCK - 6;
		if (hot)
			box(bx, y + 6, btn_x[i][1], DOCK - 12, 9, 3, 0xffffff, 28);
		if (i < 3) {
			icon(bx + 10, y + 16, pic[i], GOLD);
			text(bx + 34, y + 16, label[i], 10, INK);
		}
	}
	fill(x + 326, y + 12, 1, DOCK - 24, LINE);
	icon(x + 346, y + 16, snd.mute || !snd.master ? i_mute : i_loud, snd.mute ? DIM : INK);
	icon(x + 484, y + 16, i_power, INK);
	char b[16];
	long t = unixtime();
	if (!t)
		t = now.uptime / 1000000000;
	snprintf(b, sizeof b, "%02ld:%02ld", t / 3600 % 24, t / 60 % 60);
	text(x + 402, y + 16, b, 8, INK);
}

static void paint(void)
{
	if (away)
		ndirty = 0;
	for (int i = 0; i < ndirty; i++) {
		clip = dirty[i];
		int n = (clip.x1 - clip.x0) * sizeof(px);
		for (int y = clip.y0; y < clip.y1; y++)
			memcpy(back + y * W + clip.x0, paper + y * W + clip.x0, n);
		for (int j = 0; j < nwin; j++)
			draw_win(order[j]);
		draw_dock();
		for (int j = 0; j < 19; j++)
			for (int k = 0; k < 16; k++)
				if ((cur_in[j] | cur_out[j]) >> (15 - k) & 1)
					fill(mx + k, my + j, 1, 1, cur_out[j] >> (15 - k) & 1 ? 0x141217 : 0xffffff);
		for (int y = clip.y0; y < clip.y1; y++)
			memcpy(fb + y * pitch + clip.x0, back + y * W + clip.x0, n);
	}
	ndirty = 0;
}

/* ---- input ---- */

static void beep(int hz, int ms)
{
	char a[12], b[12];
	snprintf(a, sizeof a, "%d", hz), snprintf(b, sizeof b, "%d", ms);
	if (fork() == 0) {
		char *argv[] = { "tone", a, b, 0 };
		int n = open("/dev/null", O_RDWR);
		dup2(n, 1);
		execvp("tone", argv);
		_exit(127);
	}
}
static void volume(int set)
{
	struct audioctl a;
	int fd = open("/dev/audio0", O_WRONLY);
	if (fd < 0 || ioctl(fd, AUDIOGET, &a) < 0)
		return (void)close(fd);
	if (set) {
		a.master = snd.master, a.mute = snd.mute;
		ioctl(fd, AUDIOSET, &a);
	}
	snd = a;
	close(fd);
	damage(dock_x(), dock_y(), DW, DOCK);
	for (int i = 0; i < nwin; i++)
		if (order[i]->kind == MONITOR)
			damage_win(order[i]);
}

static int action, gx, gy; /* `held`: 1 moving, 2 resizing, 3 the volume slider */
static int mods, repeat;
static uint64_t repeat_at, clicked;

static void slide(struct win *w)
{
	snd.master = max(min((mx - w->x - 24) * 256 / (w->w - 48), 256), 0);
	volume(1);
}
static void select_file(struct win *w, int i)
{
	struct files *f = w->f;
	f->sel = max(min(i, f->n - 1), 0);
	f->top = min(max(f->top, f->sel - rows_of(w) + 1), f->sel);
	preview(f);
	damage_win(w);
}
static void press(void)
{
	int dx = mx - dock_x(), dy = my - dock_y();
	uint64_t t = nanotime();
	int twice = t - clicked < 400000000ull;
	clicked = t;
	if (dx >= 0 && dx < DW && dy >= 0 && dy < DOCK) {
		for (int i = 0; i < NBTN; i++)
			if (dx >= btn_x[i][0] && dx < btn_x[i][0] + btn_x[i][1]) {
				if (i < 3)
					open_win(TERM + i);
				else if (i == 3)
					snd.mute = !snd.mute, volume(1);
				else
					open_win(POWER);
			}
		return;
	}
	for (int i = nwin - 1; i >= 0; i--) {
		struct win *w = order[i];
		int x = mx - w->x, y = my - w->y;
		if (x < 0 || y < 0 || x >= w->w || y >= w->h + BAR)
			continue;
		if (w != top())
			raise_win(w);
		if (y < BAR) {
			if (x >= w->w - 28)
				close_win(w);
			else
				held = w, action = 1, gx = x, gy = y;
			return;
		}
		y -= BAR;
		if (w->kind <= FILES && x > w->w - 16 && y > w->h - 16) {
			held = w, action = 2, gx = w->w - x, gy = w->h - y;
			return;
		}
		if (w->kind == FILES && x < w->w * 2 / 5 && y >= 36 && w->f->top + (y - 36) / ROW < w->f->n) {
			int k = w->f->top + (y - 36) / ROW, same = k == w->f->sel;
			select_file(w, k);
			if (twice && same)
				enter(w->f), clicked = 0;
		}
		if (w->kind == MONITOR && y >= 300 && y < 328)
			held = w, action = 3, slide(w);
		if (w->kind == MONITOR && y >= 344 && y < 376 && x >= 16 && x < 136)
			snd.mute = !snd.mute, volume(1);
		if (w->kind == MONITOR && y >= 344 && y < 376 && x >= 148 && x < 268)
			beep(660, 200);
		if (w->kind == POWER && y >= 66 && y < 106)
			quit = x >= 20 && x < 154 ? RB_POWEROFF + 1 : x >= 166 && x < 300 ? RB_AUTOBOOT + 1 : 0;
		return;
	}
}
static void moved(int x, int y)
{
	int was = my >= dock_y();
	x = max(min(x, W - 1), 0), y = max(min(y, H - 1), 0);
	if (x == mx && y == my)
		return;
	damage(mx, my, 16, 19);
	mx = x, my = y;
	damage(mx, my, 16, 19);
	if (was || my >= dock_y())
		damage(dock_x(), dock_y(), DW, DOCK);
	if (!held)
		return;
	if (action == 3)
		return slide(held);
	damage_win(held);
	if (action == 1)
		held->x = mx - gx, held->y = max(min(my - gy, H - BAR), 0);
	else {
		int w = max(mx - held->x + gx, 240), h = max(my - held->y - BAR + gy, 120);
		if (held->t) {
			int c = (w - 16) / GLYPHW, r = (h - 16) / GLYPHH;
			w = c * GLYPHW + 16, h = r * GLYPHH + 16;
			if ((w != held->w || h != held->h) && !term_size(held->t, c, r))
				w = held->w, h = held->h;
		}
		held->w = w, held->h = h;
	}
	damage_win(held);
}
static void wheel(int n)
{
	struct win *w = top();
	if (w && w->t) {
		w->t->back = max(min(w->t->back + n * 3, min(w->t->nlog, BACKLOG)), 0);
		damage_win(w);
	}
	if (w && w->f)
		w->f->top = max(min(w->f->top - n * 3, w->f->n - rows_of(w)), 0), damage_win(w);
}
static void key(int u)
{
	static const char low[] = "abcdefghijklmnopqrstuvwxyz1234567890\r\033\177\t -=[]\\\\;'`,./", up[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\r\033\177\t _+{}||:\"~<>?";
	int shift = mods & 0x22, ctrl = mods & 0x11, alt = mods & 0x44;
	struct win *w = top();
	if (alt && u == 0x2b && nwin > 1) /* Alt+Tab: the window at the back comes forward */
		return raise_win(order[0]);
	if (alt && u == 0x3d && w) /* Alt+F4 */
		return close_win(w);
	if (ctrl && alt && u == 0x17) /* Ctrl+Alt+T */
		return (void)open_win(TERM);
	if (!w)
		return;
	if (w->t) {
		char b[8];
		int n = 0;
		if (shift && (u == 0x4b || u == 0x4e))
			return wheel(u == 0x4b ? 6 : -6);
		if (u >= 4 && u <= 56) {
			b[0] = shift ? up[u - 4] : low[u - 4], n = 1;
			if (ctrl)
				b[0] &= 31;
		} else if (u >= 0x54 && u <= 0x63) /* keypad */
			b[0] = "/*-+\r1234567890."[u - 0x54], n = 1;
		else {
			static const struct { uint8_t u; char s[5]; } k[] = { { 0x4f, "C" }, { 0x50, "D" }, { 0x51, "B" }, { 0x52, "A" }, { 0x4a, "H" },
				{ 0x4d, "F" }, { 0x49, "2~" }, { 0x4c, "3~" }, { 0x4b, "5~" }, { 0x4e, "6~" } };
			for (unsigned i = 0; i < sizeof k / sizeof *k; i++)
				if (k[i].u == u)
					n = snprintf(b, sizeof b, "\033[%s", k[i].s);
		}
		if (n)
			write(w->t->fd, b, n);
	}
	if (w->f) {
		int page = rows_of(w) - 1;
		if (u == 0x28 || u == 0x4f) /* Enter, right */
			enter(w->f), damage_win(w);
		else if (u == 0x2a || u == 0x50) { /* Backspace, left */
			if (w->f->path[1])
				w->f->sel = 0, enter(w->f), damage_win(w);
		} else if (u == 0x52 || u == 0x51 || u == 0x4b || u == 0x4e)
			select_file(w, w->f->sel + (u == 0x52 ? -1 : u == 0x51 ? 1 : u == 0x4b ? -page : page));
	}
	if (w->kind == POWER && (u == 0x28 || u == 0x29))
		u == 0x28 ? (void)(quit = RB_POWEROFF + 1) : close_win(w);
}
static void events(void)
{
	struct input_event e[64];
	for (ssize_t n; (n = read(infd, e, sizeof e)) > 0;)
		for (int i = 0; i < n / (int)sizeof *e; i++) {
			struct input_event v = e[i];
			if (v.type == EV_REL)
				moved(mx + v.x, my + v.y);
			if (v.type == EV_ABS)
				moved(v.x * (W - 1) / 32767, v.y * (H - 1) / 32767);
			if (v.type == EV_WHEEL)
				wheel(v.y);
			if (v.type == EV_BUTTON && v.code == 0) {
				held = 0;
				if (v.x)
					press();
			}
			if (v.type == EV_SCREEN) {
				away = !v.x;
				damage(0, 0, W, H);
			}
			if (v.type != EV_KEY)
				continue;
			if (v.code >= 0xe0)
				mods = v.x ? mods | 1 << (v.code - 0xe0) : mods & ~(1 << (v.code - 0xe0));
			else if (v.x)
				repeat = v.code, repeat_at = nanotime() + 400000000, key(v.code);
			else if (v.code == repeat)
				repeat = 0;
		}
}

static void second(void) /* once a second */
{
	before = now;
	sysinfo(&now);
	uint64_t span = now.uptime - before.uptime;
	if (span) {
		cpu[ncpu % 120] = max(100 - (int)((now.idle - before.idle) * 100 / span), 0);
		mem[ncpu % 120] = now.used * 100 / now.ram;
		if (++ncpu >= 240000)
			ncpu = 120;
	}
	for (int i = 0; i < nwin; i++)
		if (order[i]->kind == MONITOR)
			damage_win(order[i]);
	damage(dock_x() + 390, dock_y(), 70, DOCK);
}

int main(int argc, char **argv)
{
	struct fbinfo f;
	fbfd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
	infd = open("/dev/input0", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (fbfd < 0 || infd < 0 || ioctl(fbfd, FBGET, &f) < 0) {
		dprintf(2, "desktop: no screen: %s\n", strerror(errno));
		return 1;
	}
	W = f.w, H = f.h, pitch = f.pitch / sizeof(px);
	fb = mmap(0, (size_t)f.pitch * H, PROT_READ | PROT_WRITE, MAP_SHARED, fbfd, 0);
	back = malloc((size_t)W * H * sizeof(px)), paper = malloc((size_t)W * H * sizeof(px));
	if (fb == MAP_FAILED || !back || !paper) {
		dprintf(2, "desktop: %s\n", strerror(errno));
		return 1;
	}
	wallpaper();
	volume(0);
	mx = W / 2, my = H / 2;
	damage(0, 0, W, H);
	second();
	for (int i = 1; i < argc; i++) /* windows to begin with */
		open_win(!strcmp(argv[i], "files") ? FILES : !strcmp(argv[i], "monitor") ? MONITOR : TERM);
	paint();
	printf("desktop: ready, %d x %d\n", W, H);
	uint64_t tick = nanotime() + 1000000000;
	while (!quit) {
		struct pollfd p[1 + NWIN] = { { infd, POLLIN } };
		struct win *who[1 + NWIN];
		int n = 1;
		for (int i = 0; i < nwin; i++)
			if (order[i]->t)
				who[n] = order[i], p[n++] = (struct pollfd){ order[i]->t->fd, POLLIN };
		uint64_t t = nanotime(), next = repeat && repeat_at < tick ? repeat_at : tick;
		poll(p, n, next > t ? (next - t) / 1000000 + 1 : 0);
		if (p[0].revents)
			events();
		t = nanotime();
		if (repeat && t >= repeat_at)
			repeat_at = t + 33000000, key(repeat);
		for (int i = 1; i < n; i++) {
			struct term *m = who[i]->t;
			static uint8_t b[4096];
			ssize_t got = 1;
			if (!p[i].revents || who[i]->kind != TERM || !m || m->fd != p[i].fd)
				continue;
			for (int k = 0; k < 16 && (got = read(m->fd, b, sizeof b)) > 0; k++)
				feed(m, b, got);
			if (got == 0 || got < 0 && errno != EAGAIN) { /* the shell is gone */
				close_win(who[i]);
				continue;
			}
			if (m->d1 > m->d0)
				damage_in(who[i], 8, 8 + m->d0 * GLYPHH, m->cols * GLYPHW, (m->d1 - m->d0) * GLYPHH);
			m->d0 = m->rows, m->d1 = 0;
		}
		while (waitpid(-1, 0, WNOHANG) > 0)
			;
		if (t >= tick)
			second(), tick = t + 1000000000;
		paint();
	}
	if (quit) {
		sync();
		reboot(quit - 1);
	}
	return 0;
}
