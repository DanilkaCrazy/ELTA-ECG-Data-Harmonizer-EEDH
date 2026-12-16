#pragma once
#include <QtGlobal>
#include <QVector>

// Non-destructive resampling: returns a new array, never touches the input.
// Downsampling applies a simple moving-average anti-alias filter when requested.
QVector<float> resampleSignal(const QVector<float>& input, double fromFs, double toFs,
                              bool antiAlias = true);
