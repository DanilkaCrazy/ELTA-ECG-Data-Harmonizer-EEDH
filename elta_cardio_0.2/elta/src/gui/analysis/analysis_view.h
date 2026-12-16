#pragma once
#include <QtWidgets>
#include "analysis/signal/signal_analyzer.h"
#include "domain/types.h"

class AnalysisView : public QWidget
{
public:
    AnalysisView() {
        auto* v = new QVBoxLayout(this);
        const QStringList names{"Прогрессия отведений", "Ритм", "Морфология", "Качество сигнала",
                                "Максимальные комплексы", "Вовлечённость отведений",
                                "Обзор эпизодов", "Сравнение показателей"};
        for (int i = 0; i < names.size(); ++i) {
            auto* section = new QGroupBox(names[i]);
            auto* layout = new QVBoxLayout(section);
            auto* label = new QLabel("Нет данных");
            label->setObjectName("sectionBody" + QString::number(i));
            layout->addWidget(label);
            v->addWidget(section);
            m_sections << section;
        }
    }
    void setAnalysis(const SignalAnalysis& analysis) {
        setValue(0, QString("Отведений: %1").arg(analysis.leadAvailability.size()));
        setValue(1, QString("R-пиков: %1; ЧСС: %2 уд/мин").arg(analysis.rPeaks.size()).arg(analysis.meanHr, 0, 'f', 1));
        setValue(2, "QT/QTc: UNAVAILABLE (уровень B)");
        setValue(3, QString("Правил QC: %1").arg(analysis.quality.size()));
        setValue(4, QString("Амплитуд R-пиков: %1").arg(analysis.rPeaks.size()));
        int available = 0;
        for (bool a : analysis.leadAvailability) available += a ? 1 : 0;
        setValue(5, QString("Доступно отведений: %1").arg(available));
        setValue(6, QString("Эпизодов: %1").arg(analysis.episodes.size()));
    }
    void setPredictions(const QVector<Prediction>& predictions) {
        QString text;
        for (const auto& p : predictions)
            for (const auto& c : p.classes)
                text += QString("%1: %2 ").arg(c.label).arg(c.probability, 0, 'f', 2);
        setValue(7, text.isEmpty() ? "Предсказаний нет" : text.trimmed());
    }
    int sectionCount() const { return m_sections.size(); }
private:
    void setValue(int index, const QString& text) {
        if (index < 0 || index >= m_sections.size()) return;
        QLabel* label = m_sections[index]->findChild<QLabel*>();
        if (label) label->setText(text);
    }
    QVector<QGroupBox*> m_sections;
};
