#include "adapters/scan/scanner.h"

QString detectFormat(const QString& path)
{
    QFile f(path);
    const QByteArray head = f.open(QIODevice::ReadOnly) ? f.read(128) : QByteArray();
    const QString ext = QFileInfo(path).suffix().toLower();
    if (head.startsWith("MATLAB")) return "mat";
    if (head.startsWith("\x89HDF")) return "hdf5";
    if (head.startsWith("\x93NUMPY")) return "npy";
    if (QStringList{"hea", "atr", "qrs", "ann", "dat", "csv", "tsv", "txt"}.contains(ext)) return ext;
    return {};
}

QStringList headerRefs(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QStringList refs;
    int expected = -1;
    while (!f.atEnd() && expected != 0) {
        const QString line = QString::fromUtf8(f.readLine(4096)).simplified();
        if (line.isEmpty() || line.startsWith('#')) continue;
        const QStringList p = line.split(' ');
        if (expected < 0) {
            if (p.size() < 2 || p[0].contains('/')) return {};
            expected = p[1].toInt();
            if (expected <= 0) return {};
        } else {
            refs << p[0];
            --expected;
        }
    }
    if (expected != 0) return {};
    refs.removeDuplicates();
    return refs;
}

static QByteArray sha256(const QString& path)
{
    QFile f(path);
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!f.open(QIODevice::ReadOnly) || !h.addData(&f)) return {};
    return h.result();
}

ScanResult scanDirectory(const QString& root)
{
    ScanResult res;
    QStringList paths;
    QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) paths << it.next();
    paths.sort();
    res.files = paths.size();

    QSet<QString> used;
    auto stem = [](const QString& p) {
        const QFileInfo i(p);
        return i.path() + '/' + i.completeBaseName();
    };
    QHash<QString, QStringList> byStem;
    for (const auto& p : paths) byStem[stem(p)] << p;

    for (const auto& p : paths) {
        if (!p.endsWith(".hea", Qt::CaseInsensitive)) continue;
        ScanGroup g{QFileInfo(p).completeBaseName(), "Только заголовок", "Неполная", {p}, false};
        used << p;
        const QStringList refs = headerRefs(p);
        bool complete = !refs.isEmpty();
        for (const auto& r : refs) {
            const QString data = QDir::cleanPath(QFileInfo(p).path() + '/' + r);
            if (QFile::exists(data)) { g.files << data; used << data; }
            else complete = false;
        }
        bool ann = false;
        for (const auto& s : byStem[stem(p)]) {
            const QString fm = detectFormat(s);
            if (fm == "atr" || fm == "qrs" || fm == "ann") { g.files << s; used << s; ann = true; }
        }
        if (complete) {
            g.type = ann ? "Сигнал + аннотации" : "Сигнал + метаданные";
            g.state = "Найдено";
        }
        res.groups << g;
    }

    for (const auto& p : paths) {
        if (used.contains(p)) continue;
        const QString fm = detectFormat(p);
        ScanGroup g{QFileInfo(p).completeBaseName(), "Неизвестный формат", "Неизвестно", {p}, false};
        if (fm == "atr" || fm == "qrs" || fm == "ann") {
            g.type = "Аннотации отдельно";
            g.state = "Без сигнала";
        } else if (!fm.isEmpty()) {
            g.type = "Сигнал отдельно";
            g.state = "Без аннотаций";
        }
        if (!fm.isEmpty() && byStem[stem(p)].size() > 1) g.state = "Конфликт";
        res.groups << g;
    }

    QHash<QByteArray, int> seen;
    QList<QList<QByteArray>> hashes;
    for (const auto& g : res.groups) {
        QList<QByteArray> hs;
        for (const auto& f : g.files) {
            hs << sha256(f);
            if (!hs.last().isEmpty()) ++seen[hs.last()];
        }
        hashes << hs;
    }
    for (qsizetype i = 0; i < res.groups.size(); ++i)
        for (const auto& h : hashes[i])
            if (seen.value(h) > 1) res.groups[i].duplicate = true;
    return res;
}
