#include "adapters/storage/profile_store.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

JsonProfileStore::JsonProfileStore(QString root) : m_path(root + "/profiles.json") {}

QVector<Profile> JsonProfileStore::load() const
{
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QVector<Profile> out;
    const QJsonArray arr = QJsonDocument::fromJson(f.readAll()).object().value("profiles").toArray();
    for (const auto& v : arr) {
        const QJsonObject o = v.toObject();
        Profile p;
        p.id = QUuid::fromString(o.value("id").toString());
        p.name = o.value("name").toString();
        p.targetFs = o.value("targetFs").toDouble(250.0);
        p.qcProfile = o.value("qcProfile").toString("RHYTHM_ANALYSIS");
        p.episodeWindow = o.value("episodeWindow").toDouble(10.0);
        for (const auto& l : o.value("leads").toArray()) p.leads << l.toString();
        out << p;
    }
    return out;
}

bool JsonProfileStore::save(const QVector<Profile>& profiles) const
{
    QJsonArray arr;
    for (const auto& p : profiles) {
        QJsonObject o;
        o["id"] = p.id.toString(QUuid::WithoutBraces);
        o["name"] = p.name;
        o["targetFs"] = p.targetFs;
        o["qcProfile"] = p.qcProfile;
        o["episodeWindow"] = p.episodeWindow;
        QJsonArray leads;
        for (const auto& l : p.leads) leads << l;
        o["leads"] = leads;
        arr << o;
    }
    QJsonObject root;
    root["schema_version"] = 1;
    root["profiles"] = arr;
    const QString temp = m_path + ".tmp";
    QFile f(temp);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(root).toJson());
    f.close();
    QFile::remove(m_path);
    return QFile::rename(temp, m_path);
}
