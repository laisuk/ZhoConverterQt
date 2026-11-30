#include "EpubHelper.h"

#include <QByteArray>
#include <QFileInfo>
#include <QFile>
#include <functional>
#include <QHash>
#include <QRegularExpression>

#include <zip.h>
#include <libxml/parser.h>
#include <libxml/HTMLparser.h>
#ifdef LIBXML_READER_ENABLED
#include <libxml/xmlreader.h>
#endif

#include <memory>
#include <stdexcept>
#include <limits>

namespace {
    struct ZipCloser {
        void operator()(zip_t *z) const { if (z) zip_discard(z); }
    };

    struct XmlCloser {
        void operator()(xmlDoc *d) const { if (d) xmlFreeDoc(d); }
    };

    using ZipPtr = std::unique_ptr<zip_t, ZipCloser>;
    using DocPtr = std::unique_ptr<xmlDoc, XmlCloser>;

    ZipPtr openArchive(const QString &path) {
        const QByteArray encoded = QFile::encodeName(path);
        int error = 0;
        ZipPtr archive(zip_open(encoded.constData(), ZIP_RDONLY, &error));
        if (!archive) throw std::runtime_error("Cannot open EPUB archive");
        return archive;
    }

    bool hasEntry(zip_t *archive, const QByteArray &name) {
        return zip_name_locate(archive, name.constData(), 0) >= 0;
    }

    QByteArray readEntry(zip_t *archive, const QByteArray &name) {
        const zip_int64_t index = zip_name_locate(archive, name.constData(), 0);
        if (index < 0) throw std::runtime_error("EPUB entry not found");
        zip_stat_t stat;
        zip_stat_init(&stat);
        if (zip_stat_index(archive, static_cast<zip_uint64_t>(index), 0, &stat) != 0)
            throw std::runtime_error("Cannot stat EPUB entry");
        if (!(stat.valid & ZIP_STAT_SIZE) || stat.size > static_cast<zip_uint64_t>(std::numeric_limits<
                qsizetype>::max()))
            throw std::runtime_error("EPUB entry is too large");
        const std::unique_ptr<zip_file_t, decltype(&zip_fclose)> file(
            zip_fopen_index(archive, static_cast<zip_uint64_t>(index), 0), &zip_fclose);
        if (!file) throw std::runtime_error("Cannot read EPUB entry");
        QByteArray data;
        constexpr zip_uint64_t chunk = 64 * 1024;
        char buffer[chunk];
        while (true) {
            const zip_int64_t n = zip_fread(file.get(), buffer, chunk);
            if (n < 0) throw std::runtime_error("Cannot decompress EPUB entry");
            if (n == 0) break;
            data.append(buffer, static_cast<qsizetype>(n));
        }
        return data;
    }

    QString localName(const xmlNode *node) {
        return QString::fromUtf8(reinterpret_cast<const char *>(node->name)).toLower();
    }

    QString attribute(const xmlNode *node, const char *key) {
        xmlChar *value = xmlGetProp(
            node, reinterpret_cast<const xmlChar *>(key));

        const QString result = value
                                   ? QString::fromUtf8(reinterpret_cast<const char *>(value))
                                   : QString{};

        if (value)
            xmlFree(value);

        return result;
    }

    void visit(xmlNode *node, const std::function<void(xmlNode *)> &fn) {
        for (; node; node = node->next) {
            if (node->type == XML_ELEMENT_NODE) fn(node);
            visit(node->children, fn);
        }
    }

    DocPtr parseXml(const QByteArray &data) {
        if (data.size() > std::numeric_limits<int>::max()) throw std::runtime_error("XML entry too large");
        return DocPtr(xmlReadMemory(data.constData(), static_cast<int>(data.size()), nullptr, nullptr,
                                    XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING));
    }

    QString opfPath(zip_t *archive) {
        if (!hasEntry(archive, "META-INF/container.xml")) return {};
        const auto doc = parseXml(readEntry(archive, "META-INF/container.xml"));
        if (!doc) throw std::runtime_error("Invalid EPUB container.xml");
        QString result;
        visit(xmlDocGetRootElement(doc.get()), [&](const xmlNode *node) {
            if (!result.isEmpty() || localName(node) != "rootfile") return;
            result = attribute(node, "full-path").trimmed();
            if (result.isEmpty()) result = attribute(node, "fullpath").trimmed();
        });
        return result;
    }

    QString combinePath(const QString &directory, QString href) {
        href.replace('\\', '/');
        QStringList parts;
        for (const QString &part: (directory + href).split('/', Qt::SkipEmptyParts)) {
            if (part == ".") continue;
            if (part == "..") { if (!parts.isEmpty()) parts.removeLast(); } else parts.append(part);
        }
        return parts.join('/');
    }

    bool looksHtml(const QString &media, const QString &href) {
        const QString mt = media.trimmed().toLower();
        const QString h = href.toLower();
        return mt.contains("html") || h.endsWith(".xhtml") || h.endsWith(".html") || h.endsWith(".htm");
    }

