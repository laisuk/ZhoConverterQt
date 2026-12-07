#pragma once

#include <QDir>
#include <QAtomicInteger>

#include "ConversionEngine.h"

#include <optional>

class BatchWorker : public QObject {
    Q_OBJECT

public:
    BatchWorker(QStringList files,
                QString outDir,
                OpenccFmmsegHelper *converter,
                const opencc_config_t &config,
                bool isPunctuation,
                bool convertFilename,
                bool addPdfPageHeader,
                bool autoReflowPdf,
                bool compactPdf,
                bool autoDetectCjkEncoding = false,
                QObject *parent = nullptr);

    BatchWorker(QStringList files,
                QString outDir,
                ConversionEngine::Dictionaries dictionaries,
                bool enableGpu,
                const opencc_config_t &config,
                bool isPunctuation,
                bool convertFilename,
                bool addPdfPageHeader,
                bool autoReflowPdf,
                bool compactPdf,
                bool autoDetectCjkEncoding = false,
                QObject *parent = nullptr);

public slots:
    void process();

    void requestCancel();

signals:
    void log(const QString &line);

    void progress(int current, int total); // (idx, total)
    void finished(bool cancelled);

    void error(const QString &msg);
    void gpuInitializationFailed(const QString &reason);

private:
    void processOneFile(int idx, int total, const QString &path);

    void processPdf(int idx, int total, const QString &path, const QString &baseName);

    QStringList m_files;
    QString m_outDir;
    const OpenccFmmsegHelper *m_borrowedCpu = nullptr;
    ConversionEngine::Dictionaries m_dictionaries;
    std::optional<ConversionEngine> m_converter;
    bool m_enableGpu;
    opencc_config_t m_config;
    bool m_isPunctuation;
    bool m_convertFilename;
    bool m_addPdfPageHeader;
    bool m_autoReflowPdf;
    bool m_compactPdf;
    bool m_autoDetectCjkEncoding;

    QAtomicInteger<bool> m_cancelRequested;
};
