#pragma once
#include <QtWidgets>

namespace ui {

inline QLabel* label(const QString& text, const char* role = nullptr, QWidget* parent = nullptr)
{
    auto* l = new QLabel(text, parent);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->setWordWrap(true);
    l->setMinimumHeight(20);
    if (role) l->setProperty("role", role);
    return l;
}

inline QFrame* card(QWidget* parent = nullptr)
{
    auto* f = new QFrame(parent);
    f->setProperty("role", "card");
    auto* v = new QVBoxLayout(f);
    v->setContentsMargins(14, 12, 14, 12);
    v->setSpacing(8);
    return f;
}

inline QVBoxLayout* cardLayout(QFrame* f) { return qobject_cast<QVBoxLayout*>(f->layout()); }

inline QPushButton* primary(const QString& text, QWidget* parent = nullptr)
{
    auto* b = new QPushButton(text, parent);
    b->setProperty("role", "primary");
    b->setMinimumHeight(32);
    return b;
}

inline QPushButton* chip(const QString& text, QWidget* parent = nullptr)
{
    auto* b = new QPushButton(text, parent);
    b->setCheckable(true);
    b->setMinimumHeight(30);
    b->setProperty("role", "chip");
    return b;
}

inline QTableWidget* grid(const QStringList& headers, QWidget* parent = nullptr)
{
    auto* t = new QTableWidget(0, headers.size(), parent);
    t->setHorizontalHeaderLabels(headers);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    t->verticalHeader()->hide();
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setAlternatingRowColors(true);
    return t;
}

inline void setRow(QTableWidget* table, int row, const QStringList& cells)
{
    for (int c = 0; c < cells.size() && c < table->columnCount(); ++c)
        table->setItem(row, c, new QTableWidgetItem(cells[c]));
}

inline QLabel* badge(const QString& text, const char* kind, QWidget* parent = nullptr)
{
    auto* l = new QLabel(text, parent);
    l->setProperty("role", kind);
    l->setAlignment(Qt::AlignCenter);
    return l;
}

inline QWidget* divider(Qt::Orientation o = Qt::Horizontal, QWidget* parent = nullptr)
{
    auto* line = new QFrame(parent);
    line->setFrameShape(o == Qt::Horizontal ? QFrame::HLine : QFrame::VLine);
    line->setFrameShadow(QFrame::Plain);
    line->setProperty("role", "divider");
    return line;
}

} // namespace ui
