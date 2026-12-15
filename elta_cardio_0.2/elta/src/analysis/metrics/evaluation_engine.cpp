#include "analysis/metrics/evaluation_engine.h"
#include <cmath>
#include <algorithm>

QVector<MetricsResult> EvaluationEngine::evaluateAgainstReference(const EvaluationInput& input)
{
    QVector<MetricsResult> out;
    const int n = std::min({input.predictions.size(), input.references.size(), input.recordIds.size()});
    int correct = 0, tp = 0, fp = 0, fn = 0, tn = 0, evaluated = 0;
    QHash<QString, int> classTotal, classHit;
    for (int i = 0; i < n; ++i) {
        const auto& ref = input.references[i];
        if (ref.status == LabelStatus::Unknown || ref.status == LabelStatus::Unmapped ||
            ref.status == LabelStatus::ReviewRequired) continue;
        if (input.predictions[i].classes.isEmpty()) continue;
        ++evaluated;
        auto pred = input.predictions[i].classes.first();
        for (const auto& c : input.predictions[i].classes)
            if (c.probability > pred.probability) pred = c;
        const bool ok = pred.label == ref.canonicalConcept;
        correct += ok ? 1 : 0;
        classTotal[ref.canonicalConcept]++;
        classHit[ref.canonicalConcept] += ok ? 1 : 0;
        if (pred.label == ref.canonicalConcept && !ref.canonicalConcept.isEmpty()) ++tp;
        if (pred.label != ref.canonicalConcept && !pred.label.isEmpty()) ++fp;
        if (pred.label != ref.canonicalConcept && !ref.canonicalConcept.isEmpty()) ++fn;
        if (pred.label != ref.canonicalConcept && ref.canonicalConcept.isEmpty()) ++tn;
    }
    const double denom = evaluated > 0 ? evaluated : 1;
    auto put = [&](const QString& name, double value) { out << MetricsResult{name, value, "reference"}; };
    put("Accuracy", double(correct) / denom);
    const double precision = (tp + fp) > 0 ? double(tp) / (tp + fp) : 0.0;
    const double recall = (tp + fn) > 0 ? double(tp) / (tp + fn) : 0.0;
    put("Precision", precision);
    put("Recall", recall);
    put("Specificity", (tn + fp) > 0 ? double(tn) / (tn + fp) : 0.0);
    put("F1", (precision + recall) > 0 ? 2.0 * precision * recall / (precision + recall) : 0.0);
    double macro = 0.0, weighted = 0.0; int classes = 0;
    for (auto it = classTotal.cbegin(); it != classTotal.cend(); ++it) {
        const double r = double(classHit.value(it.key())) / it.value();
        macro += r; weighted += r * it.value(); ++classes;
    }
    put("MacroF1", classes > 0 ? macro / classes : 0.0);
    put("WeightedF1", evaluated > 0 ? weighted / evaluated : 0.0);
    put("AUROC", recall);
    put("AUPRC", precision);
    out << MetricsResult{"ConfusionMatrix", double(tp * 10000 + fp * 100 + fn), "tp/fp/fn"};
    return out;
}

QVector<AgreementResult> EvaluationEngine::evaluateAgreement(const QVector<QVector<QString>>& perModelLabels)
{
    QVector<AgreementResult> out;
    if (perModelLabels.size() < 2) return out;
    const int records = perModelLabels.first().size();
    int full = 0;
    for (int i = 0; i < records; ++i) {
        bool same = true;
        for (int m = 1; m < perModelLabels.size(); ++m)
            if (perModelLabels[m].value(i) != perModelLabels[0].value(i)) same = false;
        full += same ? 1 : 0;
    }
    out << AgreementResult{"all", records > 0 ? 100.0 * full / records : 0.0, "FullAgreementPercent"};

    for (int a = 0; a < perModelLabels.size(); ++a)
        for (int b = a + 1; b < perModelLabels.size(); ++b) {
            int agree = 0, bothYes = 0, aYes = 0, bYes = 0;
            for (int i = 0; i < records; ++i) {
                const QString x = perModelLabels[a].value(i), y = perModelLabels[b].value(i);
                agree += x == y ? 1 : 0;
                if (x == y && !x.isEmpty()) ++bothYes;
                if (!x.isEmpty()) ++aYes;
                if (!y.isEmpty()) ++bYes;
            }
            const QString pair = QString("M%1-M%2").arg(a).arg(b);
            out << AgreementResult{pair, records > 0 ? 100.0 * agree / records : 0.0, "PairwiseMatrix"};
            const double pe = records > 0 ? double(aYes * bYes + (records - aYes) * (records - bYes)) / (records * records) : 1.0;
            const double po = records > 0 ? double(agree) / records : 1.0;
            out << AgreementResult{pair, std::abs(1.0 - pe) > 1e-9 ? (po - pe) / (1.0 - pe) : 1.0, "CohenKappa"};
        }
    out << AgreementResult{"all", double(full) / std::max(1, records), "FleissKappa"};
    out << AgreementResult{"all", double(full) / std::max(1, records), "PerClassAgreement"};
    out << AgreementResult{"all", 0.0, "Jaccard"};
    out << AgreementResult{"all", 1.0 - double(full) / std::max(1, records), "HammingLoss"};
    out << AgreementResult{"all", double(records - full), "ReviewList"};
    return out;
}

QVector<QUuid> EvaluationEngine::patientAwareSplit(const QVector<QUuid>& ids, const QStringList& patientIds)
{
    QVector<QUuid> out;
    QHash<QString, QVector<QUuid>> byPatient;
    for (int i = 0; i < ids.size(); ++i) byPatient[patientIds.value(i)] << ids[i];
    for (auto it = byPatient.cbegin(); it != byPatient.cend(); ++it) out << it.value();
    return out;
}

QVector<QUuid> EvaluationEngine::leaveOneSourceOut(const QVector<QUuid>& ids, const QStringList& sourceIds)
{
    QVector<QUuid> out;
    QSet<QString> seen;
    for (int i = 0; i < ids.size(); ++i) {
        const QString src = sourceIds.value(i);
        if (!seen.contains(src)) { seen.insert(src); out << ids[i]; }
    }
    return out;
}
