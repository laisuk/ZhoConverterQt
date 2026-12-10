#ifndef OPENCC_FMMGPU_CAPI_H
#define OPENCC_FMMGPU_CAPI_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Each live handle requires exclusive access, including during destruction.
 * Non-null pointers must refer to valid storage as required by the call.
 * Strings are UTF-8. Allocated C strings are NULL on error. Release them
 * with the matching string_free function and keep their NUL terminators intact. */

/* Public types and constants */
typedef struct opencc_gpu_handle opencc_gpu_handle;
typedef struct opencc_cpu_handle opencc_cpu_handle;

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

/* Rust-owned, read-only UTF-8 bytes. Keep all fields intact until freed.
 * len is the exact byte count. No terminating NUL is guaranteed.
 * capacity is reserved for deallocation. Do not copy an owning descriptor. */
typedef struct opencc_gpu_utf8_buffer {
    const char *data;
    size_t len;
    size_t capacity;
} opencc_gpu_utf8_buffer_t;

typedef opencc_gpu_config_t opencc_cpu_config_t;
typedef opencc_gpu_dict_slot_t opencc_cpu_dict_slot_t;
typedef opencc_gpu_custom_dict_mode_t opencc_cpu_custom_dict_mode_t;
typedef opencc_gpu_custom_pair_t opencc_cpu_custom_pair_t;
typedef opencc_gpu_custom_dict_spec_t opencc_cpu_custom_dict_spec_t;
typedef opencc_gpu_detofu_level_t opencc_cpu_detofu_level_t;
typedef opencc_gpu_utf8_buffer_t opencc_cpu_utf8_buffer_t;