    // Chapter-local boundaries prevent a new chapter from modifying earlier output.
    void paragraphBreak(QString &out, const qsizetype start) {
        while (out.size() > start && (out.endsWith(' ') || out.endsWith('\t'))) out.chop(1);
        if (out.size() == start) return;
        if (out.size() - start >= 2 && out.endsWith("\n\n")) return;
        if (!out.endsWith('\n')) out += '\n';
        out += '\n';
    }

    bool tag(const xmlChar *name, const char *value) {
        return name && xmlStrcasecmp(name, reinterpret_cast<const xmlChar *>(value)) == 0;
    }

    bool excluded(const xmlChar *name) {
        return tag(name, "script") || tag(name, "style") || tag(name, "head") ||
               tag(name, "svg") || tag(name, "math") || tag(name, "noscript");
    }

    bool block(const xmlChar *name) {
        return tag(name, "p") || tag(name, "div") || tag(name, "section") ||
               tag(name, "article") || tag(name, "blockquote") || tag(name, "li") ||
               tag(name, "h1") || tag(name, "h2") || tag(name, "h3") ||
               tag(name, "h4") || tag(name, "h5") || tag(name, "h6") || tag(name, "hr");
    }

    void appendText(QString &out, const xmlChar *value, const qsizetype start) {
        if (!value) return;
        for (const QString text = QString::fromUtf8(reinterpret_cast<const char *>(value)); const QChar ch: text) {
            if (ch.isSpace()) {
                if (out.size() > start && !out.back().isSpace()) out += ' ';
            } else out += ch;
        }
    }

    // The ZIP handle is owned by the caller, not by libxml2.
    struct ZipInput {
        zip_file_t *file;
        bool failed = false;
    };

    int readZip(void *context, char *buffer, const int len) {
        auto &[file, failed] = *static_cast<ZipInput *>(context);
        if (len <= 0) return 0;
        const auto n = zip_fread(file, buffer, static_cast<zip_uint64_t>(len));
        if (n < 0) {
            failed = true;
            return -1;
        }
        return static_cast<int>(n);
    }

    using FilePtr = std::unique_ptr<zip_file_t, decltype(&zip_fclose)>;

    FilePtr openEntry(zip_t *archive, const zip_uint64_t index) {
        FilePtr file(zip_fopen_index(archive, index, 0), &zip_fclose);
        if (!file) throw std::runtime_error("Cannot read EPUB entry");
        return file;
    }

#ifdef LIBXML_READER_ENABLED
    // Strict XHTML fast path; unsupported entities or malformed XML trigger HTML recovery.
    bool streamChapter(zip_t *archive, const zip_uint64_t index, QString &out, const qsizetype start) {
        const auto file = openEntry(archive, index);
        ZipInput input{.file = file.get()};
        using ReaderPtr = std::unique_ptr<xmlTextReader, decltype(&xmlFreeTextReader)>;
        const ReaderPtr reader(xmlReaderForIO(readZip, nullptr, &input, nullptr, nullptr,
                                              XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING),
                               &xmlFreeTextReader);
        if (!reader) {
            if (input.failed) throw std::runtime_error("Cannot decompress EPUB entry");
            return false;
        }
        int skipDepth = -1;
        bool rootSeen = false;
        int status;
        while ((status = xmlTextReaderRead(reader.get())) == 1) {
            const int type = xmlTextReaderNodeType(reader.get());
            const int depth = xmlTextReaderDepth(reader.get());
            const auto *name = xmlTextReaderConstLocalName(reader.get());
            if (type == XML_READER_TYPE_DOCUMENT_TYPE || type == XML_READER_TYPE_ENTITY_REFERENCE)
                return false;
            if (skipDepth >= 0) {
                if (type == XML_READER_TYPE_END_ELEMENT && depth == skipDepth) skipDepth = -1;
                continue;
            }
            if (type == XML_READER_TYPE_ELEMENT) {
                if (!rootSeen) {
                    rootSeen = true;
                    if (!tag(name, "html")) return false;
                }
                const bool empty = xmlTextReaderIsEmptyElement(reader.get()) == 1;
                if (excluded(name)) {
                    if (!empty) skipDepth = depth;
                    continue;
                }
                if (block(name)) paragraphBreak(out, start);
                if (tag(name, "br")) out += '\n';
            } else if (type == XML_READER_TYPE_END_ELEMENT) {
                if (block(name)) paragraphBreak(out, start);
            } else if (type == XML_READER_TYPE_TEXT || type == XML_READER_TYPE_CDATA ||
                       type == XML_READER_TYPE_WHITESPACE || type == XML_READER_TYPE_SIGNIFICANT_WHITESPACE) {
                appendText(out, xmlTextReaderConstValue(reader.get()), start);
            }
        }
        if (input.failed) throw std::runtime_error("Cannot decompress EPUB entry");
        return status == 0 && rootSeen;
    }
#endif

    void walkHtml(const xmlNode *node, QString &out, const qsizetype start) {
        for (; node; node = node->next) {
            if (node->type == XML_TEXT_NODE || node->type == XML_CDATA_SECTION_NODE) {
                appendText(out, node->content, start);
                continue;
            }
            if (node->type != XML_ELEMENT_NODE || excluded(node->name)) continue;
            const bool isBlock = block(node->name);
            if (isBlock) paragraphBreak(out, start);
            if (tag(node->name, "br")) out += '\n';
            walkHtml(node->children, out, start);
            if (isBlock) paragraphBreak(out, start);
        }
    }

