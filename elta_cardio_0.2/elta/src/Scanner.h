#pragma once
#include <QtCore>
#include <QPromise>

struct Group {
    QString key, type, state;   // state: Найдено, Неполная, Без сигнала, Без аннотаций, Конфликт, Неизвестно
    QStringList files;
    bool duplicate = false;
};
struct ScanResult { QList<Group> groups; int files = 0; };

inline QByteArray sha256(const QString& path) {
    QFile f(path);
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!f.open(QIODevice::ReadOnly) || !h.addData(&f)) return {};
    return h.result();
}
inline QString format(const QString& path) {
    QFile f(path);
    const QByteArray head = f.open(QIODevice::ReadOnly) ? f.read(128) : QByteArray();
    const QString ext = QFileInfo(path).suffix().toLower();
    if (head.startsWith("MATLAB")) return "mat";
    if (head.startsWith("\x89HDF")) return "hdf5";
    if (head.startsWith("\x93NUMPY")) return "npy";
    if (QStringList{"hea", "atr", "qrs", "dat", "csv", "tsv"}.contains(ext)) return ext;
    return {};
}
// Имена файлов сигнала из заголовка WFDB; пусто, если заголовок не распознан.
inline QStringList headerRefs(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QStringList refs;
    int expected = -1;
    while (!f.atEnd() && expected != 0) {
        const QString line = QString::fromUtf8(f.readLine(4096)).simplified();
        if (line.isEmpty() || line.startsWith('#')) continue;
        const QStringList p = line.split(' ');
        if (expected < 0) {
            if (p.size() < 2 || p[0].contains('/')) return {};  // multi-segment: позже
            expected = p[1].toInt();
            if (expected <= 0) return {};
        } else { refs << p[0]; --expected; }
    }
    if (expected != 0) return {};
    refs.removeDuplicates();
    return refs;
}
inline void scan(QPromise<ScanResult>& promise, const QString& root) {
    QStringList paths;
    QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext() && !promise.isCanceled()) paths << it.next();
    paths.sort();
    ScanResult res;
    res.files = paths.size();
    QSet<QString> used;
    auto stem = [](const QString& p) { QFileInfo i(p); return i.path() + '/' + i.completeBaseName(); };
    QHash<QString, QStringList> byStem;
    for (const auto& p : paths) byStem[stem(p)] << p;

    for (const auto& p : paths) {  // сначала записи WFDB по ссылкам из .hea
        if (promise.isCanceled()) return;
        if (!p.endsWith(".hea", Qt::CaseInsensitive)) continue;
        Group g{QFileInfo(p).completeBaseName(), "Только заголовок", "Неполная", {p}};
        used << p;
        const QStringList refs = headerRefs(p);
        bool complete = !refs.isEmpty();
        for (const auto& r : refs) {
            const QString data = QDir::cleanPath(QFileInfo(p).path() + '/' + r);
            if (QFile::exists(data)) { g.files << data; used << data; } else complete = false;
        }
        bool ann = false;
        for (const auto& s : byStem[stem(p)])
            if (const auto fm = format(s); fm == "atr" || fm == "qrs") { g.files << s; used << s; ann = true; }
        if (complete) { g.type = ann ? "Сигнал + аннотации" : "Сигнал + метаданные"; g.state = "Найдено"; }
        res.groups << g;
    }
    for (const auto& p : paths) {  // остальное: несколько кандидатов не объединяем
        if (promise.isCanceled()) return;
        if (used.contains(p)) continue;
        const QString fm = format(p);
        Group g{QFileInfo(p).completeBaseName(), "Неизвестный формат", "Неизвестно", {p}};
        if (fm == "atr" || fm == "qrs") { g.type = "Аннотации отдельно"; g.state = "Без сигнала"; }
        else if (!fm.isEmpty()) { g.type = "Сигнал отдельно"; g.state = "Без аннотаций"; }
        if (!fm.isEmpty() && byStem[stem(p)].size() > 1) g.state = "Конфликт";
        res.groups << g;
    }
    QHash<QByteArray, int> seen;
    QList<QList<QByteArray>> hashes;
    for (const auto& g : res.groups) {
        QList<QByteArray> hs;
        for (const auto& f : g.files) {
            if (promise.isCanceled()) return;
            hs << sha256(f);
            if (!hs.last().isEmpty()) ++seen[hs.last()];
        }
        hashes << hs;
    }
    for (int i = 0; i < res.groups.size(); ++i)
        for (const auto& h : hashes[i]) if (seen.value(h) > 1) res.groups[i].duplicate = true;
    promise.addResult(res);
}
