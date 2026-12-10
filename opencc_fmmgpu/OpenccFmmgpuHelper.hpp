#pragma once
#include "opencc_fmmgpu_capi.h"
#include <memory>
#include <string>
#include <string_view>
#include <stdexcept>
#include <utility>

namespace opencc_fmmgpu_detail {

struct GpuApi {
    using Handle = opencc_gpu_handle;
    static constexpr auto last_error = &opencc_gpu_last_error;
    static constexpr auto config_id_to_name = &opencc_gpu_config_id_to_name;
    static constexpr auto config_name_to_id = &opencc_gpu_config_name_to_id;
    static constexpr auto set_preserve_ids = &opencc_gpu_set_preserve_ids;
    static constexpr auto apply_custom_dicts = &opencc_gpu_apply_custom_dicts;
    static constexpr auto reset_custom_dicts = &opencc_gpu_reset_custom_dicts;
    static constexpr auto convert_cfg_len = &opencc_gpu_convert_cfg_len;
    static constexpr auto convert_cfg = &opencc_gpu_convert_cfg;
    static constexpr auto zho_check = &opencc_gpu_zho_check;
    static constexpr auto normalize_compat = &opencc_gpu_normalize_compat;
    static constexpr auto normalize_compat_extended = &opencc_gpu_normalize_compat_extended;
    static constexpr auto detofu = &opencc_gpu_detofu;
    static constexpr auto delete_handle = &opencc_gpu_delete;
    static constexpr auto string_free = &opencc_gpu_string_free;
    static constexpr auto convert_cfg_utf8 = &opencc_gpu_convert_cfg_utf8;
    static constexpr auto utf8_buffer_free = &opencc_gpu_utf8_buffer_free;
};

struct CpuApi {
    using Handle = opencc_cpu_handle;
    static constexpr auto last_error = &opencc_cpu_last_error;
    static constexpr auto config_id_to_name = &opencc_cpu_config_id_to_name;
    static constexpr auto config_name_to_id = &opencc_cpu_config_name_to_id;
    static constexpr auto set_preserve_ids = &opencc_cpu_set_preserve_ids;
    static constexpr auto apply_custom_dicts = &opencc_cpu_apply_custom_dicts;
    static constexpr auto reset_custom_dicts = &opencc_cpu_reset_custom_dicts;
    static constexpr auto convert_cfg_len = &opencc_cpu_convert_cfg_len;
    static constexpr auto convert_cfg = &opencc_cpu_convert_cfg;
    static constexpr auto zho_check = &opencc_cpu_zho_check;
    static constexpr auto normalize_compat = &opencc_cpu_normalize_compat;
    static constexpr auto normalize_compat_extended = &opencc_cpu_normalize_compat_extended;
    static constexpr auto detofu = &opencc_cpu_detofu;
    static constexpr auto delete_handle = &opencc_cpu_delete;
    static constexpr auto string_free = &opencc_cpu_string_free;
    static constexpr auto convert_cfg_utf8 = &opencc_cpu_convert_cfg_utf8;
    static constexpr auto utf8_buffer_free = &opencc_cpu_utf8_buffer_free;
};

template<class Api>
class Converter {
    using Handle = std::unique_ptr<typename Api::Handle, decltype(Api::delete_handle)>;
    opencc_gpu_config_t config_ = OPENCC_GPU_CONFIG_S2T;
    bool punctuation_ = false;

protected:
    static std::string take(char *p) {
        std::unique_ptr<char, decltype(Api::string_free)> s(p, Api::string_free);
        if (!s) throw std::runtime_error(lastError());
        return std::string(s.get());
    }

    static void check(bool ok) { if (!ok) throw std::runtime_error(lastError()); }

    Handle handle_;

    explicit Converter(typename Api::Handle *handle)
        : handle_(handle, Api::delete_handle) { check(bool(handle_)); }

public:
    static std::string lastError() {
        std::unique_ptr<char, decltype(Api::string_free)> s(Api::last_error(), Api::string_free);
        return s ? std::string(s.get()) : "Unknown OpenCC error";
    }

    void setConfigId(opencc_gpu_config_t id) {
        if (!Api::config_id_to_name(id)) throw std::invalid_argument("Invalid config ID");
        config_ = id;
    }

