// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "appimagefile.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QXmlStreamReader>

#include <elf.h>
#include <sys/resource.h>

using namespace Qt::StringLiterals;

namespace {

constexpr qint64 kMaxText = 256 * 1024;             // .desktop
constexpr qint64 kMaxIcon = 4 * 1024 * 1024;
constexpr qint64 kMaxMetainfo = 512 * 1024;

QString tr_(const char *s) { return QCoreApplication::translate("AppImageFile", s); }

// Extrai só os caminhos pedidos. O conteúdo é de terceiros: limite de tempo e de tamanho por
// arquivo, sem atributos estendidos e sem executar nada.
bool extract(const QString &file, qint64 offset, const QString &target, const QStringList &paths)
{
    QProcess p;
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    p.setChildProcessModifier([] {
        struct rlimit limit = {32 * 1024 * 1024, 32 * 1024 * 1024};
        ::setrlimit(RLIMIT_FSIZE, &limit);
    });
    p.start(u"unsquashfs"_s, QStringList{u"-no-progress"_s, u"-no-xattrs"_s, u"-processors"_s, u"1"_s, u"-f"_s,
                                         u"-o"_s, QString::number(offset), u"-d"_s, target, file} + paths);
    if (!p.waitForStarted(5000))
        return false;
    if (!p.waitForFinished(30000)) {
        p.kill();
        p.waitForFinished(2000);
        return false;
    }
    return p.exitStatus() == QProcess::NormalExit;
}

// Lê um arquivo extraído sem nunca sair da pasta temporária: links são resolvidos à mão e, se o
// destino ainda não foi extraído, ele é buscado dentro do AppImage.
QByteArray readInside(const QString &root, QString relative, const QString &file, qint64 offset, qint64 limit)
{
    for (int hop = 0; hop < 8; ++hop) {
        relative = QDir::cleanPath(relative);
        if (relative.startsWith(".."_L1) || relative.startsWith(u'/') || relative.isEmpty())
            return {};
        // Nenhuma pasta do caminho pode ser um link (um link de pasta poderia apontar para fora)
        QString dir = root;
        const QStringList parts = relative.split(u'/');
        for (qsizetype i = 0; i + 1 < parts.size(); ++i) {
            dir += u'/' + parts.at(i);
            if (QFileInfo(dir).isSymLink())
                return {};
        }
        const QString path = root + u'/' + relative;
        QFileInfo info(path);
        if (!info.isSymLink() && !info.exists()) {
            extract(file, offset, root, {relative});
            info = QFileInfo(path);
        }
        if (info.isSymLink()) {
            const QString target = info.readSymLink();       // como está gravado, sem seguir
            if (target.isEmpty() || target.startsWith(u'/'))
                return {};
            relative = (parts.size() > 1 ? relative.section(u'/', 0, -2) + u'/' : QString()) + target;
            continue;
        }
        if (!info.isFile() || info.size() > limit)
            return {};
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            return {};
        return f.readAll();
    }
    return {};
}

// Só a seção [Desktop Entry]
QHash<QString, QString> parseDesktop(const QByteArray &data)
{
    QHash<QString, QString> values;
    bool inside = false;
    const QList<QByteArray> lines = data.split('\n');
    for (const QByteArray &raw : lines) {
        const QByteArray line = raw.trimmed();
        if (line.startsWith('[')) {
            inside = line == "[Desktop Entry]";
            continue;
        }
        const qsizetype eq = line.indexOf('=');
        if (inside && eq > 0 && !line.startsWith('#'))
            values.insert(QString::fromUtf8(line.left(eq).trimmed()), QString::fromUtf8(line.mid(eq + 1).trimmed()));
    }
    return values;
}

QString localized(const QHash<QString, QString> &v, const QString &key)
{
    const QString locale = QLocale().name();
    for (const QString &l : {locale, locale.section(u'_', 0, 0)})
        if (const QString t = v.value(key + u'[' + l + u']'); !t.isEmpty())
            return t;
    return v.value(key);
}

QString iconKind(const QByteArray &data)
{
    if (data.startsWith("\x89PNG\r\n"))
        return u"png"_s;
    const QByteArray head = data.left(2048).toLower();
    return head.contains("<svg") ? u"svg"_s : QString();
}

bool hasFuse2()
{
    for (const char *dir : {"/usr/lib/x86_64-linux-gnu", "/lib/x86_64-linux-gnu", "/usr/lib/aarch64-linux-gnu", "/usr/lib64", "/usr/lib"})
        if (QFileInfo::exists(QString::fromLatin1(dir) + "/libfuse.so.2"_L1))
            return true;
    return false;
}

quint16 hostMachine()
{
#if defined(__x86_64__)
    return EM_X86_64;
#elif defined(__aarch64__)
    return EM_AARCH64;
#elif defined(__i386__)
    return EM_386;
#elif defined(__arm__)
    return EM_ARM;
#else
    return EM_NONE;
#endif
}

}   // namespace

