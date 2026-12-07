#include "mainwindow.h"
#include "DictionaryWidget.h"
#include "Theme.h"
#include "DictionaryFile.h"
#include "ui_mainwindow.h"
#include "QClipboard"
#include "QFileDialog"
#include "QSaveFile"
#include <QFontDialog>
#include <QSettings>
#include <QSignalBlocker>
#include "QMessageBox"
#include "QAction"
#include "QActionGroup"
#include <QFileInfo>
#include <QMenu>
#include <QMouseEvent>
#include <QSet>
#include <QTextDocumentFragment>
#include <string>
#include <QElapsedTimer>

#include "TextEncoding.h"
#include "FindReplaceDialog.h"
#include "GoToLine.h"

// #include "opencc_fmmseg_capi.h"
// #include "zhoutilities.h"
#include "draglistwidget.h"
#include "filetype_utils.h"
// #include "OfficeConverterMinizip.hpp"
#include "AboutDialog.h"
#include "ReflowHelper.hpp"
#include "OpenXmlHelper.h"
#include "EpubHelper.h"
#include <QtConcurrent/QtConcurrentRun>
#include <QFutureWatcher>


namespace {
    struct FileDialogState {
        QString directory;
        QString selectedFilter;
    };

    FileDialogState restoreFileDialogState(
        const QString &key,
        const QString &filters) {
        const QSettings settings;

        const QStringList availableFilters =
                filters.split(";;", Qt::SkipEmptyParts);

        QString directory = settings.value(
            key + "/directory",
            QDir::homePath()
        ).toString();

        if (!QDir(directory).exists())
            directory = QDir::homePath();

        const int filterIndex = settings.value(
            key + "/filterIndex", 0
        ).toInt();

        const QString selectedFilter =
                filterIndex >= 0 && filterIndex < availableFilters.size()
                    ? availableFilters.at(filterIndex)
                    : availableFilters.value(0);

        return {.directory = directory, .selectedFilter = selectedFilter};
    }

    void saveFileDialogState(
        const QString &key,
        const QString &filePath,
        const QString &selectedFilter,
        const QString &filters) {
        const QStringList availableFilters =
                filters.split(";;", Qt::SkipEmptyParts);

        QSettings settings;

        settings.setValue(
            key + "/directory",
            QFileInfo(filePath).absolutePath()
        );

        const qsizetype index =
                availableFilters.indexOf(selectedFilter);

        if (index >= 0) {
            settings.setValue(
                key + "/filterIndex",
                index
            );
        }
    }
} // namespace


MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindowClass()) {
    ui->setupUi(this);
    m_dictionaryWidget = new DictionaryWidget(ui->tabDictionary);
    ui->dictionaryLayout->addWidget(m_dictionaryWidget);
    connect(m_dictionaryWidget, &DictionaryWidget::applyRequested, this, [this](const DictionaryRows &rows) {
        if (m_batchThread) {
            ui->statusBar->showMessage(tr("Wait until the batch thread has finished before applying dictionaries."));
            return;
        }
        try {
            ConversionEngine::Dictionaries specs;
            for (int i = 0; i < rows.size(); ++i) {
                const auto &[slot, mode, path] = rows[i];
                if (path.trimmed().isEmpty()) continue;
                bool validSlot = false;
                for (const auto &[id, name]: dictionarySlots()) if (id == slot) validSlot = true;
                if (!validSlot || (mode != OPENCC_CUSTOM_DICT_APPEND && mode != OPENCC_CUSTOM_DICT_OVERRIDE))
                    throw std::runtime_error(
                        QString("Row %1 (%2): invalid slot or mode").arg(i + 1).arg(path).toUtf8().toStdString());
                specs.push_back({.slot = slot, .mode = mode, .pairs = loadDictionaryFile(path.trimmed())});
            }
            const auto slotCount = static_cast<int>(specs.size());
            m_conversion.applyDictionaries(std::move(specs));
            m_dictionaryWidget->setActiveSlotCount(slotCount);
            ui->statusBar->showMessage(slotCount == 0
                                           ? tr("Default dictionary restored.")
                                           : tr("Custom dictionaries applied (%1 slots).").arg(slotCount));
        } catch (const std::exception &error) {
            ui->statusBar->showMessage(tr("Dictionary application failed: %1").arg(QString::fromUtf8(error.what())));
        }
    });
    ui->tabWidget->setCurrentIndex(0);
    this->resize(1000, 720);
    // openccInstance = opencc_new();
    // opencc_set_parallel(openccInstance, false);

    QSettings settings;

    // Settings -> Theme
    auto *themeGroup = new QActionGroup(this);
    themeGroup->setExclusive(true);

    auto addMode = [&](const QString &label, const int mode) {
        auto *action = ui->menuTheme->addAction(label);
        action->setCheckable(true);
        action->setData(mode);
        themeGroup->addAction(action);
        connect(action, &QAction::triggered, this, [mode](bool) {
            QSettings sts;
            sts.setValue("theme/themeMode", mode);
            Theme::apply(mode);
        });
        return action;
    };

    addMode(tr("Follow System"), 0);
    addMode(tr("Light"), 1);
    addMode(tr("Dark"), 2);

    const int savedMode = settings.value("theme/themeMode", 0).toInt();
    const int mode = (savedMode >= 0 && savedMode <= 2) ? savedMode : 0;

    for (QAction *action: themeGroup->actions()) {
        if (action->data().toInt() == mode) {
            action->setChecked(true);
            break;
        }
    }

    if (const QString fontString = settings.value("editor/font").toString();
        !fontString.isEmpty()) {
        if (QFont font; font.fromString(fontString)) {
            ui->tbSource->setFont(font);
            ui->tbDestination->setFont(font);
        }
    }

    // Restore and synchronize editor line-number visibility.
    const bool showLineNumbers =
            settings.value("editor/showLineNumbers", false).toBool();

    ui->actionShowLineNumbers->setChecked(showLineNumbers);
    ui->tbSource->setLineNumbersVisible(showLineNumbers);
    ui->tbDestination->setLineNumbersVisible(showLineNumbers);

    // Apply changes to both editors and persist immediately.
    connect(ui->actionShowLineNumbers, &QAction::toggled,
            this, [this](const bool enabled) {
                ui->tbSource->setLineNumbersVisible(enabled);
                ui->tbDestination->setLineNumbersVisible(enabled);

                QSettings().setValue("editor/showLineNumbers", enabled);
            });

    connect(ui->actionGoToLine, &QAction::triggered,
            this, [this] {
                auto *editor = ui->tbDestination->hasFocus()
                                   ? ui->tbDestination
                                   : ui->tbSource;

                GoToLine::show(editor, this);
            });

    ui->actionConvertFilename->setChecked(
        settings.value("convertFilename", false).toBool()
    );
    ui->actionAutoDetectCjkBatch->setChecked(
        settings.value("batch/autoDetectCjkEncoding", false).toBool()
    );
    ui->actionRememberFileDialogState->setChecked(
        settings.value("rememberFileDialogState", false).toBool()
    );

    settings.beginGroup("pdf");
    ui->actionAddPageHeader->setChecked(
        settings.value("addPageHeader", false).toBool()
    );
    ui->actionCompactPdfText->setChecked(
        settings.value("compactExtractedText", false).toBool()
    );
    ui->actionAutoReflow->setChecked(
        settings.value("autoReflowText", true).toBool()
    );
    settings.endGroup();

    connect(ui->actionConvertFilename, &QAction::toggled,
            this, [](const bool checked) {
                QSettings sts;
                sts.setValue("convertFilename", checked);
            });
    connect(ui->actionAutoDetectCjkBatch, &QAction::toggled,
            this, [](const bool checked) {
                QSettings().setValue("batch/autoDetectCjkEncoding", checked);
            });
    connect(ui->actionRememberFileDialogState, &QAction::toggled,
            this, [](const bool checked) {
                QSettings().setValue("rememberFileDialogState", checked);
            });

    connect(ui->actionAddPageHeader, &QAction::toggled,
            this, [](const bool checked) {
                QSettings sts;
                sts.setValue("pdf/addPageHeader", checked);
            });

    connect(ui->actionCompactPdfText, &QAction::toggled,
            this, [](const bool checked) {
                QSettings sts;
                sts.setValue("pdf/compactExtractedText", checked);
            });

    connect(ui->actionAutoReflow, &QAction::toggled,
            this, [](const bool checked) {
                QSettings sts;
                sts.setValue("pdf/autoReflowText", checked);
            });

    connect(ui->tbSource, &TextEditWidget::fileDropped, this,
            [this](const QString &path) {
                if (path.isEmpty()) {
                    m_currentTextEncoding = QStringLiteral("UTF-8");
                    refreshFromSource();
                    ui->statusBar->showMessage("Text contents dropped");
                    return;
                }

                if (isPdf(path)) {
                    ui->statusBar->showMessage(tr("Opening PDF: %1").arg(path));
                    startPdfExtraction(path);
                    return;
                }

                loadTextFile(path);
            });

    connect(ui->actionFind, &QAction::triggered,
            this, [this] {
                showFindReplace(false);
            });

    connect(ui->actionReplace, &QAction::triggered,
            this, [this] {
                showFindReplace(true);
            });

    ui->lblFileName->setMouseTracking(true);
    ui->lblFileName->setCursor(Qt::ArrowCursor);
    ui->lblFileName->installEventFilter(this);
    ui->lblFileName->setToolTip(
        tr("Click to reload the current text file using a different encoding."));

    // --- Status-bar Cancel button ---
    m_cancelPdfButton = new QPushButton(tr("Cancel"), this);
    m_cancelPdfButton->setObjectName("btnCancelPdf");
    m_cancelPdfButton->setAutoDefault(false);
    m_cancelPdfButton->setFlat(true); // look like status-bar control
    m_cancelPdfButton->hide(); // hidden by default

    ui->statusBar->addPermanentWidget(m_cancelPdfButton);

    connect(m_cancelPdfButton, &QPushButton::clicked,
            this, &MainWindow::onCancelPdfClicked);
    m_openccVersion = opencc_version_string();
    ui->statusBar->showMessage(QString("Loaded: opencc-fmmseg version %1").arg(m_openccVersion));

    const auto setGpuEnabled = [this](const bool enabled) {
        if (m_batchThread) {
            const QSignalBlocker blocker(ui->actionEnableGpuConverter);
            ui->actionEnableGpuConverter->setChecked(m_conversion.gpuEnabled());
            return;
        }
        try {
            m_conversion.enableGpu(enabled);
            QSettings().setValue("converter/enableGpu", enabled);
        } catch (const std::exception &error) {
            revertToCpu(QString::fromUtf8(error.what()));
        }
    };
    ui->actionEnableGpuConverter->setChecked(settings.value("converter/enableGpu", false).toBool());
    connect(ui->actionEnableGpuConverter, &QAction::toggled, this, setGpuEnabled);
    if (ui->actionEnableGpuConverter->isChecked())
        setGpuEnabled(true);
}

