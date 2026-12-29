/* kms [mode number [seconds]]: set a mode through /dev/dri/card0, animate two dumb buffers with page flips, and share
 * one of them with the render node. Leaves a colour gradient with a white frame on the screen until it ends. */
#include <drm.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sanguinalis.h>
#include <unistd.h>

#define CK(c) do { if (!(c)) { printf("kms: line %d: %s: %s\n", __LINE__, #c, strerror(errno)); return 1; } } while (0)

int main(int argc, char **argv)
{
	int want = argc > 1 ? atoi(argv[1]) : 0, secs = argc > 2 ? atoi(argv[2]) : 0;
	uint32_t crtc, conn, enc, fb[2], *px[2];
	struct drm_mode_modeinfo m[16];
	int fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC), rd = open("/dev/dri/renderD128", O_RDWR | O_CLOEXEC);
	CK(fd >= 0 && rd >= 0);
	struct drm_mode_card_res r = { .crtcs = (uintptr_t)&crtc, .connectors = (uintptr_t)&conn, .encoders = (uintptr_t)&enc, .ncrtcs = 1, .nconnectors = 1, .nencoders = 1 };
	CK(!ioctl(fd, DRM_GETRESOURCES, &r));
	struct drm_mode_get_connector c = { .connector = conn, .modes = (uintptr_t)m, .nmodes = 16 };
	CK(!ioctl(fd, DRM_GETCONNECTOR, &c) && c.connection == 1);
	for (unsigned i = 0; i < c.nmodes; i++)
		printf("kms: mode %u: %s\n", i, m[i].name);
	CK(want < (int)c.nmodes);
	int W = m[want].hdisplay, H = m[want].vdisplay;
	struct drm_mode_create_dumb d[2];
	for (int i = 0; i < 2; i++) {
		d[i] = (struct drm_mode_create_dumb){ .w = W, .h = H, .bpp = 32 };
		CK(!ioctl(fd, DRM_CREATE_DUMB, &d[i]));
		struct drm_mode_map_dumb o = { d[i].handle };
		CK(!ioctl(fd, DRM_MAP_DUMB, &o));
		CK((px[i] = mmap(0, d[i].size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, o.offset)) != MAP_FAILED);
		struct drm_mode_fb f = { 0, W, H, d[i].pitch, 32, 24, d[i].handle };
		CK(!ioctl(fd, DRM_ADDFB, &f));
		fb[i] = f.fb;
		for (int y = 0; y < H; y++)
			for (int x = 0; x < W; x++)
				px[i][y * d[i].pitch / 4 + x] = x < 4 || y < 4 || x >= W - 4 || y >= H - 4 ? 0xffffff : i ? x * 255 / W << 16 | y * 255 / H << 8 | 0x40 : 0x102030;
	}
	struct drm_mode_crtc s = { .connectors = (uintptr_t)&conn, .nconnectors = 1, .crtc = crtc, .fb = fb[0], .mode_valid = 1, .mode = m[want] };
	CK(!ioctl(fd, DRM_SETCRTC, &s));
	uint64_t t = nanotime();
	uint32_t seq = 0;
	for (int i = 1; i < 12; i++) {
		struct drm_mode_page_flip p = { crtc, fb[i & 1], DRM_PAGE_FLIP_EVENT, 0, i };
		struct drm_event_vblank e;
		struct pollfd q = { fd, POLLIN };
		CK(!ioctl(fd, DRM_PAGE_FLIP, &p));
		CK(poll(&q, 1, 1000) == 1 && read(fd, &e, sizeof e) == sizeof e && e.user == (uint64_t)i && e.sequence > seq);
		seq = e.sequence;
	}
	printf("kms: 11 flips in %d ms\n", (int)((nanotime() - t) / 1000000));
	struct drm_prime_handle ph = { d[1].handle, DRM_RDWR | DRM_CLOEXEC }, in = { 0 };
	CK(!ioctl(fd, DRM_PRIME_TO_FD, &ph));
	in.fd = ph.fd;
	CK(!ioctl(rd, DRM_PRIME_TO_HANDLE, &in));
	struct drm_mode_map_dumb o = { in.handle };
	CK(!ioctl(rd, DRM_MAP_DUMB, &o));
	uint32_t *other = mmap(0, d[1].size, PROT_READ, MAP_SHARED, rd, o.offset);
	CK(other != MAP_FAILED && other[10 * d[1].pitch / 4 + 10] == px[1][10 * d[1].pitch / 4 + 10]);
	px[1][H / 2 * (d[1].pitch / 4) + W / 2] ^= 1;
	CK(!memcmp(other, px[1], d[1].size));
	printf("kms: shared; %d x %d on screen\n", W, H);
	nanosleep_ns(secs * 1000000000ull);
	return 0;
}