int AppImageFile::detectType(const QString &path)
{
    QFile f(path);
    if (!QFileInfo(path).isFile() || !f.open(QIODevice::ReadOnly))
        return 0;
    const QByteArray head = f.read(11);
    if (head.size() < 11 || !head.startsWith("\x7f" "ELF"))
        return 0;
    if (head.at(8) == 'A' && head.at(9) == 'I' && (head.at(10) == 1 || head.at(10) == 2))
        return head.at(10);
    return 0;
}

qint64 AppImageFile::payloadOffset(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    const QByteArray head = f.read(sizeof(Elf64_Ehdr));
    qint64 end = -1;
    if (head.size() == qsizetype(sizeof(Elf64_Ehdr)) && head.at(EI_CLASS) == ELFCLASS64 && head.at(EI_DATA) == ELFDATA2LSB) {
        const auto *h = reinterpret_cast<const Elf64_Ehdr *>(head.constData());
        if (h->e_shoff < quint64(f.size()))
            end = qint64(h->e_shoff) + qint64(h->e_shentsize) * h->e_shnum;
    } else if (head.size() >= qsizetype(sizeof(Elf32_Ehdr)) && head.at(EI_CLASS) == ELFCLASS32 && head.at(EI_DATA) == ELFDATA2LSB) {
        const auto *h = reinterpret_cast<const Elf32_Ehdr *>(head.constData());
        end = qint64(h->e_shoff) + qint64(h->e_shentsize) * h->e_shnum;
    }
    if (end <= 0 || end >= f.size())
        return -1;
    // Alguns geradores alinham o SquashFS depois do ELF: procura a assinatura por perto
    f.seek(end);
    const QByteArray near = f.read(256 * 1024);
    const qsizetype magic = near.indexOf("hsqs");
    return magic >= 0 ? end + magic : -1;
}

QString AppImageFile::versionFromFileName(const QString &fileName)
{
    static const QRegularExpression re(u"(?:^|[-_ ])v?(\\d+(?:\\.\\d+)+(?:[-~+.]?(?:alpha|beta|rc)[.-]?\\d*)?)"_s, QRegularExpression::CaseInsensitiveOption);
    return re.match(fileName).captured(1);
}

QString AppImageFile::nameFromFileName(const QString &fileName)
{
    QString name = fileName;
    static const QRegularExpression suffix(u"\\.appimage$"_s, QRegularExpression::CaseInsensitiveOption);
    name.remove(suffix);
    static const QRegularExpression arch(u"[-_. ](x86[-_]64|amd64|aarch64|arm64|armhf|i[36]86|linux(?:64|32)?).*$"_s, QRegularExpression::CaseInsensitiveOption);
    name.remove(arch);
    static const QRegularExpression version(u"[-_ ]v?\\d+(\\.\\d+)+.*$"_s, QRegularExpression::CaseInsensitiveOption);
    name.remove(version);
    return name.replace(u'_', u' ').trimmed();
}