MainWindow::~MainWindow() {
    // if (openccInstance != nullptr)
    // {
    //     opencc_delete(openccInstance);
    //     openccInstance = nullptr;
    // }
    delete ui;
}

void MainWindow::on_btnExit_clicked() { this->close(); }

void MainWindow::on_actionExit_triggered() { QApplication::quit(); }

// void MainWindow::on_actionAbout_triggered() {
//     QMessageBox::about(this, "About",
//                        "ZhoConverter version 1.0.0 (c) 2025 Laisuk Lai");
// }
void MainWindow::on_actionAbout_triggered() {
    AboutInfo info;

    // Prefer central metadata instead of hardcoding.
    info.app_name = QCoreApplication::applicationName();
    info.version = QCoreApplication::applicationVersion();
    info.author = "Laisuk Lai";
    info.year = "2026";
    info.description =
            "ZhoConverterQt — OpenCC-based Chinese conversion tool "
            "with document and PDF processing support.";

    info.website_text = "GitHub";
    info.website_url = "https://github.com/laisuk/ZhoConverterQt";

    info.license_text = "MIT License";
    info.license_url = "https://opensource.org/licenses/MIT";

    // Build configuration.
#ifdef NDEBUG
    const QString buildType = "Release";
#else
    const QString buildType = "Debug";
#endif

    // Target platform.
#ifdef Q_OS_WIN
    const QString platform = "Windows";
#elif defined(Q_OS_MACOS)
    const QString platform = "macOS";
#elif defined(Q_OS_LINUX)
    const QString platform = "Linux";
#else
    const QString platform = "Unknown";
#endif

    // Compiler / toolchain.
    QString compiler;

#if defined(Q_CC_CLANG) && defined(Q_CC_MSVC)
    compiler = QString("Clang-cl %1.%2.%3 (MSVC ABI)")
            .arg(__clang_major__)
            .arg(__clang_minor__)
            .arg(__clang_patchlevel__);
#elif defined(Q_CC_CLANG)
    compiler = QString("Clang %1.%2.%3")
            .arg(__clang_major__)
            .arg(__clang_minor__)
            .arg(__clang_patchlevel__);
#elif defined(Q_CC_MSVC)
    compiler = QString("MSVC %1.%2")
            .arg(_MSC_VER / 100)
            .arg(_MSC_VER % 100);
#elif defined(Q_CC_GNU)
    compiler = QString("GCC %1.%2.%3")
            .arg(__GNUC__)
            .arg(__GNUC_MINOR__)
            .arg(__GNUC_PATCHLEVEL__);
#else
    compiler = "Unknown";
#endif

    // Architecture.
#if defined(Q_PROCESSOR_X86_64)
    const QString architecture = "x86_64";
#elif defined(Q_PROCESSOR_ARM_64)
    const QString architecture = "ARM64";
#elif defined(Q_PROCESSOR_X86_32)
    const QString architecture = "x86";
#elif defined(Q_PROCESSOR_ARM)
    const QString architecture = "ARM";
#else
    const QString architecture = "Unknown";
#endif

    // C++ language standard.
#if defined(_MSVC_LANG)
    constexpr long cppStandard = _MSVC_LANG;
#else
    constexpr long cppStandard = __cplusplus;
#endif

    QString cppVersion;
    if constexpr (cppStandard >= 202302L)
        cppVersion = "C++23";
    if constexpr (cppStandard >= 202002L)
        cppVersion = "C++20";
    else if constexpr (cppStandard >= 201703L)
        cppVersion = "C++17";
    else
        cppVersion = QString::number(cppStandard);

    // About details.
    info.details = QString(
                "Qt: %1\n"
                "Build: %2\n"
                "Platform: %3 (%4)\n"
                "Compiler: %5\n"
                "C++ Standard: %6\n"
                "Opencc-Fmmseg: %7")
            .arg(QT_VERSION_STR,
                 buildType,
                 platform,
                 architecture,
                 compiler,
                 cppVersion,
                 m_openccVersion);

    AboutDialog dlg(info, this, windowIcon());
    dlg.exec();
}

void MainWindow::on_actionSelectEditorFont_triggered() {
    bool ok = false;

    const QFont font = QFontDialog::getFont(
        &ok,
        ui->tbSource->font(),
        this,
        tr("Select Editor Font")
    );

    if (!ok)
        return;

    ui->tbSource->setFont(font);
    ui->tbDestination->setFont(font);

    QSettings settings;
    settings.setValue("editor/font", font);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if (watched == ui->lblFileName) {
        auto *label = ui->lblFileName;

        if (event->type() == QEvent::Leave) {
            label->setCursor(Qt::ArrowCursor);
        }

        if (event->type() == QEvent::MouseMove ||
            event->type() == QEvent::MouseButtonPress) {
            const auto *mouseEvent = dynamic_cast<QMouseEvent *>(event);
            const QString text = label->text();
            const QRect rect = label->contentsRect();
            const int textWidth = label->fontMetrics().horizontalAdvance(text);
            const Qt::Alignment alignment = label->alignment();

            int textX = rect.left() + label->margin();

            if (alignment & Qt::AlignRight) {
                textX = rect.right() - label->margin() - textWidth + 1;
            } else if (alignment & Qt::AlignHCenter) {
                textX = rect.left() + (rect.width() - textWidth) / 2;
            }

            const qreal x = mouseEvent->position().x();

            const bool overText =
                    !text.isEmpty() &&
                    x >= textX &&
                    x < textX + textWidth;

            const QString filePath = ui->tbSource->contentFilename;

            const bool canReload =
                    !filePath.isEmpty() &&
                    isEncodingSelectableFile(filePath) &&
                    ui->tabWidget->currentIndex() == 0 &&
                    !m_pdfThread &&
                    !m_batchThread;

            if (event->type() == QEvent::MouseMove) {
                label->setCursor(
                    overText && canReload
                        ? Qt::PointingHandCursor
                        : Qt::ArrowCursor
                );
            }

            if (event->type() == QEvent::MouseButtonPress &&
                mouseEvent->button() == Qt::LeftButton &&
                overText &&
                canReload) {
                showEncodingMenu();
                return true;
            }
        }
    }

    return QMainWindow::eventFilter(watched, event);
}

