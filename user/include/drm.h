/* The parts of the DRM interface (/dev/dri/card0, renderD128) that software-rendered programs need. Layouts and
 * numbers are the common ones of Linux and FreeBSD, so code moves over unchanged. */
#pragma once
#include <stdint.h>
#define DRM_IO(nr, t) (0xc0000000ul | sizeof(t) << 16 | 'd' << 8 | (nr))
struct drm_gem_close { uint32_t handle, pad; };
struct drm_prime_handle { uint32_t handle, flags; int32_t fd; };
struct drm_mode_modeinfo {
	uint32_t clock;
	uint16_t hdisplay, hsync_start, hsync_end, htotal, hskew, vdisplay, vsync_start, vsync_end, vtotal, vscan;
	uint32_t vrefresh, flags, type;
	char name[32];
};
struct drm_mode_card_res { uint64_t fbs, crtcs, connectors, encoders; uint32_t nfbs, ncrtcs, nconnectors, nencoders, min_w, max_w, min_h, max_h; };
struct drm_mode_get_connector {
	uint64_t encoders, modes, props, prop_values;
	uint32_t nmodes, nprops, nencoders, encoder, connector, type, type_id, connection, mm_w, mm_h, subpixel, pad;
};
struct drm_mode_crtc { uint64_t connectors; uint32_t nconnectors, crtc, fb, x, y, gamma, mode_valid; struct drm_mode_modeinfo mode; };
struct drm_mode_fb { uint32_t fb, w, h, pitch, bpp, depth, handle; };
struct drm_mode_page_flip { uint32_t crtc, fb, flags, reserved; uint64_t user; };
struct drm_mode_create_dumb { uint32_t h, w, bpp, flags, handle, pitch; uint64_t size; };
struct drm_mode_map_dumb { uint32_t handle, pad; uint64_t offset; };
struct drm_event_vblank { uint32_t type, length; uint64_t user; uint32_t sec, usec, sequence, crtc; };
#define DRM_GEM_CLOSE DRM_IO(0x09, struct drm_gem_close)
#define DRM_PRIME_TO_FD DRM_IO(0x2d, struct drm_prime_handle)
#define DRM_PRIME_TO_HANDLE DRM_IO(0x2e, struct drm_prime_handle)
#define DRM_GETRESOURCES DRM_IO(0xa0, struct drm_mode_card_res)
#define DRM_SETCRTC DRM_IO(0xa2, struct drm_mode_crtc)
#define DRM_GETCONNECTOR DRM_IO(0xa7, struct drm_mode_get_connector)
#define DRM_ADDFB DRM_IO(0xae, struct drm_mode_fb)
#define DRM_PAGE_FLIP DRM_IO(0xb0, struct drm_mode_page_flip)
#define DRM_CREATE_DUMB DRM_IO(0xb2, struct drm_mode_create_dumb)
#define DRM_MAP_DUMB DRM_IO(0xb3, struct drm_mode_map_dumb)
enum { DRM_PAGE_FLIP_EVENT = 1, DRM_CLOEXEC = 0x80000, DRM_RDWR = 2 };

/* This kernel's own calls: the state of an AMD card (see kernel/gpu.blood). */
struct drm_gpu { uint64_t id, vram_mib, step, err, commands, refused, fences, irqs, vram_at; uint32_t version[9]; };
struct drm_gpu_files { uint32_t pieces, bytes; };
#define DRM_GPU_STATE DRM_IO(0x40, struct drm_gpu)
#define DRM_GPU_CHECK DRM_IO(0x41, struct drm_gpu_files)
#define DRM_GPU_START DRM_IO(0x42, uint64_t)