AppImageFile::Info AppImageFile::read(const QString &path)
{
    Info info;
    const QString fileName = QFileInfo(path).fileName();
    info.type = detectType(path);
    if (info.type == 0) {
        info.error = tr_("O arquivo não é um AppImage válido.");
        return info;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        info.error = tr_("Não foi possível ler o arquivo.");
        return info;
    }
    info.size = f.size();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&f)) {
        info.error = tr_("Não foi possível ler o arquivo.");
        return info;
    }
    info.sha256 = hash.result().toHex();
    f.seek(18);
    const QByteArray machine = f.read(2);
    info.compatible = machine.size() == 2 && (uchar(machine[0]) | uchar(machine[1]) << 8) == hostMachine();
    info.valid = true;
    info.name = nameFromFileName(fileName);

    if (info.type == 2) {
        const qint64 offset = payloadOffset(path);
        if (offset > 0) {
            f.seek(0);
            // Os executáveis iniciais mais antigos carregam a libfuse2 do sistema
            info.needsFuse2 = f.read(qMin<qint64>(offset, 4 * 1024 * 1024)).contains("libfuse.so.2") && !hasFuse2();
            QTemporaryDir tmp;
            const QString root = tmp.path() + u"/x"_s;
            if (tmp.isValid() && extract(path, offset, root, {u"*.desktop"_s, u".DirIcon"_s,
                                                              u"usr/share/metainfo/*.xml"_s, u"usr/share/appdata/*.xml"_s})) {
                const QStringList desktops = QDir(root).entryList({u"*.desktop"_s}, QDir::Files | QDir::System | QDir::Hidden);
                QHash<QString, QString> v;
                if (!desktops.isEmpty()) {
                    v = parseDesktop(readInside(root, desktops.first(), path, offset, kMaxText));
                    info.desktopId = desktops.first();
                }
                if (const QString name = localized(v, u"Name"_s); !name.isEmpty())
                    info.name = name.left(80);
                info.comment = localized(v, u"Comment"_s).left(200);
                info.categories = v.value(u"Categories"_s);
                info.wmClass = v.value(u"StartupWMClass"_s);
                info.version = v.value(u"X-AppImage-Version"_s).left(40);
                if (!info.version.isEmpty())
                    info.versionSource = u"desktop"_s;

                // AppStream: o do mesmo identificador do .desktop; senão o único que houver
                QStringList metainfo;
                for (const QString &dir : {u"usr/share/metainfo"_s, u"usr/share/appdata"_s})
                    for (const QString &name : QDir(root + u'/' + dir).entryList({u"*.xml"_s}, QDir::Files | QDir::System))
                        metainfo << dir + u'/' + name;
                const QString base = info.desktopId.chopped(info.desktopId.endsWith(".desktop"_L1) ? 8 : 0);
                QString chosen = metainfo.size() == 1 ? metainfo.first() : QString();
                for (const QString &m : std::as_const(metainfo))
                    if (!base.isEmpty() && QFileInfo(m).fileName().startsWith(base + u'.'))
                        chosen = m;
                if (!chosen.isEmpty()) {
                    // O nome que aparece no menu é o do .desktop
                    const QString desktopName = info.name;
                    parseMetainfo(readInside(root, chosen, path, offset, kMaxMetainfo), info);
                    if (!localized(v, u"Name"_s).isEmpty())
                        info.name = desktopName;
                }

                // Ícone: o indicado no .desktop, na raiz; senão .DirIcon
                QStringList candidates;
                if (QString icon = v.value(u"Icon"_s); !icon.isEmpty() && !icon.contains(u'/')) {
                    static const QRegularExpression ext(u"\\.(png|svg|xpm)$"_s);
                    icon.remove(ext);
                    candidates << icon + u".svg"_s << icon + u".png"_s;
                }
                candidates << u".DirIcon"_s;
                for (const QString &c : std::as_const(candidates)) {
                    const QByteArray data = readInside(root, c, path, offset, kMaxIcon);
                    if (const QString kind = iconKind(data); !kind.isEmpty()) {
                        info.icon = data;
                        info.iconSuffix = kind;
                        break;
                    }
                }
            }
        }
    }
    if (info.version.isEmpty()) {
        info.version = versionFromFileName(fileName);
        if (!info.version.isEmpty())
            info.versionSource = u"filename"_s;
    }
    if (info.name.isEmpty())
        info.name = u"AppImage"_s;
    return info;
}

namespace {

// Texto simples para o formato rico da ficha: tudo o que vem do arquivo é escapado
QString escaped(const QString &t) { return t.simplified().toHtmlEscaped(); }

// Prefere o idioma do sistema; sem tradução, o texto sem xml:lang
bool better(const QString &lang, int &rank)
{
    const QString locale = QLocale().name();
    const int r = lang.isEmpty() ? 1 : lang == locale ? 3 : lang == locale.section(u'_', 0, 0) ? 2 : 0;
    if (r <= rank)
        return false;
    rank = r;
    return true;
}

}   // namespace