bool MainWindow::loadTextFile(const QString &filePath,
                              const QString &requestedEncoding,
                              const bool showErrorDialog,
                              const bool strictDecoding) {
    QString actualEncoding = requestedEncoding;

    const auto reportError =
            [this, showErrorDialog, &filePath](const QString &encoding,
                                               const QString &detail) {
        const QString message =
                tr("Failed to load %1 using %2:\n%3")
                .arg(filePath, encoding, detail);

        ui->statusBar->showMessage(message, 8000);

        if (showErrorDialog) {
            QMessageBox::critical(
                this,
                tr("Encoding Error"),
                message);
        }
    };

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        reportError(
            requestedEncoding,
            file.errorString());
        return false;
    }

    QByteArray bytes = file.readAll();

    if (file.error() != QFileDevice::NoError) {
        reportError(
            requestedEncoding,
            file.errorString());
        return false;
    }

    // ------------------------------------------------------------
    // Auto detection
    // ------------------------------------------------------------

    const bool autoDetect =
            requestedEncoding.compare(
                QStringLiteral("Auto"),
                Qt::CaseInsensitive) == 0;

    if (autoDetect) {
        const auto [encoding, bomSize] = EncodingDetector::detect(bytes);

        actualEncoding =
                TextEncoding::codecNameForDetectedEncoding(encoding);

        if (actualEncoding.isEmpty()) {
            /// Encoding could not be identified reliably.
            // Preserve the fallback behavior so the file can still
            // be opened and manually reloaded with another encoding.
            actualEncoding = QStringLiteral("UTF-8");
        }

        // Remove BOM before decoding.
        if (bomSize > 0)
            bytes.remove(0, bomSize);
    }

    // ------------------------------------------------------------
    // Decode
    // ------------------------------------------------------------

    bool decoded = false;

    QString contents =
            TextEncoding::decodeTextBytes(
                bytes,
                actualEncoding,
                &decoded);

    if (!decoded) {
        if (strictDecoding) {
            reportError(
                actualEncoding,
                tr("The file contains invalid byte sequences for this encoding, "
                    "or the encoding is unavailable on this platform."));
            return false;
        }

        // Initial Open/Drop must still load the file so the user can
        // click the filename and choose the correct encoding.
        contents = QString::fromUtf8(bytes);
    }

    // ------------------------------------------------------------
    // Update editor state
    // ------------------------------------------------------------

    ui->tbSource->document()->setPlainText(contents);
    ui->tbSource->contentFilename = filePath;
    // ui->lblFileName->setCursor(Qt::PointingHandCursor);
    ui->lblFileName->setToolTip(
        tr("Click to reload the current text file using a different encoding."));

    m_currentTextEncoding = actualEncoding;
    m_textEncodingWasAutoDetected = autoDetect;

    const int textCode =
            m_conversion.cpu().zhoCheck(
                contents.toStdString());

    update_tbSource_info(textCode);

    if (decoded) {
        if (requestedEncoding.compare(
                QStringLiteral("Auto"),
                Qt::CaseInsensitive) == 0) {
            ui->statusBar->showMessage(
                tr("Auto-detected %1: %2")
                .arg(actualEncoding, filePath));
        } else {
            ui->statusBar->showMessage(
                tr("Loaded as %1: %2")
                .arg(actualEncoding, filePath));
        }
    } else {
        ui->statusBar->showMessage(
            tr("Encoding could not be identified automatically. "
                "Loaded with UTF-8 replacement characters; "
                "click the filename to choose a supported encoding: %1")
            .arg(filePath));
    }

    return true;
}

void MainWindow::showEncodingMenu() {
    const QString filePath = ui->tbSource->contentFilename;
    if (filePath.isEmpty() || ui->tabWidget->currentIndex() != 0 || m_pdfThread || m_batchThread)
        return;

    if (!isEncodingSelectableFile(filePath)) {
        ui->statusBar->showMessage(
            tr("Encoding selection is only available for plain text files."));
        return;
    }

    struct EncodingChoice {
        const char *label;
        const char *codec;
    };

    static constexpr EncodingChoice encodings[] = {
        {.label = "Auto Detect", .codec = "Auto"},
        {.label = "UTF-8", .codec = "UTF-8"},
        {.label = "GB18030 / GBK", .codec = "GB18030"},
        {.label = "Big5 / CP950", .codec = "Big5"},
        {.label = "Shift-JIS / CP932", .codec = "Shift-JIS"},
#ifdef Q_OS_WIN
        {.label = "Big5-HKSCS (CP950 fallback)", .codec = "Big5-HKSCS"},
#else
        {.label = "Big5-HKSCS", .codec = "Big5-HKSCS"},
#endif
        {.label = "UTF-16 LE", .codec = "UTF-16LE"},
        {.label = "UTF-16 BE", .codec = "UTF-16BE"},
        {.label = "UTF-32 LE", .codec = "UTF-32LE"},
        {.label = "UTF-32 BE", .codec = "UTF-32BE"},
    };

    QMenu menu(this);

    for (const auto &[label, codec]: encodings) {
        QAction *action = menu.addAction(QString::fromLatin1(label));
        action->setCheckable(true);

        const QString codecName = QString::fromLatin1(codec);
        action->setChecked(
            codecName.compare(m_currentTextEncoding, Qt::CaseInsensitive) == 0);
        action->setData(codecName);
    }

    const QPoint pos =
            ui->lblFileName->mapToGlobal(ui->lblFileName->rect().bottomLeft());

    if (const QAction *selected = menu.exec(pos)) {
        if (ui->tbSource->contentFilename != filePath)
            return;

        reloadCurrentTextFile(selected->data().toString());
    }
}

void MainWindow::reloadCurrentTextFile(const QString &encoding) {
    const QString filePath = ui->tbSource->contentFilename;
    if (filePath.isEmpty() ||
        ui->tabWidget->currentIndex() != 0 ||
        m_pdfThread ||
        m_batchThread ||
        !isEncodingSelectableFile(filePath))
        return;

    loadTextFile(filePath, encoding, true, true);
}

bool MainWindow::isEncodingSelectableFile(const QString &filePath) {
    if (isPdf(filePath))
        return false;

    const QString suffix = QFileInfo(filePath).suffix().toLower();

    static const QSet<QString> documentSuffixes = {
        QStringLiteral("docx"),
        QStringLiteral("xlsx"),
        QStringLiteral("pptx"),
        QStringLiteral("odt"),
        QStringLiteral("ods"),
        QStringLiteral("odp"),
        QStringLiteral("epub"),
    };

    return !documentSuffixes.contains(suffix);
}


