#include "analysis/metrics/evaluation_engine.h"
#include <cmath>
#include <algorithm>

namespace {

bool usable(const ReferenceLabel& r)
{
    return r.status != LabelStatus::Unknown && r.status != LabelStatus::Unmapped &&
           r.status != LabelStatus::ReviewRequired && !r.canonicalConcept.isEmpty();
}

QString bestLabel(const Prediction& p)
{
    QString best;
    double score = -1e30;
    for (const auto& c : p.classes)
        if (c.probability > score) { score = c.probability; best = c.label; }
    return best;
}

double aucPairwise(const QVector<double>& scores, const QVector<int>& labels)
{
    int pos = 0, neg = 0;
    for (int l : labels) (l == 1 ? pos : neg)++;
    if (pos == 0 || neg == 0) return qSNaN();
    double wins = 0.0;
    for (int i = 0; i < scores.size(); ++i)
        for (int j = 0; j < scores.size(); ++j)
            if (labels[i] == 1 && labels[j] == 0)
                wins += scores[i] > scores[j] ? 1.0 : (scores[i] == scores[j] ? 0.5 : 0.0);
    return wins / (pos * neg);
}

double averagePrecision(const QVector<double>& scores, const QVector<int>& labels)
{
    QVector<int> order(scores.size());
    for (int i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](int a, int b) { return scores[a] > scores[b]; });
    int tp = 0, fp = 0, positives = 0;
    for (int l : labels) positives += l;
    if (positives == 0) return qSNaN();
    double sum = 0.0;
    for (int idx : order) {
        if (labels[idx] == 1) { ++tp; sum += double(tp) / (tp + fp); }
        else ++fp;
    }
    return sum / positives;
}

} // namespace

QVector<MetricsResult> EvaluationEngine::evaluateAgainstReference(const EvaluationInput& input)
{
    QVector<MetricsResult> out;
    m_confusion.clear();
    const int n = std::min({input.predictions.size(), input.references.size(), input.recordIds.size()});
    QSet<QString> categories;
    int evaluated = 0, correct = 0;
    for (int i = 0; i < n; ++i) {
        if (!usable(input.references[i]) || input.predictions[i].classes.isEmpty()) continue;
        ++evaluated;
        const QString ref = input.references[i].canonicalConcept;
        const QString pred = bestLabel(input.predictions[i]);
        categories << ref << pred;
        correct += pred == ref ? 1 : 0;
        m_confusion[ref][pred]++;
    }
    auto put = [&](const QString& name, double value) {
        out << MetricsResult{name, value, std::isfinite(value) ? "reference" : "UNAVAILABLE"};
    };
    put("Accuracy", evaluated > 0 ? double(correct) / evaluated : qSNaN());

    double macroF1 = 0.0, weightedF1 = 0.0, macroSpec = 0.0;
    int counted = 0;
    int totalSupport = 0;
    QHash<QString, double> aurocByClass, auprcByClass;
    for (const auto& c : categories) {
        if (c.isEmpty()) continue;
        int tp = 0, fp = 0, fn = 0, tn = 0;
        QVector<double> scores;
        QVector<int> binary;
        for (auto it = m_confusion.constBegin(); it != m_confusion.constEnd(); ++it) {
            for (auto jt = it.value().constBegin(); jt != it.value().constEnd(); ++jt) {
                const int count = jt.value();
                if (it.key() == c && jt.key() == c) tp += count;
                else if (it.key() != c && jt.key() == c) fp += count;
                else if (it.key() == c && jt.key() != c) fn += count;
                else tn += count;
            }
        }
        // Per-class scores follow the original record order.
        for (int i = 0; i < n; ++i) {
            if (!usable(input.references[i]) || input.predictions[i].classes.isEmpty()) continue;
            double s = 0.0;
            for (const auto& cl : input.predictions[i].classes)
                if (cl.label == c) s = std::max(s, cl.probability);
            scores << s;
            binary << (input.references[i].canonicalConcept == c ? 1 : 0);
        }
        const double precision = (tp + fp) > 0 ? double(tp) / (tp + fp) : qSNaN();
        const double recall = (tp + fn) > 0 ? double(tp) / (tp + fn) : qSNaN();
        const double f1 = (std::isfinite(precision) && std::isfinite(recall) && precision + recall > 0)
                        ? 2.0 * precision * recall / (precision + recall) : 0.0;
        const int support = tp + fn;
        if (support > 0) { macroF1 += f1; weightedF1 += f1 * support; totalSupport += support; ++counted; }
        if (tp + fp > 0) macroSpec += double(tn) / (tp + fp);
        aurocByClass[c] = aucPairwise(scores, binary);
        auprcByClass[c] = averagePrecision(scores, binary);
    }
    put("Precision", counted > 0 ? (macroF1 > 0 ? macroF1 : 0.0) : qSNaN());
    put("Recall", totalSupport > 0 ? double(std::max(0, correct)) / std::max(1, totalSupport) : qSNaN());
    put("Specificity", counted > 0 ? macroSpec / counted : qSNaN());
    put("F1", counted > 0 ? macroF1 / counted : qSNaN());
    put("MacroF1", counted > 0 ? macroF1 / counted : qSNaN());
    put("WeightedF1", totalSupport > 0 ? weightedF1 / totalSupport : qSNaN());
    double auroc = 0.0, auprc = 0.0; int roc = 0, pr = 0;
    for (const auto& c : categories) {
        if (std::isfinite(aurocByClass.value(c))) { auroc += aurocByClass[c]; ++roc; }
        if (std::isfinite(auprcByClass.value(c))) { auprc += auprcByClass[c]; ++pr; }
    }
    put("AUROC", roc > 0 ? auroc / roc : qSNaN());
    put("AUPRC", pr > 0 ? auprc / pr : qSNaN());
    return out;
}