enum {
    OPENCC_CPU_CONFIG_S2T = OPENCC_GPU_CONFIG_S2T,
    OPENCC_CPU_CONFIG_S2TW = OPENCC_GPU_CONFIG_S2TW,
    OPENCC_CPU_CONFIG_S2TWP = OPENCC_GPU_CONFIG_S2TWP,
    OPENCC_CPU_CONFIG_S2HK = OPENCC_GPU_CONFIG_S2HK,
    OPENCC_CPU_CONFIG_T2S = OPENCC_GPU_CONFIG_T2S,
    OPENCC_CPU_CONFIG_T2TW = OPENCC_GPU_CONFIG_T2TW,
    OPENCC_CPU_CONFIG_T2TWP = OPENCC_GPU_CONFIG_T2TWP,
    OPENCC_CPU_CONFIG_T2HK = OPENCC_GPU_CONFIG_T2HK,
    OPENCC_CPU_CONFIG_TW2S = OPENCC_GPU_CONFIG_TW2S,
    OPENCC_CPU_CONFIG_TW2SP = OPENCC_GPU_CONFIG_TW2SP,
    OPENCC_CPU_CONFIG_TW2T = OPENCC_GPU_CONFIG_TW2T,
    OPENCC_CPU_CONFIG_TW2TP = OPENCC_GPU_CONFIG_TW2TP,
    OPENCC_CPU_CONFIG_HK2S = OPENCC_GPU_CONFIG_HK2S,
    OPENCC_CPU_CONFIG_HK2T = OPENCC_GPU_CONFIG_HK2T,
    OPENCC_CPU_CONFIG_JP2T = OPENCC_GPU_CONFIG_JP2T,
    OPENCC_CPU_CONFIG_T2JP = OPENCC_GPU_CONFIG_T2JP,
    OPENCC_CPU_CONFIG_S2HKP = OPENCC_GPU_CONFIG_S2HKP,
    OPENCC_CPU_CONFIG_HK2SP = OPENCC_GPU_CONFIG_HK2SP,
    OPENCC_CPU_CONFIG_T2HKP = OPENCC_GPU_CONFIG_T2HKP,
    OPENCC_CPU_CONFIG_HK2TP = OPENCC_GPU_CONFIG_HK2TP,
    OPENCC_CPU_CONFIG_S2SEAL = OPENCC_GPU_CONFIG_S2SEAL,
    OPENCC_CPU_CONFIG_T2SEAL = OPENCC_GPU_CONFIG_T2SEAL,
    OPENCC_CPU_CONFIG_SEAL2S = OPENCC_GPU_CONFIG_SEAL2S,
    OPENCC_CPU_CONFIG_SEAL2T = OPENCC_GPU_CONFIG_SEAL2T,
    OPENCC_CPU_DICT_SLOT_ST_CHARACTERS = OPENCC_GPU_DICT_SLOT_ST_CHARACTERS,
    OPENCC_CPU_DICT_SLOT_ST_PHRASES = OPENCC_GPU_DICT_SLOT_ST_PHRASES,
    OPENCC_CPU_DICT_SLOT_TS_CHARACTERS = OPENCC_GPU_DICT_SLOT_TS_CHARACTERS,
    OPENCC_CPU_DICT_SLOT_TS_PHRASES = OPENCC_GPU_DICT_SLOT_TS_PHRASES,
    OPENCC_CPU_DICT_SLOT_TW_PHRASES = OPENCC_GPU_DICT_SLOT_TW_PHRASES,
    OPENCC_CPU_DICT_SLOT_TW_PHRASES_REV = OPENCC_GPU_DICT_SLOT_TW_PHRASES_REV,
    OPENCC_CPU_DICT_SLOT_HK_PHRASES = OPENCC_GPU_DICT_SLOT_HK_PHRASES,
    OPENCC_CPU_DICT_SLOT_HK_PHRASES_REV = OPENCC_GPU_DICT_SLOT_HK_PHRASES_REV,
    OPENCC_CPU_DICT_SLOT_TW_VARIANTS = OPENCC_GPU_DICT_SLOT_TW_VARIANTS,
    OPENCC_CPU_DICT_SLOT_TW_VARIANTS_PHRASES = OPENCC_GPU_DICT_SLOT_TW_VARIANTS_PHRASES,
    OPENCC_CPU_DICT_SLOT_TW_VARIANTS_REV = OPENCC_GPU_DICT_SLOT_TW_VARIANTS_REV,
    OPENCC_CPU_DICT_SLOT_TW_VARIANTS_REV_PHRASES = OPENCC_GPU_DICT_SLOT_TW_VARIANTS_REV_PHRASES,
    OPENCC_CPU_DICT_SLOT_HK_VARIANTS = OPENCC_GPU_DICT_SLOT_HK_VARIANTS,
    OPENCC_CPU_DICT_SLOT_HK_VARIANTS_PHRASES = OPENCC_GPU_DICT_SLOT_HK_VARIANTS_PHRASES,
    OPENCC_CPU_DICT_SLOT_HK_VARIANTS_REV = OPENCC_GPU_DICT_SLOT_HK_VARIANTS_REV,
    OPENCC_CPU_DICT_SLOT_HK_VARIANTS_REV_PHRASES = OPENCC_GPU_DICT_SLOT_HK_VARIANTS_REV_PHRASES,
    OPENCC_CPU_DICT_SLOT_JPS_CHARACTERS = OPENCC_GPU_DICT_SLOT_JPS_CHARACTERS,
    OPENCC_CPU_DICT_SLOT_JPS_CHARACTERS_REV = OPENCC_GPU_DICT_SLOT_JPS_CHARACTERS_REV,
    OPENCC_CPU_DICT_SLOT_JPS_PHRASES = OPENCC_GPU_DICT_SLOT_JPS_PHRASES,
    OPENCC_CPU_DICT_SLOT_ST_PUNCTUATIONS = OPENCC_GPU_DICT_SLOT_ST_PUNCTUATIONS,
    OPENCC_CPU_DICT_SLOT_TS_PUNCTUATIONS = OPENCC_GPU_DICT_SLOT_TS_PUNCTUATIONS,
    OPENCC_CPU_DICT_SLOT_SEAL_CHARACTERS = OPENCC_GPU_DICT_SLOT_SEAL_CHARACTERS,
    OPENCC_CPU_DICT_SLOT_SEAL_CHARACTERS_REV = OPENCC_GPU_DICT_SLOT_SEAL_CHARACTERS_REV,
    OPENCC_CPU_DICT_SLOT_SEAL_VARIANTS = OPENCC_GPU_DICT_SLOT_SEAL_VARIANTS,
    OPENCC_CPU_DICT_SLOT_SEAL_VARIANTS_REV = OPENCC_GPU_DICT_SLOT_SEAL_VARIANTS_REV,
    OPENCC_CPU_CUSTOM_DICT_APPEND = OPENCC_GPU_CUSTOM_DICT_APPEND,
    OPENCC_CPU_CUSTOM_DICT_OVERRIDE = OPENCC_GPU_CUSTOM_DICT_OVERRIDE,
    OPENCC_CPU_DETOFU_EXT_B = OPENCC_GPU_DETOFU_EXT_B,
    OPENCC_CPU_DETOFU_EXT_C = OPENCC_GPU_DETOFU_EXT_C,
    OPENCC_CPU_DETOFU_EXT_D = OPENCC_GPU_DETOFU_EXT_D,
    OPENCC_CPU_DETOFU_EXT_E = OPENCC_GPU_DETOFU_EXT_E,
    OPENCC_CPU_DETOFU_EXT_F = OPENCC_GPU_DETOFU_EXT_F,
    OPENCC_CPU_DETOFU_EXT_G = OPENCC_GPU_DETOFU_EXT_G,
    OPENCC_CPU_DETOFU_EXT_H = OPENCC_GPU_DETOFU_EXT_H,
    OPENCC_CPU_DETOFU_EXT_I = OPENCC_GPU_DETOFU_EXT_I,
};

