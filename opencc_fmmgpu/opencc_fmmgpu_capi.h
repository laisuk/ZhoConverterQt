#ifndef OPENCC_FMMGPU_CAPI_H
#define OPENCC_FMMGPU_CAPI_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Exclusive access to each live handle is required, including destruction.
 * All input pointers must be valid for the call. Strings are UTF-8.
 * Allocated C strings: NULL on error, free with opencc_gpu_string_free.
 * last_error is thread-local and returns an allocated copy. Static version
 * and config names must not be freed. Never modify the terminating NUL.
 * CPU-local utilities require no GPU handle. No implicit preprocessing. */
typedef struct opencc_gpu_handle opencc_gpu_handle;
typedef uint32_t opencc_gpu_config_t;

enum {
    OPENCC_GPU_CONFIG_S2T = 1,

    OPENCC_GPU_CONFIG_S2TW = 2,

    OPENCC_GPU_CONFIG_S2TWP = 3,

    OPENCC_GPU_CONFIG_S2HK = 4,


    OPENCC_GPU_CONFIG_T2S = 5,

    OPENCC_GPU_CONFIG_T2TW = 6,

    OPENCC_GPU_CONFIG_T2TWP = 7,

    OPENCC_GPU_CONFIG_T2HK = 8,


    OPENCC_GPU_CONFIG_TW2S = 9,

    OPENCC_GPU_CONFIG_TW2SP = 10,

    OPENCC_GPU_CONFIG_TW2T = 11,

    OPENCC_GPU_CONFIG_TW2TP = 12,


    OPENCC_GPU_CONFIG_HK2S = 13,

    OPENCC_GPU_CONFIG_HK2T = 14,


    OPENCC_GPU_CONFIG_JP2T = 15,

    OPENCC_GPU_CONFIG_T2JP = 16,


    OPENCC_GPU_CONFIG_S2HKP = 17,

    OPENCC_GPU_CONFIG_HK2SP = 18,

    OPENCC_GPU_CONFIG_T2HKP = 19,

    OPENCC_GPU_CONFIG_HK2TP = 20,


    OPENCC_GPU_CONFIG_S2SEAL = 21,

    OPENCC_GPU_CONFIG_T2SEAL = 22,

    OPENCC_GPU_CONFIG_SEAL2S = 23,

    OPENCC_GPU_CONFIG_SEAL2T = 24,
};

typedef uint32_t opencc_gpu_dict_slot_t;

enum {
    OPENCC_GPU_DICT_SLOT_ST_CHARACTERS = 1,


    OPENCC_GPU_DICT_SLOT_ST_PHRASES = 2,


    OPENCC_GPU_DICT_SLOT_TS_CHARACTERS = 3,


    OPENCC_GPU_DICT_SLOT_TS_PHRASES = 4,


    OPENCC_GPU_DICT_SLOT_TW_PHRASES = 5,


    OPENCC_GPU_DICT_SLOT_TW_PHRASES_REV = 6,


    OPENCC_GPU_DICT_SLOT_HK_PHRASES = 7,


    OPENCC_GPU_DICT_SLOT_HK_PHRASES_REV = 8,


    OPENCC_GPU_DICT_SLOT_TW_VARIANTS = 9,


    OPENCC_GPU_DICT_SLOT_TW_VARIANTS_PHRASES = 10,


    OPENCC_GPU_DICT_SLOT_TW_VARIANTS_REV = 11,


    OPENCC_GPU_DICT_SLOT_TW_VARIANTS_REV_PHRASES = 12,


    OPENCC_GPU_DICT_SLOT_HK_VARIANTS = 13,


    OPENCC_GPU_DICT_SLOT_HK_VARIANTS_PHRASES = 14,


    OPENCC_GPU_DICT_SLOT_HK_VARIANTS_REV = 15,


    OPENCC_GPU_DICT_SLOT_HK_VARIANTS_REV_PHRASES = 16,


    OPENCC_GPU_DICT_SLOT_JPS_CHARACTERS = 17,


    OPENCC_GPU_DICT_SLOT_JPS_CHARACTERS_REV = 18,


    OPENCC_GPU_DICT_SLOT_JPS_PHRASES = 19,


    OPENCC_GPU_DICT_SLOT_ST_PUNCTUATIONS = 20,


    OPENCC_GPU_DICT_SLOT_TS_PUNCTUATIONS = 21,


    OPENCC_GPU_DICT_SLOT_SEAL_CHARACTERS = 22,


    OPENCC_GPU_DICT_SLOT_SEAL_CHARACTERS_REV = 23,


    OPENCC_GPU_DICT_SLOT_SEAL_VARIANTS = 24,


