#include <QtTest>
#include "analysis/labels/label_engine.h"

class LabelsTest : public QObject
{
    Q_OBJECT
private slots:
    void test_missing_annotation_is_unknown()
    {
        LabelEngine engine;
        const auto labels = engine.importAnnotations({});
        QCOMPARE(labels.size(), 1);
        QCOMPARE(labels.first().status, LabelStatus::Unknown);
    }

    void test_original_code_preserved_after_mapping()
    {
        LabelEngine engine;
        auto labels = engine.importAnnotations({WfdbAnnotation{10, "V", AnnotationCategory::Beat}});
        QCOMPARE(labels.first().sourceCode, QString("V"));
        QVERIFY(engine.setStatus(labels[0], LabelStatus::Confirmed, "researcher", "checked"));
        QCOMPARE(labels.first().sourceCode, QString("V"));
        QCOMPARE(labels.first().status, LabelStatus::Confirmed);
        QCOMPARE(engine.history().size(), 1);
    }

    void test_unmapped_status()
    {
        LabelEngine engine;
        const auto labels = engine.importAnnotations({WfdbAnnotation{5, "UNKNOWN_X", AnnotationCategory::Beat}});
        QCOMPARE(labels.first().status, LabelStatus::Unmapped);
        QVERIFY(labels.first().canonicalConcept.isEmpty());
    }
};

QObject* createLabelsTest() { return new LabelsTest; }
#include "test_labels.moc"
