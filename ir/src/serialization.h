#pragma once

#define VERSION_ENCODE(major, minor, patch)                                                                            \
    ((((uint64_t)(major) & 0xFFFFFFFFULL) << 32) | (((uint64_t)(minor) & 0xFFFFULL) << 16) |                           \
     (((uint64_t)(patch) & 0xFFFFULL)))

#define VERSION_MAJOR(ver) ((uint32_t)(((ver) >> 32) & 0xFFFFFFFFULL))
#define VERSION_MINOR(ver) ((uint16_t)(((ver) >> 16) & 0xFFFFULL))
#define VERSION_PATCH(ver) ((uint16_t)((ver) & 0xFFFFULL))

#define MAGIC_NUMBER 0x50C7E3A6D7AAB38F
