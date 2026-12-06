/* version.h - what openpnp-capture's own CMake generates from `git describe`
 * (cmake/version.h.in). The copy in src/third_party/openpnp-capture is the
 * tree at tag v0.0.30, so the answer is written down here instead: the
 * build needs no git, and CMX_OPENPNP_VERSION in src/cam_shim.cpp names
 * the same version (tools/check-shim-coverage.py holds the two equal). */
#ifndef __LIBVER__
#define __LIBVER__ "v0.0.30"
#endif
