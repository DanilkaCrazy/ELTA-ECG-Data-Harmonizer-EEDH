#pragma once
#include <QtWidgets>
#include "domain/types.h"
#include "gui/common/charts.h"

class ComparisonView : public QWidget
{
public:
    ComparisonView() {
        auto* v = new QVBoxLayout(this);
        v->addWidget(new QLabel("Метрики экспериментов"));
        m_metricTable = new QTableWidget(0, 3);
        m_metricTable->setHorizontalHeaderLabels({"Метрика", "Модель", "Значение"});
        m_metricTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        v->addWidget(m_metricTable);
        v->addWidget(new QLabel("Согласие между моделями"));
        m_agreementTable = new QTableWidget(0, 3);
        m_agreementTable->setHorizontalHeaderLabels({"Пара", "Метод", "Значение"});
        m_agreementTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        v->addWidget(m_agreementTable);
        m_chart = new BarChart;
        v->addWidget(m_chart);
    }
    void setResults(const QVector<MetricsResult>& metrics, const QVector<AgreementResult>& agreement) {
        m_metricTable->setRowCount(metrics.size());
        QVector<double> values;
        QStringList labels;
        for (int i = 0; i < metrics.size(); ++i) {
            const auto& m = metrics[i];
            const QString cells[]{m.metric, m.scope, QString::number(m.value, 'f', 3)};
            for (int c = 0; c < 3; ++c) m_metricTable->setItem(i, c, new QTableWidgetItem(cells[c]));
            values << m.value;
            labels << m.metric;
        }
        m_agreementTable->setRowCount(agreement.size());
        for (int i = 0; i < agreement.size(); ++i) {
            const auto& a = agreement[i];
            const QString cells[]{a.pair, a.method, QString::number(a.value, 'f', 3)};
            for (int c = 0; c < 3; ++c) m_agreementTable->setItem(i, c, new QTableWidgetItem(cells[c]));
        }
        m_chart->setValues(values, labels);
    }
    int metricRowCount() const { return m_metricTable->rowCount(); }
    int agreementRowCount() const { return m_agreementTable->rowCount(); }
private:
    QTableWidget* m_metricTable;
    QTableWidget* m_agreementTable;
    BarChart* m_chart;
};
