// BatchWorker.cpp
#include "batchworker.h"
#include "PdfExtractWorker.h"

#include <QFileInfo>
#include <QFile>
#include <QPlainTextEdit>
#include <QTextStream>
#include <utility>

#include "filetype_utils.h"
#include "TextEncoding.h"
#include "OfficeConverter.hpp"

class QPlainTextEdit;

BatchWorker::BatchWorker(QStringList files,
                         QString outDir,
                         OpenccFmmsegHelper *converter,
                         const opencc_config_t &config,
                         const bool isPunctuation,
                         const bool convertFilename,
                         const bool addPdfPageHeader,
                         const bool autoReflowPdf,
                         const bool compactPdf,
                         const bool autoDetectCjkEncoding,
                         QObject *parent)
    : BatchWorker(std::move(files), std::move(outDir), {}, false, config, isPunctuation,
                  convertFilename, addPdfPageHeader, autoReflowPdf, compactPdf,
                  autoDetectCjkEncoding, parent) {
    m_borrowedCpu = converter;
}

BatchWorker::BatchWorker(QStringList files,
                         QString outDir,
                         ConversionEngine::Dictionaries dictionaries,
                         const bool enableGpu,
                         const opencc_config_t &config,
                         const bool isPunctuation,
                         const bool convertFilename,
                         const bool addPdfPageHeader,
                         const bool autoReflowPdf,
                         const bool compactPdf,
                         const bool autoDetectCjkEncoding,
                         QObject *parent)
    : QObject(parent),
      m_files(std::move(files)),
      m_outDir(std::move(outDir)),
      m_dictionaries(std::move(dictionaries)),
      m_enableGpu(enableGpu),
      m_config(config),
      m_isPunctuation(isPunctuation),
      m_convertFilename(convertFilename),
      m_addPdfPageHeader(addPdfPageHeader),
      m_autoReflowPdf(autoReflowPdf),
      m_compactPdf(compactPdf),
      m_autoDetectCjkEncoding(autoDetectCjkEncoding),
      m_cancelRequested(false) {
}

void BatchWorker::requestCancel() {
    m_cancelRequested.storeRelaxed(true);
}

void BatchWorker::process() {
    const qsizetype total = m_files.size();
    if (total == 0) {
        emit finished(false);
        return;
    }

    if (m_cancelRequested.loadRelaxed()) {
        emit log(QStringLiteral("Batch cancelled."));
        emit finished(true);
        return;
    }

    try {
        if (!m_converter) {
            if (m_borrowedCpu)
                m_converter.emplace(*m_borrowedCpu);
            else
                m_converter.emplace(std::move(m_dictionaries));
        }
    } catch (const std::exception &e) {
        emit error(QString("Cannot initialize CPU converter: %1").arg(QString::fromUtf8(e.what())));
        emit finished(false);
        return;
    }
    try {
        m_converter->enableGpu(m_enableGpu);
    } catch (const std::exception &e) {
        const auto reason = QString::fromUtf8(e.what());
        emit error(QString("GPU initialization failed. Using CPU: %1").arg(reason));
        emit gpuInitializationFailed(reason);
    }
    emit log(QString("Batch conversion backend: %1").arg(m_converter->backendName()));

    if (const QDir dir(m_outDir); !dir.exists()) {
        auto _ = dir.mkpath(".");
    }

    for (qsizetype i = 0; i < m_files.size(); ++i) {
        const qsizetype idx = i + 1;

        if (m_cancelRequested.loadRelaxed()) {
            emit log(QStringLiteral("Batch cancelled."));
            emit finished(true);
            return;
        }

        const QString path = m_files.at(i);
        if (QFileInfo fi(path); !fi.exists()) {
            emit log(QString("%1: %2 -> ❌ File not found.")
                .arg(idx)
                .arg(path));
            emit progress(static_cast<int>(idx),
                          static_cast<int>(total));

            continue;
        }

        try {
            processOneFile(static_cast<int>(idx), static_cast<int>(total), path);
        } catch (const std::exception &e) {
            emit error(QString("%1: %2 -> Error: %3")
                .arg(idx)
                .arg(path, QString::fromUtf8(e.what())));
        } catch (...) {
            emit error(QString("%1: %2 -> Unknown error.")
                .arg(idx)
                .arg(path));
        }

        emit progress(static_cast<int>(idx), static_cast<int>(total));
    }

    emit finished(false);
}