// MainWindow.cpp
void MainWindow::startPdfExtraction(const QString &filePath) {
    // Clean up any previous thread/worker if needed
    cleanupPdfThread();

    m_currentPdfFilePath = filePath; // <--- remember PDF path
    m_pdfThread = new QThread(this);
    m_pdfWorker = new PdfExtractWorker(filePath, /*addPdfPageHeader=*/ui->actionAddPageHeader->isChecked());

    m_pdfWorker->moveToThread(m_pdfThread);

    // When thread starts -> do work
    connect(m_pdfThread, &QThread::started,
            m_pdfWorker, &PdfExtractWorker::process);

    // Progress → update status bar text / emoji bar
    connect(m_pdfWorker, &PdfExtractWorker::progressChanged,
            this, [this](const int percent, const QString &bar) {
                ui->statusBar->showMessage("Loading PDF  " + bar + "  " + QString::number(percent) + "%");
            });

    // Normal finish
    connect(m_pdfWorker, &PdfExtractWorker::finished,
            this, &MainWindow::onPdfExtractionFinished);

    // Cancelled
    connect(m_pdfWorker, &PdfExtractWorker::cancelled,
            this, &MainWindow::onPdfExtractionCancelled);

    // Error
    connect(m_pdfWorker, &PdfExtractWorker::errorOccurred,
            this, &MainWindow::onPdfExtractionError);

    // Cleanup when thread exits
    connect(m_pdfThread, &QThread::finished,
            m_pdfWorker, &QObject::deleteLater);
    connect(m_pdfThread, &QThread::finished,
            m_pdfThread, &QObject::deleteLater);

    // --- Show Cancel button while running ---
    m_cancelPdfButton->setEnabled(true);
    m_cancelPdfButton->show();

    m_pdfThread->start();
}


void MainWindow::onCancelPdfClicked() const {
    if (m_pdfWorker) {
        m_pdfWorker->requestCancel();
        m_cancelPdfButton->setEnabled(false);
        ui->statusBar->showMessage(
            tr("Cancelling PDF extraction..."));
    } else if (m_batchWorker) {
        m_batchWorker->requestCancel();
        m_cancelPdfButton->setEnabled(false);
        ui->statusBar->showMessage(
            tr("Cancelling batch..."));
    }
}

// void MainWindow::onCancelPdfClicked() const {
//     if (m_pdfWorker) {
//         // Existing PDF cancel logic
//         // e.g. m_pdfWorker->requestCancel();
//         ui->statusBar->showMessage("Cancelling PDF extraction...");
//     } else if (m_batchWorker) {
//         m_batchWorker->requestCancel();
//         ui->statusBar->showMessage("Cancelling batch...");
//     }
// }

void MainWindow::onPdfExtractionFinished(const QString &text) {
    // Hide cancel button
    m_cancelPdfButton->hide();

    // Put extracted text into tbSource (Even if partially canceled,
    // but our worker only emits finished() when not canceled)
    QString isReflow = "";
    if (!text.isEmpty()) {
        if (ui->actionAutoReflow->isChecked()) {
            isReflow = "(Reflowed)";
            // Convert to UTF-8 std::string
            const QByteArray utf8 = text.toUtf8();
            const std::string input(utf8.constData(),
                                    static_cast<std::size_t>(utf8.size()));

            const bool addPdfPageHeader = ui->actionAddPageHeader->isChecked();
            const bool compact = ui->actionCompactPdfText->isChecked();

            const std::string reflowed =
                    pdfium::ReflowCjkParagraphs(input, addPdfPageHeader, compact);

            // Back to QString
            const QString out = QString::fromUtf8(reflowed.c_str(),
                                                  static_cast<int>(reflowed.size()));

            ui->tbSource->document()->setPlainText(out);
        } else {
            ui->tbSource->document()->setPlainText(text);
        }

        ui->tbSource->contentFilename = m_currentPdfFilePath;
        m_currentTextEncoding = QStringLiteral("UTF-8");

        // Run your language detection / info update
        const int text_code = m_conversion.cpu().zhoCheck(text.toStdString());
        update_tbSource_info(text_code);
    }

    ui->statusBar->showMessage(
        tr("✅ PDF loaded %1: %2").arg(isReflow, m_currentPdfFilePath));

    cleanupPdfThread();

    m_currentPdfFilePath.clear();
}

void MainWindow::onPdfExtractionCancelled(const QString &partialText) {
    m_cancelPdfButton->hide();

    // Put partial text into tbSource
    if (!partialText.isEmpty()) {
        ui->tbSource->document()->setPlainText(partialText);
        ui->tbSource->contentFilename = m_currentPdfFilePath;
        m_currentTextEncoding = QStringLiteral("UTF-8");

        const int text_code = m_conversion.cpu().zhoCheck(partialText.toStdString());
        update_tbSource_info(text_code);
    }

    ui->statusBar->showMessage(
        tr("❌ PDF loading cancelled: %1").arg(m_currentPdfFilePath)
    );

    cleanupPdfThread();
    m_currentPdfFilePath.clear();
}


void MainWindow::onPdfExtractionError(const QString &message) {
    ui->statusBar->showMessage(tr("Error: %1").arg(message), 5000);
    m_cancelPdfButton->hide();

    cleanupPdfThread();
}

void MainWindow::cleanupPdfThread() {
    if (m_pdfThread) {
        m_pdfThread->quit(); // ask thread to stop event loop
        m_pdfThread->wait(); // block until fully stopped

        // deleteLater for worker & thread is already connected,
        // so we just reset pointers here.
        m_pdfThread = nullptr;
        m_pdfWorker = nullptr;
    }
}

void MainWindow::startDocxExtractAction(const QString &fileName) {
    ui->statusBar->showMessage(tr("Extracting DOCX: %1").arg(fileName));

    auto *watcher = new QFutureWatcher<QString>(this);

    connect(watcher, &QFutureWatcher<QString>::finished,
            this, [this, watcher, fileName]() {
                try {
                    const QString text = watcher->result();

                    setExtractedSource(fileName, text);

                    ui->statusBar->showMessage(
                        tr("DOCX extraction completed: %1").arg(fileName));
                } catch (const std::exception &e) {
                    QMessageBox::warning(
                        this,
                        tr("DOCX Extraction Failed"),
                        QString::fromUtf8(e.what()));
                }

                watcher->deleteLater();
            });

    watcher->setFuture(QtConcurrent::run([fileName]() {
        return OpenXmlHelper::extractDocxAllText(fileName);
    }));
}

void MainWindow::startOdtExtractAction(const QString &fileName) {
    ui->statusBar->showMessage(tr("Extracting ODT: %1").arg(fileName));

    auto *watcher = new QFutureWatcher<QString>(this);

    connect(watcher, &QFutureWatcher<QString>::finished,
            this, [this, watcher, fileName]() {
                try {
                    const QString text = watcher->result();

                    setExtractedSource(fileName, text);

                    ui->statusBar->showMessage(
                        tr("ODT extraction completed: %1").arg(fileName));
                } catch (const std::exception &e) {
                    QMessageBox::warning(
                        this,
                        tr("ODT Extraction Failed"),
                        QString::fromUtf8(e.what()));
                }

                watcher->deleteLater();
            });

    watcher->setFuture(QtConcurrent::run([fileName]() {
        return OpenXmlHelper::extractOdtAllText(fileName);
    }));
}

void MainWindow::startEpubExtractAction(const QString &fileName) {
    ui->statusBar->showMessage(
        tr("Extracting EPUB: %1").arg(fileName));

    auto *watcher = new QFutureWatcher<QString>(this);

    connect(watcher, &QFutureWatcher<QString>::finished,
            this, [this, watcher, fileName]() {
                try {
                    const QString text = watcher->result();

                    setExtractedSource(fileName, text);

                    ui->statusBar->showMessage(
                        tr("EPUB extraction completed: %1").arg(fileName));
                } catch (const std::exception &e) {
                    QMessageBox::warning(
                        this,
                        tr("EPUB Extraction Failed"),
                        QString::fromUtf8(e.what()));
                }

                watcher->deleteLater();
            });

    watcher->setFuture(QtConcurrent::run([fileName]() {
        return EpubHelper::extractEpubAllText(fileName);
    }));
}

void MainWindow::setExtractedSource(const QString &filePath,
                                    const QString &text) {
    ui->tbSource->setPlainText(text);
    ui->tbSource->contentFilename = filePath;

    m_currentTextEncoding = QStringLiteral("UTF-8");
    m_textEncodingWasAutoDetected = false;

    const int textCode =
            m_conversion.cpu().zhoCheck(text.toStdString());

    update_tbSource_info(textCode);

    // Document extraction does not support encoding reload.
    ui->lblFileName->setCursor(Qt::ArrowCursor);
    ui->lblFileName->setToolTip(
        tr("Encoding reload is unavailable for document files."));
}