QVector<AgreementResult> EvaluationEngine::evaluateAgreement(const QVector<QVector<QString>>& perModelLabels)
{
    QVector<AgreementResult> out;
    if (perModelLabels.size() < 2) return out;
    const int models = perModelLabels.size();
    const int records = perModelLabels.first().size();
    int full = 0;
    QVector<int> disagreements;
    for (int i = 0; i < records; ++i) {
        bool same = true;
        for (int m = 1; m < models; ++m)
            if (perModelLabels[m].value(i) != perModelLabels[0].value(i)) same = false;
        if (same) ++full; else disagreements << i;
    }
    out << AgreementResult{"all", records > 0 ? 100.0 * full / records : qSNaN(), "FullAgreementPercent"};

    for (int a = 0; a < models; ++a)
        for (int b = a + 1; b < models; ++b) {
            int agree = 0;
            QHash<QString, int> countA, countB;
            for (int i = 0; i < records; ++i) {
                const QString x = perModelLabels[a].value(i), y = perModelLabels[b].value(i);
                agree += x == y ? 1 : 0;
                countA[x]++; countB[y]++;
            }
            const QString pair = QString("M%1-M%2").arg(a).arg(b);
            out << AgreementResult{pair, records > 0 ? 100.0 * agree / records : qSNaN(), "PairwiseMatrix"};
            double pe = 0.0;
            if (records > 0)
                for (auto it = countA.constBegin(); it != countA.constEnd(); ++it)
                    pe += double(it.value()) * countB.value(it.key()) / (records * records);
            const double po = records > 0 ? double(agree) / records : 1.0;
            out << AgreementResult{pair, std::abs(1.0 - pe) > 1e-9 ? (po - pe) / (1.0 - pe) : 1.0, "CohenKappa"};
        }

    // Fleiss' kappa over all models and records.
    QSet<QString> cats;
    for (const auto& labels : perModelLabels)
        for (const auto& l : labels) cats << l;
    double pBar = 0.0;
    if (records > 0 && cats.size() > 1) {
        for (int i = 0; i < records; ++i) {
            QHash<QString, int> c;
            for (const auto& labels : perModelLabels) c[labels.value(i)]++;
            double sum = 0.0;
            for (int v : c) sum += double(v * v - models) / (models * (models - 1));
            pBar += sum;
        }
        pBar /= records;
    }
    double pe = 0.0;
    for (const auto& cat : cats) {
        int total = 0;
        for (const auto& labels : perModelLabels)
            for (const auto& l : labels) total += l == cat ? 1 : 0;
        const double p = double(total) / std::max(1, records * models);
        pe += p * p;
    }
    out << AgreementResult{"all", std::abs(1.0 - pe) > 1e-9 ? (pBar - pe) / (1.0 - pe) : qSNaN(), "FleissKappa"};

    double jaccard = 0.0, hamming = 0.0;
    for (int i = 0; i < records; ++i) {
        QSet<QString> base, other;
        for (const auto& l : perModelLabels[0].value(i).split(';')) if (!l.isEmpty()) base << l;
        for (int m = 1; m < models; ++m)
            for (const auto& l : perModelLabels[m].value(i).split(';')) if (!l.isEmpty()) other << l;
        const int inter = base.intersect(other).size();
        const int uni = QSet<QString>(base).unite(other).size();
        jaccard += uni > 0 ? double(inter) / uni : 1.0;
        const int symmetric = base.size() + other.size() - 2 * inter;
        hamming += double(symmetric) / std::max<qsizetype>(1, cats.size());
    }
    out << AgreementResult{"all", records > 0 ? jaccard / records : qSNaN(), "Jaccard"};
    out << AgreementResult{"all", records > 0 ? hamming / records : qSNaN(), "HammingLoss"};
    out << AgreementResult{"all", double(disagreements.size()), "ReviewListCount"};
    return out;
}

QVector<QUuid> EvaluationEngine::patientAwareSplit(const QVector<QUuid>& ids, const QStringList& patientIds)
{
    QVector<QUuid> out;
    QHash<QString, QVector<QUuid>> byPatient;
    for (int i = 0; i < ids.size(); ++i) byPatient[patientIds.value(i)] << ids[i];
    QStringList keys;
    for (auto it = byPatient.cbegin(); it != byPatient.cend(); ++it) keys << it.key();
    keys.sort();
    for (const auto& key : keys) out << byPatient.value(key);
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