/* ABI and version information */
/* Version strings are static. */
uint32_t opencc_gpu_abi_number(void);
uint32_t opencc_cpu_abi_number(void);
const char *opencc_gpu_version_string(void);
const char *opencc_cpu_version_string(void);

/* Converter initialization and destruction */
/* Constructors return NULL on failure. Dictionary specs are copied during the call. */
opencc_gpu_handle *opencc_gpu_new(void);
opencc_cpu_handle *opencc_cpu_new(void);
opencc_gpu_handle *opencc_gpu_new_custom(const opencc_gpu_custom_dict_spec_t *specs, size_t count);
opencc_cpu_handle *opencc_cpu_new_custom(const opencc_cpu_custom_dict_spec_t *specs, size_t count);
void opencc_gpu_delete(opencc_gpu_handle *handle);
void opencc_cpu_delete(opencc_cpu_handle *handle);

/* Converter settings */
bool opencc_gpu_set_preserve_ids(opencc_gpu_handle *handle, bool enabled);
bool opencc_cpu_set_preserve_ids(opencc_cpu_handle *handle, bool enabled);

/* Custom dictionary management */
/* Apply specs in order to this handle, or reset to its original dictionary. */
bool opencc_gpu_apply_custom_dicts(opencc_gpu_handle *handle, const opencc_gpu_custom_dict_spec_t *specs, size_t count);
bool opencc_cpu_apply_custom_dicts(opencc_cpu_handle *handle, const opencc_cpu_custom_dict_spec_t *specs, size_t count);
bool opencc_gpu_reset_custom_dicts(opencc_gpu_handle *handle);
bool opencc_cpu_reset_custom_dicts(opencc_cpu_handle *handle);

/* Text conversion */
/* _cfg_len takes a byte count and rejects embedded NULs.
 * _cfg_utf8 permits embedded NULs. NULL input is valid for zero bytes.
 * Supply separate writable output storage with no live result. The call clears
 * a valid output descriptor on failure. Empty results have all fields zero. */