// ------------------------------------
// Batch Slots
// ------------------------------------

void MainWindow::onBatchProgress(const int current, const int total) const {
    ui->statusBar->showMessage(
        QString("Processing %1/%2...").arg(current).arg(total));
}

void MainWindow::onBatchError(const QString &msg) const {
    ui->tbPreview->appendPlainText(QString("[Error] %1").arg(msg));
    ui->statusBar->showMessage(msg);

    m_cancelPdfButton->hide();
    // enableBatchUi(); // if you disable above
}

void MainWindow::onBatchFinished(const bool cancelled) const {
    if (cancelled) {
        ui->tbPreview->appendPlainText("❌ Batch cancelled.");
        ui->statusBar->showMessage("❌ Batch cancelled.");
    } else {
        ui->tbPreview->appendPlainText("✅ Batch conversion completed.");
        ui->statusBar->showMessage("Batch completed.");
    }

    m_cancelPdfButton->hide();
    // enableBatchUi(); // if you disable above
}

void MainWindow::revertToCpu(const QString &reason) {
    m_conversion.enableGpu(false);
    const QSignalBlocker blocker(ui->actionEnableGpuConverter);
    ui->actionEnableGpuConverter->setChecked(false);
    QSettings().setValue("converter/enableGpu", false);
    ui->statusBar->showMessage(tr("GPU initialization failed. Using CPU: %1").arg(reason));
}

void MainWindow::onBatchThreadFinished() {
    auto *thread = qobject_cast<QThread *>(sender());
    if (thread) thread->wait();
    if (thread != m_batchThread) {
        if (thread) thread->deleteLater();
        return;
    }
    if (thread) thread->deleteLater();
    m_batchThread = nullptr;
    m_batchWorker = nullptr;
    m_dictionaryWidget->setApplyEnabled(true);
    ui->actionEnableGpuConverter->setEnabled(true);
}

void MainWindow::cleanupBatchThread() {
    if (m_batchThread) {
        m_batchThread->quit();
        m_batchThread->wait();
        m_batchThread = nullptr;
        m_batchWorker = nullptr;
    }
}


void MainWindow::update_tbSource_info(const int text_code) const {
    switch (text_code) {
        case 2:
            ui->rbS2t->setChecked(true);
            ui->lblSourceCode->setText(u8"zh-Hans (简体)");
            break;
        case 1:
            ui->rbT2s->setChecked(true);
            ui->lblSourceCode->setText(u8"zh-Hant (繁体)");
            break;
        case -1:
            ui->lblSourceCode->setText(u8"unknown (未知)");
            break;
        default:
            ui->lblSourceCode->setText(u8"non-zho （其它）");
            break;
    }
    ui->lblFileName->setText(
        ui->tbSource->contentFilename.section("/", -1, -1));

    // if (!ui->tbSource->contentFilename.isEmpty())
    // {
    //     ui->statusBar->showMessage("File: " + ui->tbSource->contentFilename);
    // }
}

QString MainWindow::getCurrentConfig() const {
    QString config;
    if (ui->rbManual->isChecked()) {
        config = ui->cbManual->currentText().split(' ').first();
    } else {
        config =
                ui->rbS2t->isChecked()
                    ? (ui->rbStd->isChecked()
                           ? "s2t"
                           : (ui->rbHK->isChecked()
                                  ? "s2hk"
                                  : (ui->cbTWCN->isChecked()
                                         ? "s2twp"
                                         : "s2tw")))
                    : (ui->rbStd->isChecked()
                           ? "t2s"
                           : (ui->rbHK->isChecked()
                                  ? "hk2s"
                                  : (ui->cbTWCN->isChecked()
                                         ? "tw2sp"
                                         : "tw2s")));
    }
    return config;
}

opencc_config_t MainWindow::getCurrentConfigId() const {
    if (ui->rbManual->isChecked()) {
        return OpenccFmmsegHelper::config_name_to_id(
            ui->cbManual->currentText()
            .split(' ')
            .first()
            .toStdString()
        );
    }

    if (ui->rbS2t->isChecked()) {
        if (ui->rbHK->isChecked()) {
            return ui->cbTWCN->isChecked()
                       ? OPENCC_CONFIG_S2HKP
                       : OPENCC_CONFIG_S2HK;
        }

        if (ui->rbStd->isChecked()) {
            return OPENCC_CONFIG_S2T;
        }

        return ui->cbTWCN->isChecked()
                   ? OPENCC_CONFIG_S2TWP
                   : OPENCC_CONFIG_S2TW;
    }

    if (ui->rbT2s->isChecked()) {
        if (ui->rbHK->isChecked()) {
            return ui->cbTWCN->isChecked()
                       ? OPENCC_CONFIG_HK2SP
                       : OPENCC_CONFIG_HK2S;
        }

        if (ui->rbStd->isChecked()) {
            return OPENCC_CONFIG_T2S;
        }

        return ui->cbTWCN->isChecked()
                   ? OPENCC_CONFIG_TW2SP
                   : OPENCC_CONFIG_TW2S;
    }

    return OPENCC_CONFIG_S2TW;
}

void MainWindow::on_tabWidget_currentChanged(const int index) const {
    ui->btnProcess->setEnabled(index < 2 && !m_pdfThread && !m_batchThread);
    switch (index) {
        case 0:
            ui->btnOpenFile->setEnabled(!m_pdfThread && !m_batchThread);
            ui->lblFileName->setVisible(true);
            ui->lblFileName->setEnabled(!m_pdfThread && !m_batchThread);
            ui->btnSaveAs->setEnabled(true);
            break;
        case 1:
        case 2:
            ui->btnOpenFile->setEnabled(false);
            ui->lblFileName->setVisible(false);
            ui->btnSaveAs->setEnabled(false);
            break;
        default:
            break;
    }
}

void MainWindow::on_rbStd_clicked() const {
    // ui->cbTWCN->setCheckState(Qt::Unchecked);
    ui->cbTWCN->setEnabled(false);
}

void MainWindow::on_rbHK_clicked() const {
    ui->cbTWCN->setEnabled(true);
    // ui->cbTWCN->setCheckState(Qt::Unchecked);
}

void MainWindow::on_rbZHTW_clicked() const {
    ui->cbTWCN->setEnabled(true);
    // ui->cbTWCN->setCheckState(Qt::Checked);
}

void MainWindow::on_cbTWCN_stateChanged(const int state) const {
    if (state && ui->rbStd->isChecked()) {
        ui->rbZHTW->setChecked(true);
    }
}

void MainWindow::on_btnPaste_clicked() {
    if (QGuiApplication::clipboard()->text().isEmpty() ||
        QGuiApplication::clipboard()->text().isNull()) {
        ui->statusBar->showMessage("Clipboard empty");
        return;
    }

    QString text;

    try {
        text = QGuiApplication::clipboard()->text();
        ui->tbSource->document()->setPlainText(text);
        ui->tbSource->contentFilename.clear();
        m_currentTextEncoding = QStringLiteral("UTF-8");
        ui->statusBar->showMessage("Clipboard contents pasted.");
    } catch (...) {
        ui->statusBar->showMessage("Clipboard error.");
        return;
    }
    const int text_code = m_conversion.cpu().zhoCheck(text.toStdString());
    update_tbSource_info(text_code);
}

void MainWindow::on_btnProcess_clicked() {
    const opencc_config_t config = getCurrentConfigId();
    const bool is_punctuation = ui->cbPunctuation->isChecked();

    if (const int tab = ui->tabWidget->currentIndex(); tab == 0) {
        main_process(config, is_punctuation);
    } else if (tab == 1) {
        // batch_process(config, is_punctuation);
        startBatchProcess(config, is_punctuation);
    }
} // on_btnProcess_clicked