void BatchWorker::processOneFile(const int idx, const int total, const QString &path) {
    const QFileInfo fi(path);
    const QString extLower = fi.suffix().toLower();
    const bool noExt = extLower.isEmpty();
    QString baseName = fi.baseName();

    // Optional: convert filename stem (no punctuation for names unless you want it)
    if (m_convertFilename) {
        const QByteArray nameUtf8 = baseName.toUtf8();
        const std::string convertedName =
                m_converter->convert(nameUtf8.constData(), m_config, /*punctuation=*/false);
        baseName = QString::fromStdString(convertedName);
    }

    // --- PDF route (stub, integrate later with your PDF helper if desired) ---
    if (extLower == "pdf") {
        processPdf(idx, total, path, baseName);
        return;
    }

    // --- Office route ---
    if (isOfficeExt(extLower)) {
        // your existing helper
        const QString outPath =
                makeOutputPath(m_outDir, baseName, m_config, extLower);

        if (path == outPath) {
            emit log(QString("%1: %2 -> ❌ Skip: Output Path = Source Path.")
                .arg(idx)
                .arg(outPath));
            return;
        }

        // Reuse the worker's engine and loaded dictionaries; content policy only.
        const TextConverter contentConverter = [this](const std::string_view text) {
            const std::string utf8(text);
            return m_converter->convert(utf8.c_str(), m_config, m_isPunctuation);
        };
        auto [ok, msg] = OfficeConverter::Convert(
            path.toUtf8().toStdString(),
            outPath.toUtf8().toStdString(),
            extLower.toStdString(),
            contentConverter,
            /*keepFont=*/true
        );

        const auto report = QString("%1: %2 -> %3")
                                .arg(idx)
                                .arg(outPath, QString::fromStdString(msg));
        if (ok)
            emit log(report);
        else
            emit error(report);
        return;
    }

    // --- Text-like route (includes NO extension) ---
    if (!isAllowedTextLike(extLower)) {
        emit log(QString("%1: %2 -> ❌ Skip: Unsupported file type.")
            .arg(idx)
            .arg(path));
        return;
    }

    const QString outPath =
            makeOutputPath(m_outDir, baseName, m_config, extLower);

    if (path == outPath) {
        emit log(QString("%1: %2 -> ❌ Skip: Output Path = Source Path.")
            .arg(idx)
            .arg(outPath));
        return;
    }

    QFile inFile(path);
    if (!inFile.open(QIODevice::ReadOnly)) {
        emit log(QString("%1: %2 -> ❌ Error opening for read.")
            .arg(idx)
            .arg(path));
        return;
    }

    QString inputText;
    if (m_autoDetectCjkEncoding) {
        const QByteArray bytes = inFile.readAll();
        if (inFile.error() != QFileDevice::NoError) {
            emit error(QString("Cannot read %1: %2").arg(path, inFile.errorString()));
            return;
        }
        // Keep Qt's Unicode BOM handling, including UTF-32, ahead of heuristics.
        if (bytes.startsWith(QByteArray::fromHex("efbbbf")) ||
            bytes.startsWith(QByteArray::fromHex("fffe")) ||
            bytes.startsWith(QByteArray::fromHex("feff")) ||
            bytes.startsWith(QByteArray::fromHex("0000feff")) || bytes.isEmpty()) {
            inFile.seek(0);
            inputText = QTextStream(&inFile).readAll();
        } else {
            const auto [encoding, bomSize] = EncodingDetector::detect(bytes);
            const QString codec = TextEncoding::codecNameForDetectedEncoding(encoding);
            bool ok = false;
            inputText = TextEncoding::decodeTextBytes(bytes, codec, &ok);
            if (!ok) {
                emit error(QString("Cannot detect or decode text encoding: %1. File skipped.").arg(path));
                return;
            }
            emit log(QString("%1: %2 -> Auto-detected %3").arg(idx).arg(path, codec));
        }
        // Match text-mode reads before writing through a text-mode output file.
        inputText.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    } else {
        inFile.setTextModeEnabled(true);
        inputText = QTextStream(&inFile).readAll();
    }
    inFile.close();

    const QByteArray inputUtf8 = inputText.toUtf8();
    const std::string converted =
            m_converter->convert(inputUtf8.constData(), m_config, m_isPunctuation);

    QFile outFile(outPath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        emit log(QString("%1: %2 -> ❌ Error opening for write: %3")
            .arg(idx)
            .arg(outPath, outFile.errorString()));
        return;
    } {
        QTextStream ts(&outFile);
        ts.setEncoding(QStringConverter::Utf8); // Qt 6
        ts << QString::fromStdString(converted);
    }
    outFile.flush();
    outFile.close();

    if (noExt) {
        emit log(QString("%1: %2 -> ✅ Done (treated as text: no extension).")
            .arg(idx)
            .arg(outPath));
    } else {
        emit log(QString("%1: %2 -> ✅ Done.")
            .arg(idx)
            .arg(outPath));
    }
}

void BatchWorker::processPdf(const int idx, const int total,
                             const QString &path,
                             const QString &baseName) {
    Q_UNUSED(total);

    // PDF 一律輸出為 .txt
    const QString outPath =
            QDir(m_outDir).filePath(baseName + "_" + OpenccFmmsegHelper::config_id_to_name(m_config).data() + ".txt");

    emit log(QString("%1: %2 -> Extracting PDF text...")
        .arg(idx)
        .arg(path));

    // 同步抽取 PDF 文字（含 PageHeader / Reflow / Compact）
    const QString rawText = PdfExtractWorker::extractPdfTextBlocking(
        path,
        m_addPdfPageHeader,
        m_autoReflowPdf,
        m_compactPdf,
        [this]() { return m_cancelRequested.loadRelaxed(); });

    // 被取消或空內容
    if (m_cancelRequested.loadRelaxed()) {
        emit log(QString("%1: %2 -> ❌ Cancelled during PDF extraction.")
            .arg(idx)
            .arg(path));
        return;
    }

    if (rawText.isEmpty()) {
        emit log(QString("%1: %2 -> ❌ Empty or non-text PDF.")
            .arg(idx)
            .arg(path));
        return;
    }

    // OpenCC 轉換
    const QByteArray inputUtf8 = rawText.toUtf8();
    const std::string converted =
            m_converter->convert(
                inputUtf8.constData(),
                m_config,
                m_isPunctuation);

    QFile outFile(outPath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        emit log(QString("%1: %2 -> ❌ Error opening for write: %3")
            .arg(idx)
            .arg(outPath, outFile.errorString()));
        return;
    } {
        QTextStream ts(&outFile);
        ts.setEncoding(QStringConverter::Utf8);
        ts << QString::fromStdString(converted);
    }
    outFile.close();

    emit log(QString("%1: %2 -> ✅ Done.")
        .arg(idx)
        .arg(outPath));
}
