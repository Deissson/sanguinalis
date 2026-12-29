/* gpu            what the kernel knows about the AMD card
 * gpu check      check the firmware files in /data/firmware/amdgpu
 * gpu start      load the firmware and start memory translation, interrupts and the copy engine
 * Starting is a separate step because it has never been tried on a real card: save your work first. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <drm.h>

static const char *STEPS[] = { "not started", "mapping the card", "memory translation", "PSP boot loader", "PSP commands and firmware", "RLC start",
	"interrupt ring", "copy engine", "ready: copies through the GPU work" };
static const char *IPS[] = { "graphics", "psp", "smu", "mmhub", "interrupts", "nbio", "hdp", "sdma", "display" };

static int fail(const char *what) { printf("gpu: %s: %s\n", what, errno == ENODEV ? "no usable AMD card" : strerror(errno)); return 1; }

int main(int c, char **v) {
	struct drm_gpu g; struct drm_gpu_files f; uint64_t z = 0; int rc = 0, fd = open("/dev/dri/card0", O_RDWR);
	if (fd < 0) return fail("/dev/dri/card0");
	if (c > 1 && !strcmp(v[1], "check")) {
		if (ioctl(fd, DRM_GPU_CHECK, &f)) return fail("firmware in /data/firmware/amdgpu");
		printf("gpu: firmware ok, %u pieces, %u bytes\n", f.pieces, f.bytes); return 0;
	}
	if (c > 1 && strcmp(v[1], "start")) { printf("usage: gpu [check | start]\n"); return 2; }
	if (c > 1 && ioctl(fd, DRM_GPU_START, &z)) rc = fail("start");
	if (ioctl(fd, DRM_GPU_STATE, &g)) return rc ? rc : fail("state");
	printf("card     %04x:%04x, %u MiB\n", (unsigned)(g.id & 0xffff), (unsigned)(g.id >> 16), (unsigned)g.vram_mib);
	for (int i = 0; i < 9; i++) printf("%-8s %u.%u.%u\n", IPS[i], g.version[i] >> 16, g.version[i] >> 8 & 255, g.version[i] & 255);
	printf("state    %s%s\n", g.err ? "stopped at: " : "", g.step < 9 ? STEPS[g.step] : "?");
	if (g.step) printf("psp      %u commands, %u refused\nsdma     %u fences, %u interrupts\n", (unsigned)g.commands, (unsigned)g.refused, (unsigned)g.fences, (unsigned)g.irqs);
	return rc; }