// ----- single text conversion -----
void MainWindow::main_process(const opencc_config_t &config, const bool is_punctuation) const {
    const QTextCursor cursor = ui->tbSource->textCursor();
    const bool hasSelection = cursor.hasSelection();

    const QString input = hasSelection
                              ? cursor.selection().toPlainText()
                              : ui->tbSource->toPlainText();

    if (input.isEmpty()) {
        ui->statusBar->showMessage(
            hasSelection ? "Selected source content is empty" : "Source content is empty"
        );
        return;
    }

    const QByteArray inUtf8 = input.toUtf8();

    QElapsedTimer timer;
    timer.start();

    std::string output;
    try {
        output = m_conversion.convert(std::string_view(inUtf8), config, is_punctuation);
    } catch (const std::exception &error) {
        ui->statusBar->showMessage(tr("%1 conversion failed: %2")
                                       .arg(m_conversion.backendName(), QString::fromUtf8(error.what())));
        return;
    }

    const double elapsedMs = static_cast<double>(timer.nsecsElapsed()) / 1'000'000.0;
    if (ui->rbManual->isChecked()) {
        ui->lblDestinationCode->setText(ui->cbManual->currentText());
    } else if (!ui->lblSourceCode->text().contains("non")) {
        ui->lblDestinationCode->setText(
            ui->rbS2t->isChecked() ? u8"zh-Hant (繁体)" : u8"zh-Hans (简体)"
        );
    } else {
        ui->lblDestinationCode->setText(u8"non-zho （其它）");
    }

    ui->tbDestination->document()->setPlainText(QString::fromUtf8(output));

    const QString sourceKind = hasSelection ? "Selected text" : "Source text";
    ui->statusBar->showMessage(
        QString("%1 conversion completed in %2 ms. (%3, %4)")
        .arg(sourceKind)
        .arg(elapsedMs, 0, 'f', 1)
        .arg(opencc_config_id_to_name(config), m_conversion.backendName())
    );
}


void MainWindow::batch_process(const opencc_config_t &config, const bool is_punctuation) {
    startBatchProcess(config, is_punctuation);
}


void MainWindow::startBatchProcess(const opencc_config_t &config,
                                   const bool isPunctuation) {
    if (m_batchThread) {
        ui->statusBar->showMessage(tr("A batch conversion is already running."));
        return;
    }

    // ---- pre-checks (same as before)
    if (ui->listSource->count() == 0) {
        ui->statusBar->showMessage("Nothing to convert: Empty file list.");
        return;
    }

    const QString outDir = ui->lineEditDir->text();
    if (!QDir(outDir).exists()) {
        QMessageBox msg;
        msg.setWindowTitle("Attention");
        msg.setIcon(QMessageBox::Information);
        msg.setText("Invalid output directory.");
        msg.setInformativeText("Output directory:\n" + outDir + "\n not found.");
        msg.exec();
        ui->lineEditDir->setFocus();
        ui->statusBar->showMessage("Invalid output directory.");
        return;
    }

    // Collect file list from QListWidget
    QStringList files;
    files.reserve(ui->listSource->count());
    for (int i = 0; i < ui->listSource->count(); ++i) {
        files << ui->listSource->item(i)->text();
    }

    ui->tbPreview->clear();
    ui->statusBar->showMessage("Starting batch conversion...");

    // Optionally disable UI controls while running
    // disableBatchUi(); // implement as you like

    m_batchThread = new QThread(this);
    m_batchWorker = new BatchWorker(
        files,
        outDir,
        m_conversion.dictionaries(),
        m_conversion.gpuEnabled(),
        config,
        isPunctuation,
        ui->actionConvertFilename->isChecked(), // same as Python
        ui->actionAddPageHeader->isChecked(), // 是否加 === [Page x/y] ===
        ui->actionAutoReflow->isChecked(), // 自動重排
        ui->actionCompactPdfText->isChecked(), // 緊湊模式
        ui->actionAutoDetectCjkBatch->isChecked(),
        nullptr
    );

    m_batchWorker->moveToThread(m_batchThread);

    // Thread start → worker.process()
    connect(m_batchThread, &QThread::started,
            m_batchWorker, &BatchWorker::process);

    // Signals → UI
    connect(m_batchWorker, &BatchWorker::log,
            ui->tbPreview, &QPlainTextEdit::appendPlainText);
    connect(m_batchWorker, &BatchWorker::progress,
            this, &MainWindow::onBatchProgress);
    connect(m_batchWorker, &BatchWorker::error,
            this, &MainWindow::onBatchError);
    connect(m_batchWorker, &BatchWorker::finished,
            this, &MainWindow::onBatchFinished);
    connect(m_batchWorker, &BatchWorker::gpuInitializationFailed,
            this, &MainWindow::revertToCpu);

    // Cleanup when worker finishes
    connect(m_batchWorker, &BatchWorker::finished,
            m_batchThread, &QThread::quit);
    connect(m_batchThread, &QThread::finished,
            m_batchWorker, &QObject::deleteLater);
    connect(m_batchThread, &QThread::finished,
            this, &MainWindow::onBatchThreadFinished);

    // --- Show Cancel button while running (reuse existing button) ---
    m_cancelPdfButton->setEnabled(true);
    m_cancelPdfButton->show();

    m_dictionaryWidget->setApplyEnabled(false);
    ui->actionEnableGpuConverter->setEnabled(false);
    m_batchThread->start();
}


void MainWindow::on_btnCopy_clicked() const {
    if (ui->tbDestination->document()->isEmpty()) {
        ui->statusBar->showMessage("Destination content empty.");
        return;
    }

    try {
        QGuiApplication::clipboard()->setText(
            ui->tbDestination->document()->toPlainText());
    } catch (...) {
        ui->statusBar->showMessage("Clipboard error.");
        return;
    }
    ui->statusBar->showMessage("Destination contents copied to clipboard");
}


void MainWindow::on_btnOpenFile_clicked() {
    const QString filters =
            tr("Text Files (*.txt);;"
                "Subtitle Files (*.srt *.vtt *.ass *.ttml2 *.xml);;"
                "Word and OpenXML Documents (*.docx *.odt);;"
                "EPUB Files (*.epub);;"
                "PDF Files (*.pdf);;"
                "All Files (*.*)");

    constexpr auto settingsKey = "fileDialog/open";

    QString directory;
    QString selected_filter;

    if (ui->actionRememberFileDialogState->isChecked()) {
        const auto [savedDirectory, savedFilter] =
                restoreFileDialogState(settingsKey, filters);

        directory = savedDirectory;
        selected_filter = savedFilter;
    }

    const QString file_name = QFileDialog::getOpenFileName(
        this,
        tr("Open File"),
        directory,
        filters,
        &selected_filter
    );

    if (file_name.isEmpty())
        return;

    // Always save, regardless of Remember setting.
    saveFileDialogState(
        settingsKey, file_name, selected_filter, filters);

    // PDF → PdfExtractWorker.
    if (isPdf(file_name)) {
        ui->statusBar->showMessage(tr("Opening PDF: %1").arg(file_name));
        startPdfExtraction(file_name);
        return;
    }

    // EPUB → libzip + libxml2.
    if (isEpub(file_name)) {
        startEpubExtractAction(file_name);
        return;
    }

    // DOCX → libzip + libxml2.
    if (OpenXmlHelper::isDocx(file_name)) {
        startDocxExtractAction(file_name);
        return;
    }

    // ODT → libzip + libxml2.
    if (OpenXmlHelper::isOdt(file_name)) {
        startOdtExtractAction(file_name);
        return;
    }

    // Plain text → encoding-aware loader.
    loadTextFile(file_name);
}

bool MainWindow::isPdf(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;

    const QByteArray head = f.read(64); // enough for all real PDFs
    const qsizetype index = head.indexOf("%PDF-");
    return index >= 0;
}

bool MainWindow::isEpub(const QString &path) {
    return EpubHelper::isEpub(path);
}

