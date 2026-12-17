#pragma once
#include "app/app_state.h"
#include <QDir>

class JsonProfileStore
{
public:
    explicit JsonProfileStore(QString root = QDir::currentPath());
    QVector<Profile> load() const;
    bool save(const QVector<Profile>& profiles) const;
private:
    QString m_path;
};