    OPENCC_GPU_DICT_SLOT_SEAL_VARIANTS_REV = 25
};

typedef uint32_t opencc_gpu_custom_dict_mode_t;

enum {
    OPENCC_GPU_CUSTOM_DICT_APPEND = 1,


    OPENCC_GPU_CUSTOM_DICT_OVERRIDE = 2
};

typedef struct opencc_gpu_custom_pair {
    const char *source;


    const char *target;
} opencc_gpu_custom_pair_t;

typedef struct opencc_gpu_custom_dict_spec {
    opencc_gpu_dict_slot_t slot;


    opencc_gpu_custom_dict_mode_t mode;


    const opencc_gpu_custom_pair_t *pairs;


    size_t pair_count;
} opencc_gpu_custom_dict_spec_t;

typedef uint32_t opencc_gpu_detofu_level_t;

enum {
    OPENCC_GPU_DETOFU_EXT_B = 0,


    OPENCC_GPU_DETOFU_EXT_C = 1,


    OPENCC_GPU_DETOFU_EXT_D = 2,


    OPENCC_GPU_DETOFU_EXT_E = 3,


    OPENCC_GPU_DETOFU_EXT_F = 4,


    OPENCC_GPU_DETOFU_EXT_G = 5,


    OPENCC_GPU_DETOFU_EXT_H = 6,


    OPENCC_GPU_DETOFU_EXT_I = 7
};

enum {
    OPENCC_GPU_BACKEND_AUTO = 0, OPENCC_GPU_BACKEND_VULKAN = 1, OPENCC_GPU_BACKEND_DX12 = 2,
    OPENCC_GPU_BACKEND_METAL = 3
};

uint32_t opencc_gpu_abi_number(void);

const char *opencc_gpu_version_string(void);

opencc_gpu_handle *opencc_gpu_new(void);

/* index -1 honors environment/default selection. */
opencc_gpu_handle *opencc_gpu_new_with_options(uint32_t backend, int32_t index);

opencc_gpu_handle *opencc_gpu_new_custom(const opencc_gpu_custom_dict_spec_t *, size_t);

void opencc_gpu_delete(opencc_gpu_handle *);

bool opencc_gpu_apply_custom_dicts(opencc_gpu_handle *, const opencc_gpu_custom_dict_spec_t *, size_t);

bool opencc_gpu_reset_custom_dicts(opencc_gpu_handle *);

bool opencc_gpu_set_preserve_ids(opencc_gpu_handle *, bool);

bool opencc_gpu_set_cpu_split(opencc_gpu_handle *, bool);

char *opencc_gpu_adapter_name(opencc_gpu_handle *);

char *opencc_gpu_convert(opencc_gpu_handle *, const char *, const char *, bool);

char *opencc_gpu_convert_cfg(opencc_gpu_handle *, const char *, uint32_t, bool);

/* Explicit byte length, no input terminator required; embedded NUL rejected. */
char *opencc_gpu_convert_cfg_len(opencc_gpu_handle *, const char *, size_t, uint32_t, bool);

/* Rust-owned, read-only UTF-8 bytes. Keep all fields intact until freed.
 * len is the exact byte count. No terminating NUL is guaranteed.
 * capacity is reserved for deallocation. Do not copy an owning descriptor. */
typedef struct opencc_gpu_utf8_buffer {
    const char *data;
    size_t len;
    size_t capacity;
} opencc_gpu_utf8_buffer_t;

/* Validates input UTF-8 and converts once. Embedded NULs are allowed.
 * Input may be NULL only when its byte length is zero. Supply separate
 * writable output storage with no live result. Returns false on error
 * and clears the supplied descriptor. A successful empty result has
 * NULL data and zero length. */
bool opencc_gpu_convert_cfg_utf8(opencc_gpu_handle *, const char *, size_t, uint32_t, bool,
                                 opencc_gpu_utf8_buffer_t *output);

/* Free with the same library that produced the result. Clears the descriptor.
 * Accepts NULL and zero-initialized or already cleared descriptors. */
void opencc_gpu_utf8_buffer_free(opencc_gpu_utf8_buffer_t *);

int32_t opencc_gpu_zho_check(opencc_gpu_handle *, const char *);

char *opencc_gpu_normalize_compat(const char *);

char *opencc_gpu_normalize_compat_extended(const char *);

char *opencc_gpu_detofu(const char *, uint32_t);

char *opencc_gpu_last_error(void);

void opencc_gpu_clear_last_error(void);

void opencc_gpu_string_free(char *);

uint8_t opencc_gpu_config_name_to_id(const char *, uint32_t *);

const char *opencc_gpu_config_id_to_name(uint32_t);
#ifdef __cplusplus
}
#endif
#endif