void MainWindow::on_btnReflow_clicked() const {
    auto *edit = ui->tbSource;
    QTextCursor cursor = edit->textCursor();
    const bool hasSelection = cursor.hasSelection();

    QString src;
    if (hasSelection) {
        // Only reflow the selected range
        src = cursor.selection().toPlainText();
    } else {
        // Reflow the whole document
        src = edit->toPlainText();
    }

    if (src.trimmed().isEmpty()) {
        ui->statusBar->showMessage(tr("Source text is empty. Nothing to reflow."));
        return;
    }

    // Convert to UTF-8 std::string
    const QByteArray utf8 = src.toUtf8();
    const std::string input(utf8.constData(),
                            static_cast<std::size_t>(utf8.size()));

    const bool addPdfPageHeader = ui->actionAddPageHeader->isChecked();
    const bool compact = ui->actionCompactPdfText->isChecked();

    const std::string reflowed =
            pdfium::ReflowCjkParagraphs(input, addPdfPageHeader, compact);

    // Back to QString
    const QString out = QString::fromUtf8(reflowed.c_str(),
                                          static_cast<int>(reflowed.size()));

    // ✅ Replace text via QTextCursor so undo history is preserved
    if (auto *doc = edit->document(); doc->isUndoRedoEnabled()) {
        if (hasSelection) {
            // Reflow only selection → one undo step
            cursor.beginEditBlock();
            cursor.insertText(out); // replaces the selection
            cursor.endEditBlock();
            edit->setTextCursor(cursor);
        } else {
            // No selection → reflow entire document → one undo step
            QTextCursor docCursor(doc);
            docCursor.beginEditBlock();
            docCursor.select(QTextCursor::Document); // select all existing text
            docCursor.insertText(out); // replace with reflowed text
            docCursor.endEditBlock();
        }
    } else {
        // Fallback (if you ever disable undo somewhere else)
        if (hasSelection) {
            cursor.insertText(out);
            edit->setTextCursor(cursor);
        } else {
            edit->setPlainText(out);
        }
    }

    ui->statusBar->showMessage(tr("✅ Text reflow complete."));
}

void MainWindow::on_btnNormCompat_clicked() const {
    auto *edit = ui->tbSource;
    QTextCursor cursor = edit->textCursor();
    const bool hasSelection = cursor.hasSelection();

    QString src;
    if (hasSelection) {
        // Only normalize the selected range
        src = cursor.selection().toPlainText();
    } else {
        // Normalize the whole document
        src = edit->toPlainText();
    }

    if (src.trimmed().isEmpty()) {
        ui->statusBar->showMessage(tr("Source text is empty. Nothing to normalize."));
        return;
    }

    // Convert to UTF-8 std::string
    const QByteArray utf8 = src.toUtf8();
    const std::string input(utf8.constData(),
                            static_cast<std::size_t>(utf8.size()));

    const std::string normalized = m_conversion.cpu().normalizeCompatExtended(input);

    // Back to QString
    const QString out = QString::fromUtf8(normalized.c_str(),
                                          static_cast<int>(normalized.size()));

    // ✅ Replace text via QTextCursor so undo history is preserved
    if (auto *doc = edit->document(); doc->isUndoRedoEnabled()) {
        if (hasSelection) {
            // Normalize only selection → one undo step
            cursor.beginEditBlock();
            cursor.insertText(out); // replaces the selection
            cursor.endEditBlock();
            edit->setTextCursor(cursor);
        } else {
            // No selection → normalize entire document → one undo step
            QTextCursor docCursor(doc);
            docCursor.beginEditBlock();
            docCursor.select(QTextCursor::Document); // select all existing text
            docCursor.insertText(out); // replace with normalized text
            docCursor.endEditBlock();
        }
    } else {
        // Fallback (if ever disable undo somewhere else)
        if (hasSelection) {
            cursor.insertText(out);
            edit->setTextCursor(cursor);
        } else {
            edit->setPlainText(out);
        }
    }

    ui->statusBar->showMessage(tr("✅ Text normalized complete."));
}

void MainWindow::on_btnDeTofu_clicked() const {
    auto *edit = ui->tbDestination;

    const QString src = edit->toPlainText();

    if (src.trimmed().isEmpty()) {
        ui->statusBar->showMessage(tr("Source text is empty. Nothing to fallback."));
        return;
    }

    // Convert to UTF-8 std::string
    const QByteArray utf8 = src.toUtf8();
    const std::string input(utf8.constData(),
                            static_cast<std::size_t>(utf8.size()));

    const std::string fallback = m_conversion.cpu().detofu(input);

    // Back to QString
    const QString out = QString::fromUtf8(fallback.c_str(),
                                          static_cast<int>(fallback.size()));

    // ✅ Replace text via QTextCursor so undo history is preserved
    if (auto *doc = edit->document(); doc->isUndoRedoEnabled()) {
        // No selection → deTofu entire document → one undo step
        QTextCursor docCursor(doc);
        docCursor.beginEditBlock();
        docCursor.select(QTextCursor::Document); // select all existing text
        docCursor.insertText(out); // replace with deTofu-ed text
        docCursor.endEditBlock();
    } else {
        edit->setPlainText(out);
    }

    ui->statusBar->showMessage(tr("✅ Text deTofu complete."));
}


void MainWindow::on_btnSaveAs_clicked() {
    // Determine which text box to save.
    const QString targetName = ui->cbSaveTarget->currentText();

    const QString content =
            (targetName == "Source")
                ? ui->tbSource->toPlainText()
                : ui->tbDestination->toPlainText();

    const QString filters =
            tr("Text File (*.txt);;All Files (*.*)");

    constexpr auto settingsKey = "fileDialog/save";

    const auto [directory, selectedFilter] = restoreFileDialogState(
        settingsKey, filters);

    // Preserve the existing Source.txt / Destination.txt naming.
    const QString suggested = QDir(directory).filePath(
        QString("%1.txt").arg(targetName)
    );

    QString selected_filter = selectedFilter;

    const QString filename = QFileDialog::getSaveFileName(
        this,
        tr("Save Text File"),
        suggested,
        filters,
        &selected_filter
    );

    if (filename.isEmpty())
        return;

    QSaveFile file(filename);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        ui->statusBar->showMessage(
            tr("❌ Cannot open file for writing."));
        return;
    }

    QTextStream out(&file);
    out << content;
    out.flush();

    if (out.status() != QTextStream::Ok || !file.commit()) {
        file.cancelWriting();
        ui->statusBar->showMessage(
            tr("❌ Failed to save file."));
        return;
    }

    // Persist only after successful writing.
    saveFileDialogState(
        settingsKey, filename, selected_filter, filters);

    ui->statusBar->showMessage(
        QStringLiteral("💾 File saved (%1): %2")
        .arg(targetName, filename)
    );
}

void MainWindow::refreshFromSource() const {
    if (ui->tbSource->toPlainText().isEmpty())
        return;

    const int text_code =
            m_conversion.cpu().zhoCheck(ui->tbSource->toPlainText().toStdString());
    update_tbSource_info(text_code);
}

void MainWindow::on_tbSource_textChanged() const {
    // const QLocale locale;
    ui->lblCharCount->setText(
        QStringLiteral("[ %L1 chars ]")
        // .arg(locale.toString(ui->tbSource->document()->toPlainText().length())));
        .arg(ui->tbSource->document()->toPlainText().length()));
}

void MainWindow::on_btnAdd_clicked() {
    const QString filters =
            tr("Text Files (*.txt);;"
                "Subtitle Files (*.srt *.vtt *.ass *.ttml2 *.xml);;"
                "Office Files (*.docx *.xlsx *.pptx *.odt *.ods *.odp *.epub);;"
                "PDF Files (*.pdf);;"
                "All Files (*.*)");

    constexpr auto settingsKey = "fileDialog/batch";

    QString directory;
    QString selected_filter;

    if (ui->actionRememberFileDialogState->isChecked()) {
        const auto [savedDirectory, savedFilter] =
                restoreFileDialogState(settingsKey, filters);

        directory = savedDirectory;
        selected_filter = savedFilter;
    }

    const QStringList files = QFileDialog::getOpenFileNames(
        this,
        tr("Open Files"),
        directory,
        filters,
        &selected_filter
    );

    if (files.isEmpty())
        return;

    // Always save the latest directory and selected filter.
    saveFileDialogState(
        settingsKey, files.first(), selected_filter, filters);

    displayFileList(files);
    ui->statusBar->showMessage(tr("File(s) added."));
}