    void extractHtml(zip_t *archive, const zip_uint64_t index, QString &out) {
        const qsizetype start = out.size();
        bool success = false;
#ifdef LIBXML_READER_ENABLED
        success = streamChapter(archive, index, out, start);
#endif
        if (!success) {
            out.truncate(start);
            const auto file = openEntry(archive, index);
            ZipInput input{.file = file.get()};
            const DocPtr doc(htmlReadIO(readZip, nullptr, &input, nullptr, "UTF-8",
                                        HTML_PARSE_RECOVER | HTML_PARSE_NONET | HTML_PARSE_NOERROR |
                                        HTML_PARSE_NOWARNING));
            if (input.failed) throw std::runtime_error("Cannot decompress EPUB entry");
            if (!doc) throw std::runtime_error("Cannot parse EPUB chapter");
            walkHtml(xmlDocGetRootElement(doc.get()), out, start);
        }
        // Preserve the legacy post-chapter soft-hyphen removal order.
        QChar *data = out.data();
        qsizetype write = start;
        for (qsizetype read = start; read < out.size(); ++read) {
            if (const QChar ch = data[read]; ch.unicode() != 0x00ad) data[write++] = ch.unicode() == 0x00a0
                                                                         ? QChar(' ')
                                                                         : ch;
        }
        out.resize(write);
    }

    void normalizeOutput(QString &out, const bool normalizeNewlines) {
        QChar *data = out.data();
        const qsizetype size = out.size();
        qsizetype write = 0;
        int newlines = 0;
        for (qsizetype read = 0; read < size; ++read) {
            QChar ch = data[read];
            if (normalizeNewlines && ch == '\r') {
                if (read + 1 < size && data[read + 1] == '\n') ++read;
                ch = '\n';
            }
            if (ch == '\n') {
                if (newlines == 2) continue;
                ++newlines;
            } else newlines = 0;
            data[write++] = ch;
        }
        out.resize(write);
    }

    struct ManifestItem {
        QString href;
        QString media;
        bool nav = false;
    };
}

bool EpubHelper::isEpub(const QString &path) {
    if (const QFileInfo info(path); !info.isFile() || info.suffix().compare("epub", Qt::CaseInsensitive) != 0)
        return
                false;
    try {
        const auto archive = openArchive(path);
        return hasEntry(archive.get(), "META-INF/container.xml");
    } catch (...) { return false; }
}

QString EpubHelper::extractEpubAllText(const QString &epubPath, const bool includePartHeadings,
                                       const bool normalizeNewlines, const bool skipNavDocuments) {
    const auto archive = openArchive(epubPath);
    const QString opf = opfPath(archive.get());
    if (opf.isEmpty()) throw std::runtime_error("container.xml has no OPF rootfile");
    if (!hasEntry(archive.get(), opf.toUtf8())) throw std::runtime_error("OPF not found");
    auto doc = parseXml(readEntry(archive.get(), opf.toUtf8()));
    if (!doc) throw std::runtime_error("Invalid EPUB OPF");
    QHash<QString, ManifestItem> manifest;
    QStringList spine;
    static const QRegularExpression whitespaceRe(QStringLiteral("\\s+"));

    visit(xmlDocGetRootElement(doc.get()), [&](const xmlNode *node) {
        if (const QString name = localName(node); name == "item") {
            const QString id = attribute(node, "id"), href = attribute(node, "href");
            if (id.isEmpty() || href.isEmpty()) return;

            const QStringList props = attribute(node, "properties")
                    .split(whitespaceRe, Qt::SkipEmptyParts);

            bool nav = false;
            for (const QString &p: props)
                if (p.compare("nav", Qt::CaseInsensitive) == 0)
                    nav = true;

            manifest.insert(id, {.href = href, .media = attribute(node, "media-type"), .nav = nav});
        } else if (name == "itemref") {
            if (const QString ref = attribute(node, "idref"); !ref.isEmpty()) spine.append(ref);
        }
    });
    doc.reset();
    const QString directory = opf.contains('/') ? opf.left(opf.lastIndexOf('/') + 1) : QString{};
    QString result;
    for (const QString &ref: spine) {
        const auto it = manifest.constFind(ref);
        if (it == manifest.cend() || !looksHtml(it->media, it->href) || (skipNavDocuments && it->nav)) continue;
        const QString name = combinePath(directory, it->href);
        const QByteArray encoded = name.toUtf8();
        const auto index = zip_name_locate(archive.get(), encoded.constData(), 0);
        if (index < 0) continue;
        if (includePartHeadings) {
            if (!result.isEmpty() && !result.endsWith('\n')) result += '\n';
            result += "=== " + name + " ===\n";
        }
        extractHtml(archive.get(), static_cast<zip_uint64_t>(index), result);
        if (!result.endsWith('\n')) result += '\n';
        result += '\n';
    }
    normalizeOutput(result, normalizeNewlines);
    return result;
}
