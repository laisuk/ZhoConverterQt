#pragma once
#include "opencc_fmmgpu_capi.h"
#include <memory>
#include <string>
#include <string_view>
#include <stdexcept>
#include <utility>

class OpenccFmmgpuHelper {
    using Handle = std::unique_ptr<opencc_gpu_handle, decltype(&opencc_gpu_delete)>;
    Handle handle_{nullptr, opencc_gpu_delete};
    opencc_gpu_config_t config_ = OPENCC_GPU_CONFIG_S2T;
    bool punctuation_ = false;

    static std::string take(char *p) {
        std::unique_ptr<char, decltype(&opencc_gpu_string_free)> s(p, opencc_gpu_string_free);
        if (!s) throw std::runtime_error(lastError());
        return std::string(s.get());
    }

    static void check(bool ok) { if (!ok) throw std::runtime_error(lastError()); }

public:
    explicit OpenccFmmgpuHelper(uint32_t backend = OPENCC_GPU_BACKEND_AUTO, int32_t index = -1)
        : handle_(opencc_gpu_new_with_options(backend, index), opencc_gpu_delete) { check(bool(handle_)); }

    OpenccFmmgpuHelper(const opencc_gpu_custom_dict_spec_t *specs, size_t count)
        : handle_(opencc_gpu_new_custom(specs, count), opencc_gpu_delete) { check(bool(handle_)); }

    OpenccFmmgpuHelper(OpenccFmmgpuHelper &&) = default;

    OpenccFmmgpuHelper &operator=(OpenccFmmgpuHelper &&) = default;

    static std::string lastError() {
        std::unique_ptr<char, decltype(&opencc_gpu_string_free)> s(opencc_gpu_last_error(), opencc_gpu_string_free);
        return s ? std::string(s.get()) : "Unknown GPU error";
    }

    void setConfigId(opencc_gpu_config_t id) {
        if (!opencc_gpu_config_id_to_name(id)) throw std::invalid_argument("Invalid config ID");
        config_ = id;
    }

    void setConfig(std::string_view name) {
        uint32_t id = 0;
        check(opencc_gpu_config_name_to_id(std::string(name).c_str(), &id) != 0);
        config_ = id;
    }

    opencc_gpu_config_t getConfigId() const noexcept { return config_; }
    void setPunctuation(bool v) noexcept { punctuation_ = v; }
    bool punctuationEnabled() const noexcept { return punctuation_; }
    void setPreserveIds(bool v) { check(opencc_gpu_set_preserve_ids(handle_.get(), v)); }
    void setCpuSplit(bool v) { check(opencc_gpu_set_cpu_split(handle_.get(), v)); }
    std::string adapterName() { return take(opencc_gpu_adapter_name(handle_.get())); }

    void applyCustomDicts(const opencc_gpu_custom_dict_spec_t *specs, size_t n) {
        check(opencc_gpu_apply_custom_dicts(handle_.get(), specs, n));
    }

    void resetCustomDicts() { check(opencc_gpu_reset_custom_dicts(handle_.get())); }

    std::string convert_cfg(std::string_view input, opencc_gpu_config_t id, bool punctuation = false) {
        return take(opencc_gpu_convert_cfg_len(handle_.get(), input.data(), input.size(), id, punctuation));
    }

    std::string convert_cfg_cstr(const char *input, opencc_gpu_config_t id, bool punctuation = false) {
        return take(opencc_gpu_convert_cfg(handle_.get(), input, id, punctuation));
    }

    std::string convert_cfg(std::string_view input) { return convert_cfg(input, config_, punctuation_); }
    std::string convert(std::string_view input) { return convert_cfg(input); }

    std::string convert(std::string_view input, std::string_view name, bool punctuation = false) {
        uint32_t id = 0;
        check(opencc_gpu_config_name_to_id(std::string(name).c_str(), &id) != 0);
        return convert_cfg(input, id, punctuation);
    }

    int zhoCheck(std::string_view input) {
        int n = opencc_gpu_zho_check(handle_.get(), std::string(input).c_str());
        check(n >= 0);
        return n;
    }

    static std::string normalizeCompat(std::string_view input) {
        return take(opencc_gpu_normalize_compat(std::string(input).c_str()));
    }

    static std::string normalizeCompatExtended(std::string_view input) {
        return take(opencc_gpu_normalize_compat_extended(std::string(input).c_str()));
    }

    static std::string detofu(std::string_view input, opencc_gpu_detofu_level_t level = OPENCC_GPU_DETOFU_EXT_B) {
        return take(opencc_gpu_detofu(std::string(input).c_str(), level));
    }
};