void AppImageFile::parseMetainfo(const QByteArray &xml, Info &info)
{
    QXmlStreamReader r(xml);
    if (!r.readNextStartElement() || (r.name() != "component"_L1 && r.name() != "application"_L1))
        return;
    int nameRank = 0, summaryRank = 0, developerRank = 0;
    QString description;
    while (r.readNextStartElement()) {
        const QString lang = r.attributes().value("xml:lang"_L1).toString();
        const auto tag = r.name();
        if (tag == "id"_L1) {
            info.appstreamId = r.readElementText().trimmed().left(200);
        } else if (tag == "name"_L1) {
            const QString t = r.readElementText().simplified();
            if (!t.isEmpty() && better(lang, nameRank))
                info.name = t.left(80);
        } else if (tag == "summary"_L1) {
            const QString t = r.readElementText().simplified();
            if (!t.isEmpty() && better(lang, summaryRank))
                info.summary = t.left(300);
        } else if (tag == "project_license"_L1) {
            info.license = r.readElementText().simplified().left(200);
        } else if (tag == "developer_name"_L1) {
            const QString t = r.readElementText().simplified();
            if (!t.isEmpty() && better(lang, developerRank))
                info.developer = t.left(120);
        } else if (tag == "developer"_L1) {
            while (r.readNextStartElement()) {
                const QString l = r.attributes().value("xml:lang"_L1).toString();
                if (r.name() == "name"_L1) {
                    const QString t = r.readElementText().simplified();
                    if (!t.isEmpty() && better(l, developerRank))
                        info.developer = t.left(120);
                } else {
                    r.skipCurrentElement();
                }
            }
        } else if (tag == "url"_L1) {
            const bool homepage = r.attributes().value("type"_L1) == "homepage"_L1;
            const QString t = r.readElementText().trimmed();
            // Só endereços da web: nada de file:, javascript: etc.
            if (homepage && (t.startsWith("https://"_L1) || t.startsWith("http://"_L1)))
                info.homepage = t.left(500);
        } else if (tag == "description"_L1) {
            // Parágrafos e listas. Os trechos traduzidos no próprio arquivo (xml:lang) são
            // ignorados: fica o texto original, inteiro e na ordem certa.
            QString text;
            while (r.readNextStartElement()) {
                const bool original = r.attributes().value("xml:lang"_L1).isEmpty();
                if (r.name() == "p"_L1) {
                    const QString t = r.readElementText(QXmlStreamReader::IncludeChildElements);
                    if (original && !t.trimmed().isEmpty())
                        text += "<p>"_L1 + escaped(t) + "</p>"_L1;
                } else if (r.name() == "ul"_L1 || r.name() == "ol"_L1) {
                    QString items;
                    while (r.readNextStartElement()) {
                        const bool itemOriginal = r.attributes().value("xml:lang"_L1).isEmpty();
                        const bool isItem = r.name() == "li"_L1;
                        const QString t = r.readElementText(QXmlStreamReader::IncludeChildElements);
                        if (isItem && itemOriginal && !t.trimmed().isEmpty())
                            items += "<li>"_L1 + escaped(t) + "</li>"_L1;
                    }
                    if (!items.isEmpty())
                        text += "<ul>"_L1 + items + "</ul>"_L1;
                } else {
                    r.skipCurrentElement();
                }
            }
            if (lang.isEmpty() && !text.isEmpty())
                description = text;
        } else if (tag == "screenshots"_L1) {
            while (r.readNextStartElement()) {
                if (r.name() != "screenshot"_L1) {
                    r.skipCurrentElement();
                    continue;
                }
                QString source, any;
                while (r.readNextStartElement()) {
                    if (r.name() == "image"_L1) {
                        const bool isSource = r.attributes().value("type"_L1) != "thumbnail"_L1;
                        const QString t = r.readElementText().trimmed();
                        if (t.startsWith("https://"_L1) || t.startsWith("http://"_L1)) {
                            if (isSource && source.isEmpty())
                                source = t;
                            if (any.isEmpty())
                                any = t;
                        }
                    } else {
                        r.skipCurrentElement();
                    }
                }
                const QString url = source.isEmpty() ? any : source;
                if (!url.isEmpty() && info.screenshots.size() < 8)
                    info.screenshots << url.left(500);
            }
        } else {
            r.skipCurrentElement();
        }
    }
    info.description = description.left(20000);
}
