#pragma once
#include <QtCore>

struct ScanGroup {
    QString key, type, state;
    QStringList files;
    bool duplicate = false;
};

struct ScanResult {
    QVector<ScanGroup> groups;
    int files = 0;
};

ScanResult scanDirectory(const QString& root);
QString detectFormat(const QString& path);
QStringList headerRefs(const QString& path);