void MainWindow::displayFileList(const QStringList &files) const {
    // Find insertion point: first PDF index
    int insertPdfAt = ui->listSource->count();

    // Move backwards to find last non-PDF
    for (int i = ui->listSource->count() - 1; i >= 0; --i) {
        if (QString text = ui->listSource->item(i)->text(); !text.endsWith(".pdf", Qt::CaseInsensitive)) {
            insertPdfAt = i + 1;
            break;
        }
    }

    for (const QString &file: files) {
        if (filePathExists(file))
            continue;

        if (isPdf(file)) {
            // Insert PDF at the predefined position
            ui->listSource->insertItem(insertPdfAt, file);

            // Move the insertion point down (next PDF should follow)
            insertPdfAt++;
        } else {
            // Normal file, append at top section
            ui->listSource->addItem(file);
        }
    }
}

bool MainWindow::filePathExists(const QString &file_path) const {
    // Check if the file path is already in the list box
    for (int index = 0; index < ui->listSource->count(); ++index) {
        if (const QListWidgetItem *item = ui->listSource->item(index); item && item->text() == file_path) {
            return true;
        }
    }
    return false;
}

void MainWindow::on_btnRemove_clicked() const {
    if (QList<QListWidgetItem *> selected_items = ui->listSource->selectedItems(); !selected_items.isEmpty()) {
        for (qsizetype i = selected_items.size() - 1; i >= 0; --i) {
            const QListWidgetItem *selected_item = selected_items[i];
            const int row = ui->listSource->row(selected_item);
            ui->listSource->takeItem(row);
            delete selected_item;
        }
        ui->statusBar->showMessage("File(s) removed.");
    }
}

void MainWindow::on_btnListClear_clicked() const {
    ui->listSource->clear();
    ui->statusBar->showMessage("All entries cleared.");
}

void MainWindow::on_btnPreview_clicked() {
    const auto selectedItems = ui->listSource->selectedItems();
    if (selectedItems.isEmpty())
        return;

    const quint64 requestId = ++m_previewRequestId;

    const QString filePath = selectedItems.first()->text();
    const QFileInfo fileInfo(filePath);
    const QString suffix = fileInfo.suffix().toLower();

    // Cheap extension pre-filter before ZIP validation.
    if (isOfficeExt(suffix)) {
        enum class DocumentType {
            None,
            Docx,
            Odt,
            Epub
        };

        auto type = DocumentType::None;

        if (suffix == QLatin1String("docx") &&
            OpenXmlHelper::isDocx(filePath)) {
            type = DocumentType::Docx;
        } else if (suffix == QLatin1String("odt") &&
                   OpenXmlHelper::isOdt(filePath)) {
            type = DocumentType::Odt;
        } else if (suffix == QLatin1String("epub") &&
                   EpubHelper::isEpub(filePath)) {
            type = DocumentType::Epub;
        }

        if (type != DocumentType::None) {
            auto *watcher = new QFutureWatcher<QString>(this);

            ui->tbPreview->clear();
            ui->statusBar->showMessage(
                tr("Extracting preview: %1").arg(filePath));

            connect(watcher, &QFutureWatcher<QString>::finished,
                    this, [this, watcher, filePath, type, requestId]() {
                        watcher->deleteLater();

                        // Ignore results from superseded requests.
                        if (requestId != m_previewRequestId)
                            return;

                        const QString format =
                                type == DocumentType::Docx
                                    ? QStringLiteral("DOCX")
                                    : type == DocumentType::Odt
                                          ? QStringLiteral("ODT")
                                          : QStringLiteral("EPUB");

                        try {
                            ui->tbPreview->setPlainText(watcher->result());

                            ui->statusBar->showMessage(
                                tr("%1 extraction completed: %2")
                                .arg(format, filePath));
                        } catch (const std::exception &e) {
                            QMessageBox::warning(
                                this,
                                tr("%1 Extraction Failed").arg(format),
                                QString::fromUtf8(e.what()));
                        }
                    });

            watcher->setFuture(
                QtConcurrent::run([filePath, type]() -> QString {
                    switch (type) {
                        case DocumentType::Docx:
                            return OpenXmlHelper::extractDocxAllText(filePath);

                        case DocumentType::Odt:
                            return OpenXmlHelper::extractOdtAllText(filePath);

                        case DocumentType::Epub:
                            return EpubHelper::extractEpubAllText(filePath);

                        default:
                            return {};
                    }
                }));

            return;
        }
    }

    // Reject unsupported file types.
    if (!isAllowedTextLike(suffix)) {
        ui->tbPreview->setPlainText(
            fileInfo.fileName() + tr(": ❌ Not a valid text file."));

        ui->statusBar->showMessage(
            tr("%1: Not a valid text file.").arg(filePath));
        return;
    }

    // Plain-text preview.
    QFile file(filePath);

    if (!file.open(QIODevice::ReadOnly)) {
        ui->tbPreview->setPlainText(file.errorString());

        ui->statusBar->showMessage(
            tr("Cannot preview: %1").arg(filePath));
        return;
    }

    QByteArray bytes = file.readAll();

    if (file.error() != QFileDevice::NoError) {
        ui->tbPreview->setPlainText(file.errorString());

        ui->statusBar->showMessage(
            tr("Cannot read: %1").arg(filePath));
        return;
    }

    const bool autoDetect =
            ui->actionAutoDetectCjkBatch->isChecked();

    auto encoding = QStringLiteral("UTF-8");

    if (autoDetect) {
        const auto [detected, bomSize] =
                EncodingDetector::detect(bytes);

        const QString detectedCodec =
                TextEncoding::codecNameForDetectedEncoding(detected);

        if (!detectedCodec.isEmpty())
            encoding = detectedCodec;

        if (bomSize > 0)
            bytes.remove(0, bomSize);
    }

    bool decoded = false;

    QString contents =
            TextEncoding::decodeTextBytes(bytes, encoding, &decoded);

    if (!decoded)
        contents = QString::fromUtf8(bytes);

    ui->tbPreview->setPlainText(contents);

    ui->statusBar->showMessage(
        autoDetect
            ? tr("Preview (%1): %2").arg(encoding, filePath)
            : tr("Preview: %1").arg(filePath));
}

void MainWindow::on_btnOutDir_clicked() {
    QFileDialog file_dialog(this);
    file_dialog.setFileMode(QFileDialog::Directory);

    if (const QString directory = QFileDialog::getExistingDirectory(this, ""); !directory.isEmpty()) {
        ui->lineEditDir->setText(directory);
        ui->statusBar->showMessage("Output directory set: " + directory);
    }
}

void MainWindow::on_btnPreviewClear_clicked() const {
    ui->tbPreview->clear();
    ui->statusBar->showMessage("Preview contents cleared");
}

void MainWindow::on_btnClearTbSource_clicked() {
    ui->tbSource->clear();
    ui->tbSource->contentFilename.clear();
    m_currentTextEncoding = QStringLiteral("UTF-8");
    ui->lblSourceCode->setText("");
    ui->lblFileName->setText("");
    ui->statusBar->showMessage("Source contents cleared");
}

void MainWindow::on_btnClearTbDestination_clicked() const {
    ui->tbDestination->clear();
    ui->lblDestinationCode->setText("");
    ui->statusBar->showMessage("Destination contents cleared");
}

void MainWindow::on_cbManual_activated() const {
    ui->rbManual->setChecked(true);
}

void MainWindow::showFindReplace(const bool replaceMode) {
    // Replace always edits Source; Find may search the read-only Destination.
    QPlainTextEdit *editor = !replaceMode && ui->tbDestination->hasFocus()
                                 ? ui->tbDestination
                                 : ui->tbSource;
    if (!m_findReplaceDialog) {
        m_findReplaceDialog = new FindReplaceDialog(editor, this);
    } else {
        m_findReplaceDialog->setEditor(editor);
    }

    ui->tabWidget->setCurrentWidget(ui->tabMain);
    editor->setFocus();
    m_findReplaceDialog->openFind(replaceMode);
}
