#pragma once
#include <QObject>
#include "ports/ports.h"

class ImportService;

// Выполняет importBatch в рабочем потоке QThread; прогресс и результат
// передаются в GUI через queued-сигналы Qt.
class ImportWorker : public QObject
{
    Q_OBJECT
public:
    explicit ImportWorker(ImportService* service, QObject* parent = nullptr);

public slots:
    void start(const ImportRequest& request);
    void cancel();

signals:
    void progress(int done, int total, const QString& message);
    void finished(bool ok, int imported, int failed, bool cancelled,
                  const QStringList& errors, const QString& error);

private:
    ImportService* m_service;
};
