#pragma once

#include "OpenccFmmsegHelper.hpp"

#include <memory>
#include <string_view>

class ConversionEngine {
public:
    using Dictionaries = std::vector<OpenccFmmsegHelper::CustomDictSpec>;

    ConversionEngine();
    explicit ConversionEngine(Dictionaries dictionaries);
    explicit ConversionEngine(const OpenccFmmsegHelper &cpu);
    ~ConversionEngine();

    [[nodiscard]] const OpenccFmmsegHelper &cpu() const { return *m_cpu; }
    [[nodiscard]] const Dictionaries &dictionaries() const { return m_dictionaries; }
    [[nodiscard]] bool gpuEnabled() const { return m_gpuEnabled; }
    [[nodiscard]] const char *backendName() const { return gpuEnabled() ? "GPU" : "CPU"; }

    void enableGpu(bool enabled);
    void applyDictionaries(Dictionaries dictionaries);
    [[nodiscard]] std::string convert(std::string_view utf8, opencc_config_t config, bool punctuation) const;

private:
    class GpuConverter;
    Dictionaries m_dictionaries;
    std::unique_ptr<OpenccFmmsegHelper> m_ownedCpu;
    const OpenccFmmsegHelper *m_cpu;
    std::unique_ptr<GpuConverter> m_gpu;
    bool m_gpuEnabled = false;
};
