#include <QtWidgets>
#include <QtConcurrent>
#include "Scanner.h"
#include "Workstation.h"

static QLabel* label(const QString& text, const char* role) {
    auto* l = new QLabel(text);
    l->setProperty("role", role);
    l->setWordWrap(true);
    return l;
}
static QFrame* card(std::initializer_list<QWidget*> items) {
    auto* f = new QFrame;
    f->setProperty("role", "card");
    auto* v = new QVBoxLayout(f);
    for (auto* w : items) v->addWidget(w);
    return f;
}
static QWidget* homePage() {
    auto* page = new QWidget;
    auto* v = new QVBoxLayout(page);
    v->addWidget(label("Добро пожаловать в ELTA", "title"));
    v->addWidget(label("Демонстрационные данные из макета: база данных ещё не подключена.", "muted"));
    auto* stats = new QHBoxLayout;
    const QString s[][2] = {{"04", "Проекта"}, {"12 480", "ЭКГ-записей"}, {"06", "Подключённых датасетов"}, {"23", "Записи требуют проверки"}};
    for (const auto& x : s) stats->addWidget(card({label(x[0], "number"), label(x[1], "muted")}));
    v->addLayout(stats);
    v->addWidget(label("Мои проекты", "section"));
    auto* projects = new QHBoxLayout;
    const QString p[][2] = {{"ЭЛТА-Кардио", "Основной проект классификации ЭКГ\nЗаписей: 8 420"},
        {"Ритм-Скрининг 2026", "Детекция фибрилляции предсердий (AF / VT)\nЗаписей: 2 840"},
        {"Реконструкция V1–V6", "Оценка отсутствующих отведений из II и V1\nЗаписей: 1 220"}};
    for (const auto& x : p) projects->addWidget(card({label(x[0], "section"), label(x[1], "muted")}));
    v->addLayout(projects);
    v->addStretch();
    return page;
}
static QWidget* importPage(std::function<void(const QString&)> open) {
    auto* page = new QWidget;
    auto* v = new QVBoxLayout(page);
    auto* top = new QHBoxLayout;
    auto* choose = new QPushButton("Сканировать папку");
    choose->setProperty("role", "primary");
    auto* cancel = new QPushButton("Отменить");
    cancel->setEnabled(false);
    top->addWidget(label("Импорт данных", "title"), 1);
    top->addWidget(cancel);
    top->addWidget(choose);
    v->addLayout(top);
    auto* status = label("Выберите корневую папку. Вложенные папки сканируются, исходные файлы не изменяются.", "muted");
    v->addWidget(status);

    auto* stats = new QHBoxLayout;
    auto *files = label("0", "number"), *groups = label("0", "number"), *unknown = label("0", "number");
    stats->addWidget(card({files, label("Файлов", "muted")}));
    stats->addWidget(card({groups, label("Групп записей", "muted")}));
    stats->addWidget(card({unknown, label("Не распознано", "muted")}));
    v->addLayout(stats);

    auto* chips = new QHBoxLayout;
    auto* filter = new QButtonGroup(page);
    const QStringList names{"Все файлы", "Только сигналы", "Только аннотации", "Только заголовки", "Неизвестные форматы", "Неполные группы", "Дубликаты"};
    for (int i = 0; i < names.size(); ++i) {
        auto* b = new QPushButton(names[i]);
        b->setCheckable(true);
        b->setChecked(i == 0);
        filter->addButton(b, i);
        chips->addWidget(b);
    }
    chips->addStretch();
    v->addLayout(chips);

    auto* table = new QTableWidget(0, 4);
    table->setHorizontalHeaderLabels({"Запись", "Файлы", "Тип данных", "Состояние"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    v->addWidget(table, 1);
    QObject::connect(table, &QTableWidget::cellDoubleClicked, page, [=](int r, int) {
        open(table->item(r, 0)->toolTip().section('\n', 0, 0));
    });
    auto* import = new QPushButton("Импортировать выбранные записи");
    import->setEnabled(false);
    import->setToolTip("Станет доступно после подключения PostgreSQL и HDF5");
    v->addWidget(import, 0, Qt::AlignRight);

    auto apply = [=] {
        for (int r = 0; r < table->rowCount(); ++r) {
            auto* i = table->item(r, 0);
            const QString type = table->item(r, 2)->text(), state = table->item(r, 3)->text();
            const bool show[]{true, type == "Сигнал отдельно", type == "Аннотации отдельно", type == "Только заголовок",
                              state == "Неизвестно", state == "Неполная", i->data(Qt::UserRole).toBool()};
            table->setRowHidden(r, !show[filter->checkedId()]);
        }
    };
    QObject::connect(filter, &QButtonGroup::idClicked, page, apply);

    auto* watcher = new QFutureWatcher<ScanResult>(page);
    QObject::connect(choose, &QPushButton::clicked, page, [=] {
        const QString root = QFileDialog::getExistingDirectory(page, "Корневая папка");
        if (root.isEmpty()) return;
        table->setRowCount(0);
        for (auto* l : {files, groups, unknown}) l->setText("0");
        status->setText("Сканирование и расчёт SHA-256: " + root);
        choose->setEnabled(false);
        cancel->setEnabled(true);
        watcher->setFuture(QtConcurrent::run(scan, root));
    });
    QObject::connect(cancel, &QPushButton::clicked, watcher, [=] { watcher->cancel(); });
    QObject::connect(watcher, &QFutureWatcherBase::finished, page, [=] {
        choose->setEnabled(true);
        cancel->setEnabled(false);
        if (watcher->isCanceled() || watcher->future().resultCount() == 0) { status->setText("Сканирование отменено."); return; }
        const ScanResult res = watcher->result();
        int bad = 0;
        table->setRowCount(res.groups.size());
        for (int r = 0; r < res.groups.size(); ++r) {
            const Group& g = res.groups[r];
            QStringList short_names;
            for (const auto& f : g.files) short_names << QFileInfo(f).fileName();
            const QString cells[]{g.key, short_names.join(", "), g.type, g.state};
            for (int c = 0; c < 4; ++c) table->setItem(r, c, new QTableWidgetItem(cells[c]));
            table->item(r, 0)->setCheckState(g.state == "Конфликт" || g.state == "Неизвестно" ? Qt::Unchecked : Qt::Checked);
            table->item(r, 0)->setData(Qt::UserRole, g.duplicate);
            table->item(r, 0)->setToolTip(g.files.join('\n'));
            bad += g.state == "Неизвестно";
        }
        files->setText(QString::number(res.files));
        groups->setText(QString::number(res.groups.size() - bad));
        unknown->setText(QString::number(bad));
        status->setText("Сканирование завершено. Двойной щелчок по записи WFDB открывает её в рабочей станции.");
        apply();
    });
    return page;
}
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    if (QFile f(":/theme.qss"); f.open(QIODevice::ReadOnly)) app.setStyleSheet(f.readAll());
    QMainWindow w;
    w.setWindowTitle("ELTA Cardio");
    auto* nav = new QListWidget;
    nav->setObjectName("nav");
    nav->setFixedWidth(220);
    auto* pages = new QStackedWidget;
    auto* station = new Workstation;
    const QStringList items{"Главная", "Проекты", "Библиотека записей", "Рабочая станция ЭКГ", "Диагностические метки", "Контроль качества", "Эксперименты", "Экспорт и интеграция"};
    for (int i = 0; i < items.size(); ++i) {
        nav->addItem(items[i]);
        // Как в макете, импорт открывается из раздела «Библиотека записей».
        pages->addWidget(i == 0 ? static_cast<QWidget*>(homePage()) : i == 2 ? static_cast<QWidget*>(importPage([=](const QString& path) { if (station->open(path)) nav->setCurrentRow(3); })) : i == 3 ? static_cast<QWidget*>(station) : static_cast<QWidget*>(card({label(items[i], "title"), label("Раздел появится на следующих этапах.", "muted")})));
    }
    QObject::connect(nav, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);
    nav->setCurrentRow(0);
    auto* body = new QWidget;
    auto* h = new QHBoxLayout(body);
    h->setContentsMargins(0, 0, 0, 0);
    h->addWidget(nav);
    h->addWidget(pages, 1);
    w.setCentralWidget(body);
    w.resize(1280, 800);
    w.show();
    return app.exec();
}