    void setConfig(std::string_view name) {
        uint32_t id = 0;
        check(Api::config_name_to_id(std::string(name).c_str(), &id) != 0);
        config_ = id;
    }

    opencc_gpu_config_t getConfigId() const noexcept { return config_; }
    void setPunctuation(bool v) noexcept { punctuation_ = v; }
    bool punctuationEnabled() const noexcept { return punctuation_; }
    void setPreserveIds(bool v) { check(Api::set_preserve_ids(handle_.get(), v)); }
    void applyCustomDicts(const opencc_gpu_custom_dict_spec_t *specs, size_t n) {
        check(Api::apply_custom_dicts(handle_.get(), specs, n));
    }

    void resetCustomDicts() { check(Api::reset_custom_dicts(handle_.get())); }

    std::string convert_cfg(std::string_view input, opencc_gpu_config_t id, bool punctuation = false) {
        return take(Api::convert_cfg_len(handle_.get(), input.data(), input.size(), id, punctuation));
    }

    std::string convertUtf8(std::string_view input, uint32_t id, bool punctuation = false) {
        opencc_gpu_utf8_buffer_t output{};
        std::unique_ptr<opencc_gpu_utf8_buffer_t, decltype(Api::utf8_buffer_free)>
            owner(&output, Api::utf8_buffer_free);
        check(Api::convert_cfg_utf8(handle_.get(), input.data(), input.size(), id, punctuation, &output));
        return output.len ? std::string(output.data, output.len) : std::string{};
    }

    std::string convert_cfg_cstr(const char *input, opencc_gpu_config_t id, bool punctuation = false) {
        return take(Api::convert_cfg(handle_.get(), input, id, punctuation));
    }

    std::string convert_cfg(std::string_view input) { return convert_cfg(input, config_, punctuation_); }
    std::string convert(std::string_view input) { return convert_cfg(input); }

    std::string convert(std::string_view input, std::string_view name, bool punctuation = false) {
        uint32_t id = 0;
        check(Api::config_name_to_id(std::string(name).c_str(), &id) != 0);
        return convert_cfg(input, id, punctuation);
    }

    int zhoCheck(std::string_view input) {
        int n = Api::zho_check(handle_.get(), std::string(input).c_str());
        check(n >= 0);
        return n;
    }

    static std::string normalizeCompat(std::string_view input) {
        return take(Api::normalize_compat(std::string(input).c_str()));
    }

    static std::string normalizeCompatExtended(std::string_view input) {
        return take(Api::normalize_compat_extended(std::string(input).c_str()));
    }

    static std::string detofu(std::string_view input, opencc_gpu_detofu_level_t level = OPENCC_GPU_DETOFU_EXT_B) {
        return take(Api::detofu(std::string(input).c_str(), level));
    }
};

} // namespace opencc_fmmgpu_detail

class OpenccFmmgpuHelper : public opencc_fmmgpu_detail::Converter<opencc_fmmgpu_detail::GpuApi> {
public:
    explicit OpenccFmmgpuHelper(uint32_t backend = OPENCC_GPU_BACKEND_AUTO, int32_t index = -1)
        : Converter(opencc_gpu_new_with_options(backend, index)) {}

    OpenccFmmgpuHelper(const opencc_gpu_custom_dict_spec_t *specs, size_t count)
        : Converter(opencc_gpu_new_custom(specs, count)) {}

    void setCpuSplit(bool enabled) { check(opencc_gpu_set_cpu_split(handle_.get(), enabled)); }
    std::string adapterName() { return take(opencc_gpu_adapter_name(handle_.get())); }
};

class OpenccFmmgpuCpuHelper : public opencc_fmmgpu_detail::Converter<opencc_fmmgpu_detail::CpuApi> {
public:
    OpenccFmmgpuCpuHelper() : Converter(opencc_cpu_new()) {}

    OpenccFmmgpuCpuHelper(const opencc_cpu_custom_dict_spec_t *specs, size_t count)
        : Converter(opencc_cpu_new_custom(specs, count)) {}

    void setParallel(bool enabled) { check(opencc_cpu_set_parallel(handle_.get(), enabled)); }
};

using OpenccFmmgpuGpuHelper = OpenccFmmgpuHelper;
