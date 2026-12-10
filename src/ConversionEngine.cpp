#include "ConversionEngine.h"

#include <QCoreApplication>
#include <QDir>
#include <QLibrary>

#if (defined(Q_OS_WIN) || defined(Q_OS_LINUX) || defined(Q_OS_MACOS)) \
    && __has_include("../opencc_fmmgpu/opencc_fmmgpu_capi.h")
#include "../opencc_fmmgpu/opencc_fmmgpu_capi.h"
#define ZHO_HAS_GPU_API
#endif

class ConversionEngine::GpuConverter {
public:
    explicit GpuConverter(const Dictionaries &dictionaries) {
#ifdef ZHO_HAS_GPU_API
#ifdef Q_OS_WIN
        const auto libraryName = QStringLiteral("opencc_fmmgpu_capi.dll");
#elif defined(Q_OS_MACOS)
        const auto libraryName = QStringLiteral("../Frameworks/libopencc_fmmgpu_capi.dylib");
#else
        const auto libraryName = QStringLiteral("libopencc_fmmgpu_capi.so");
#endif
        const auto path = QDir(QCoreApplication::applicationDirPath()).filePath(libraryName);
        auto library = std::make_unique<QLibrary>(path);
        if (!library->load())
            throw std::runtime_error(library->errorString().toStdString());
        m_library.reset(library.release());

        const auto abiNumber = resolve<decltype(&opencc_gpu_abi_number)>("opencc_gpu_abi_number");
        if (abiNumber() != 1)
            throw std::runtime_error("Unsupported OpenCC GPU ABI version.");

        const auto create = resolve<decltype(&opencc_gpu_new_with_options)>("opencc_gpu_new_with_options");
        const auto destroy = resolve<decltype(&opencc_gpu_delete)>("opencc_gpu_delete");
        const auto setCpuSplit = resolve<decltype(&opencc_gpu_set_cpu_split)>("opencc_gpu_set_cpu_split");
        m_convert = resolve<decltype(&opencc_gpu_convert_cfg)>("opencc_gpu_convert_cfg");
        m_configId = resolve<decltype(&opencc_gpu_config_name_to_id)>("opencc_gpu_config_name_to_id");
        m_lastError = resolve<decltype(&opencc_gpu_last_error)>("opencc_gpu_last_error");
        m_free = resolve<decltype(&opencc_gpu_string_free)>("opencc_gpu_string_free");

        m_handle = Handle(create(OPENCC_GPU_BACKEND_AUTO, -1), destroy);
        if (!m_handle || !setCpuSplit(m_handle.get(), false))
            throw std::runtime_error(lastError());

        if (!dictionaries.empty()) {
            const auto apply = resolve<decltype(&opencc_gpu_apply_custom_dicts)>("opencc_gpu_apply_custom_dicts");
            std::vector<std::vector<opencc_gpu_custom_pair_t>> pairs(dictionaries.size());
            std::vector<opencc_gpu_custom_dict_spec_t> specs;
            specs.reserve(dictionaries.size());
            for (size_t i = 0; i < dictionaries.size(); ++i) {
                const auto &dictionary = dictionaries[i];
                auto &entries = pairs[i];
                entries.reserve(dictionary.pairs.size());
                for (const auto &[source, target] : dictionary.pairs)
                    entries.push_back({source.c_str(), target.c_str()});
                specs.push_back({dictionary.slot, dictionary.mode, entries.data(), entries.size()});
            }
            if (!apply(m_handle.get(), specs.data(), specs.size()))
                throw std::runtime_error(lastError());
        }
#else
        Q_UNUSED(dictionaries);
        throw std::runtime_error("This build has no GPU API for this platform.");
#endif
    }

    [[nodiscard]] std::string convert(const char *utf8, opencc_config_t config, bool punctuation) const {
#ifdef ZHO_HAS_GPU_API
        const char *name = opencc_config_id_to_name(config);
        opencc_gpu_config_t id = 0;
        if (!name || !m_configId(name, &id))
            throw std::runtime_error("Unsupported GPU conversion configuration.");
        const std::unique_ptr<char, decltype(&opencc_gpu_string_free)> output(
            m_convert(m_handle.get(), utf8, id, punctuation), m_free);
        if (!output)
            throw std::runtime_error(lastError());
        return output.get();
#else
        Q_UNUSED(utf8);
        Q_UNUSED(config);
        Q_UNUSED(punctuation);
        throw std::runtime_error("This build has no GPU API for this platform.");
#endif
    }

private:
#ifdef ZHO_HAS_GPU_API
    template <typename Function>
    [[nodiscard]] Function resolve(const char *name) const {
        const auto symbol = m_library->resolve(name);
        if (!symbol)
            throw std::runtime_error(m_library->errorString().toStdString());
        return reinterpret_cast<Function>(symbol);
    }

    [[nodiscard]] std::string lastError() const {
        const std::unique_ptr<char, decltype(&opencc_gpu_string_free)> error(m_lastError(), m_free);
        return error ? error.get() : "Unknown GPU error";
    }

    struct UnloadLibrary {
        void operator()(QLibrary *library) const {
            library->unload();
            delete library;
        }
    };
    using Handle = std::unique_ptr<opencc_gpu_handle, decltype(&opencc_gpu_delete)>;

    std::unique_ptr<QLibrary, UnloadLibrary> m_library;
    Handle m_handle{nullptr, nullptr};
    decltype(&opencc_gpu_convert_cfg) m_convert = nullptr;
    decltype(&opencc_gpu_config_name_to_id) m_configId = nullptr;
    decltype(&opencc_gpu_last_error) m_lastError = nullptr;
    decltype(&opencc_gpu_string_free) m_free = nullptr;
#endif
};

ConversionEngine::ConversionEngine()
    : m_ownedCpu(std::make_unique<OpenccFmmsegHelper>()), m_cpu(m_ownedCpu.get()) {}

ConversionEngine::ConversionEngine(Dictionaries dictionaries)
    : m_dictionaries(std::move(dictionaries)),
      m_ownedCpu(std::make_unique<OpenccFmmsegHelper>(m_dictionaries)),
      m_cpu(m_ownedCpu.get()) {}

ConversionEngine::ConversionEngine(const OpenccFmmsegHelper &cpu) : m_cpu(&cpu) {}

ConversionEngine::~ConversionEngine() = default;

void ConversionEngine::enableGpu(const bool enabled) {
    if (enabled && !m_gpu)
        m_gpu = std::make_unique<GpuConverter>(m_dictionaries);
    m_gpuEnabled = enabled;
}

void ConversionEngine::applyDictionaries(Dictionaries dictionaries) {
    auto candidate = std::make_unique<OpenccFmmsegHelper>(dictionaries);
    auto gpuCandidate = m_gpuEnabled ? std::make_unique<GpuConverter>(dictionaries) : nullptr;
    m_ownedCpu = std::move(candidate);
    m_cpu = m_ownedCpu.get();
    m_gpu = std::move(gpuCandidate);
    m_dictionaries = std::move(dictionaries);
}

std::string ConversionEngine::convert(const std::string_view utf8, const opencc_config_t config,
                                      const bool punctuation) const {
    if (m_gpuEnabled) {
        const std::string terminated(utf8);
        return m_gpu->convert(terminated.c_str(), config, punctuation);
    }

    OpenccFmmsegHelper::clearLastError();
    auto output = m_cpu->convert_cfg(utf8, config, punctuation);
    auto error = OpenccFmmsegHelper::lastError();
    if (error != "No error")
        throw std::runtime_error(std::move(error));
    return output;
}