char *opencc_gpu_convert(opencc_gpu_handle *handle, const char *input, const char *config, bool punctuation);
char *opencc_cpu_convert(opencc_cpu_handle *handle, const char *input, const char *config, bool punctuation);
char *opencc_gpu_convert_cfg(opencc_gpu_handle *handle, const char *input, opencc_gpu_config_t config, bool punctuation);
char *opencc_cpu_convert_cfg(opencc_cpu_handle *handle, const char *input, opencc_cpu_config_t config, bool punctuation);
char *opencc_gpu_convert_cfg_len(opencc_gpu_handle *handle, const char *input, size_t input_len,
                                 opencc_gpu_config_t config, bool punctuation);
char *opencc_cpu_convert_cfg_len(opencc_cpu_handle *handle, const char *input, size_t input_len,
                                 opencc_cpu_config_t config, bool punctuation);
bool opencc_gpu_convert_cfg_utf8(opencc_gpu_handle *handle, const char *input, size_t input_len,
                                  opencc_gpu_config_t config, bool punctuation, opencc_gpu_utf8_buffer_t *output);
bool opencc_cpu_convert_cfg_utf8(opencc_cpu_handle *handle, const char *input, size_t input_len,
                                  opencc_cpu_config_t config, bool punctuation, opencc_cpu_utf8_buffer_t *output);

/* Chinese text detection */
/* Returns 1 for Traditional, 2 for Simplified, 0 for neither, or -1 on error. */
int32_t opencc_gpu_zho_check(opencc_gpu_handle *handle, const char *input);
int32_t opencc_cpu_zho_check(opencc_cpu_handle *handle, const char *input);

/* Unicode normalization and DeTofu */
/* These utilities require no converter. Conversion does not invoke them implicitly. */
char *opencc_gpu_normalize_compat(const char *input);
char *opencc_cpu_normalize_compat(const char *input);
char *opencc_gpu_normalize_compat_extended(const char *input);
char *opencc_cpu_normalize_compat_extended(const char *input);
char *opencc_gpu_detofu(const char *input, opencc_gpu_detofu_level_t level);
char *opencc_cpu_detofu(const char *input, opencc_cpu_detofu_level_t level);

/* Configuration mapping */
/* Name lookup returns 1 on success. ID lookup returns a static string or NULL. */
uint8_t opencc_gpu_config_name_to_id(const char *name, opencc_gpu_config_t *out);
uint8_t opencc_cpu_config_name_to_id(const char *name, opencc_cpu_config_t *out);
const char *opencc_gpu_config_id_to_name(opencc_gpu_config_t config);
const char *opencc_cpu_config_id_to_name(opencc_cpu_config_t config);

/* Error handling */
/* Both APIs share one thread-local last error. Calls to either backend may
 * replace or clear it. last_error returns an allocated copy without clearing it. */
char *opencc_gpu_last_error(void);
char *opencc_cpu_last_error(void);
void opencc_gpu_clear_last_error(void);
void opencc_cpu_clear_last_error(void);

/* Memory management */
/* Use the library that allocated the result. Buffer free clears the descriptor
 * and accepts NULL or an already cleared descriptor. String free accepts NULL. */
void opencc_gpu_string_free(char *text);
void opencc_cpu_string_free(char *text);
void opencc_gpu_utf8_buffer_free(opencc_gpu_utf8_buffer_t *buffer);
void opencc_cpu_utf8_buffer_free(opencc_cpu_utf8_buffer_t *buffer);


/* Backend-specific extensions */
enum {
    OPENCC_GPU_BACKEND_AUTO = 0,
    OPENCC_GPU_BACKEND_VULKAN = 1,
    OPENCC_GPU_BACKEND_DX12 = 2,
    OPENCC_GPU_BACKEND_METAL = 3
};

/* A GPU adapter index of -1 honors environment/default selection. */
opencc_gpu_handle *opencc_gpu_new_with_options(uint32_t backend, int32_t index);
bool opencc_gpu_set_cpu_split(opencc_gpu_handle *handle, bool enabled);
char *opencc_gpu_adapter_name(opencc_gpu_handle *handle);

/* CPU conversion is serial by default. Enable to use Rayon. */
bool opencc_cpu_set_parallel(opencc_cpu_handle *handle, bool enabled);

#ifdef __cplusplus
}
#endif
#endif
