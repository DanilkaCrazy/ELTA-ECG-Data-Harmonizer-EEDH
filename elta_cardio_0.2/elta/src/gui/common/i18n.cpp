#include "gui/common/i18n.h"

I18n::I18n()
{
    const QVector<QPair<QString, QString>> pairs{
        {"Главная", "Home"}, {"Проекты", "Projects"}, {"Библиотека записей", "Record Library"},
        {"Рабочая станция ЭКГ", "ECG Workstation"}, {"Сигнальная обработка", "Signal Processing"},
        {"Диагностические метки", "Diagnostic Labels"}, {"Контроль качества", "Quality Control"},
        {"Эксперименты", "Experiments"}, {"Экспорт и интеграция", "Export & Integration"},
        {"Профили", "Profiles"},
        {"Добро пожаловать в ELTA Data Studio", "Welcome to ELTA Data Studio"},
        {"Исследовательская среда для работы с массивами, анализа и подготовки ЭКГ", "Research environment for ECG arrays, analysis and preparation"},
        {"Импорт данных", "Import Data"}, {"Создать проект", "Create Project"}, {"Открыть проект", "Open Project"},
        {"Мои проекты", "My Projects"}, {"Активный", "Active"}, {"Проекта", "Projects"},
        {"ЭКГ-записей", "ECG records"}, {"Подключённых датасетов", "Connected datasets"},
        {"Записи требуют проверки", "Records needing review"},
        {"Подключённые датасеты", "Connected Datasets"}, {"Последние задачи и проверки", "Recent Tasks & Checks"},
        {"Название", "Name"}, {"Путь", "Path"}, {"Записи", "Records"}, {"Статус", "Status"},
        {"Доступен", "Available"}, {"Задач пока нет — запустите сканирование в разделе «Библиотека записей»", "No tasks yet — start a scan in Record Library"},
        {"Каталогизация файлов, определение WFDB/MAT-форматов и группировка связанных записей", "File cataloging, WFDB/MAT format detection and grouping of related records"},
        {"Добавить файлы", "Add Files"}, {"Сканировать папку", "Scan Folder"}, {"Обзор", "Browse"},
        {"Корневая папка датасета", "Dataset root folder"}, {"Рекурсивный поиск во вложенных папках: все уровни", "Recursive search in subfolders: all levels"},
        {"Файлов", "Files"}, {"Групп записей", "Record groups"}, {"Не распознано", "Unrecognized"},
        {"Все файлы", "All Files"}, {"Только сигналы", "Signals Only"}, {"Только аннотации", "Annotations Only"},
        {"Только заголовки", "Headers Only"}, {"Неизвестные форматы", "Unknown Formats"},
        {"Неполные группы", "Incomplete Groups"}, {"Дубликаты", "Duplicates"},
        {"Запись", "Record"}, {"Файлы", "Files"}, {"Тип данных", "Data Type"}, {"Состояние", "State"},
        {"Импортировать выбранные записи", "Import Selected Records"}, {"Удалить выбранные", "Delete Selected"},
        {"500 Гц (hr)", "500 Hz (hr)"}, {"100 Гц (lr)", "100 Hz (lr)"},
        {"Оба варианта (hr + lr)", "Both variants (hr + lr)"}, {"Отменить импорт", "Cancel Import"},
        {"Сигналы", "Signals"}, {"Импортирован", "Imported"},
        {"Группировка по идентификаторам и связям файлов", "Grouping by record identifiers and file links"},
        {"Пул ЭКГ", "ECG Pool"}, {"Поиск записей...", "Search records..."}, {"Все", "All"},
        {"12 отв.", "12 leads"}, {"500 Гц", "500 Hz"}, {"VT / AF", "VT / AF"},
        {"Перетащите запись на дорожку", "Drag a record onto a track"}, {"Дорожки: %1", "Tracks: %1"},
        {"+ Добавить запись", "+ Add Record"}, {"Сохранить сессию", "Save Session"},
        {"Воспроизвести", "Play"}, {"Пауза", "Pause"}, {"Стоп", "Stop"},
        {"Сетка ЭКГ", "ECG Grid"}, {"Инспектор", "Inspector"}, {"Запись не выбрана", "No record selected"},
        {"Выбрана %1", "Selected %1"}, {"Частота дискретизации", "Sampling rate"},
        {"Каналы", "Channels"}, {"Длительность", "Duration"},
        {"Отображаемые отведения", "Displayed Leads"}, {"Операции", "Operations"},
        {"Частота", "Frequency"}, {"Отведения", "Leads"}, {"Фильтрация", "Filtering"},
        {"Нормализация", "Normalization"}, {"Сегментация", "Segmentation"}, {"Контроль", "Control"},
        {"Целевая частота, Гц", "Target frequency, Hz"},
        {"Антиалиасинговая фильтрация включена по умолчанию", "Anti-alias filtering enabled by default"},
        {"В выбранной записи", "In selected record"}, {"Выбранным записям", "Selected records"},
        {"Всему проекту", "Whole project"}, {"Применить обработку", "Apply Processing"},
        {"Удалить запись", "Delete Record"}, {"Готово · %1 записей · %2 дорожек", "Ready · %1 records · %2 tracks"},
        {"Панель обработки сигналов", "Signal Processing Panel"},
        {"Неразрушающее преобразование сигналов: создаётся версия, оригинал сохраняется", "Non-destructive signal transforms: a new version is created, the original is kept"},
        {"История версий (%1)", "Version History (%1)"}, {"Преобразование частоты", "Frequency Conversion"},
        {"Запись", "Record"}, {"Исходная частота", "Source rate"}, {"Целевая частота (Гц)", "Target rate (Hz)"},
        {"Применить антиалиасинговую фильтрацию перед понижением", "Apply anti-alias filtering before downsampling"},
        {"Пропустить записи, уже соответствующие целевой частоте", "Skip records already at target rate"},
        {"Предварительный просмотр", "Preview"}, {"Применить преобразование", "Apply Transform"},
        {"Управление отведениями", "Lead Management"}, {"Выбрать все", "Select All"}, {"Снять выбор", "Clear Selection"},
        {"Операции с отведениями", "Lead Operations"}, {"Выбрать существующие отведения", "Select Existing Leads"},
        {"Вычислить допустимые отведения", "Compute Available Leads"},
        {"Реконструировать отсутствующие отведения моделью", "Reconstruct Missing Leads with Model"},
        {"Редактор диагностических меток", "Diagnostic Label Editor"},
        {"Унификация исходных меток датасетов, SNOMED CT, SCP-ECG и классов ELTA", "Unification of dataset labels, SNOMED CT, SCP-ECG and ELTA classes"},
        {"Добавить правило", "Add Rule"}, {"Подтвердить соответствие", "Confirm Mapping"},
        {"Все метки", "All Labels"}, {"Классы ELTA", "ELTA Classes"},
        {"Исходная метка", "Source Label"}, {"Нормализованная метка", "Normalized Label"},
        {"Метка не выбрана", "No label selected"}, {"Система: %1", "System: %1"}, {"Код: %1", "Code: %1"},
        {"Исходный код", "Source Code"}, {"Стандарт", "Standard"},
        {"Нормализованный класс ELTA", "Normalized ELTA Class"},
        {"Подключить модель", "Add Model"}, {"Светлая тема", "Light Theme"}, {"Тёмная тема", "Dark Theme"},
        {"Язык", "Language"}, {"Русский", "Russian"}, {"English", "English"},
        {"Сравнение экспериментов", "Experiment Comparison"}, {"ЭКГ-анализ записи", "ECG Record Analysis"},
        {"Метрики экспериментов", "Experiment Metrics"}, {"Согласие между моделями", "Inter-model Agreement"},
        {"Профили", "Profiles"}, {"Новый профиль", "New Profile"}, {"Удалить профиль", "Delete Profile"},
        {"Применить профиль", "Apply Profile"}, {"Имя профиля", "Profile Name"},
        {"Профиль QC", "QC Profile"}, {"Окно эпизода, с", "Episode window, s"},
        {"Профиль не выбран", "No profile selected"}, {"Профиль применён", "Profile applied"},
        {"Сканирование завершено. Двойной щелчок по WFDB-записи открывает её в рабочей станции.", "Scan complete. Double-click a WFDB record to open it in the workstation."},
        {"Удалить запись?", "Delete record?"}, {"Исходные файлы не удаляются — удаляется только запись проекта.", "Source files are not deleted — only the project record is removed."},
        {"Тёмная тема включена", "Dark theme enabled"}, {"Светлая тема включена", "Light theme enabled"}
    };
    for (const auto& p : pairs) m_dict.insert(p.first, p.second);
}

I18n& I18n::instance() { static I18n i; return i; }

QString I18n::t(const QString& source) const
{
    if (m_lang == Lang::Ru) return source;
    return m_dict.value(source, source);
}

void I18n::setLang(Lang lang)
{
    m_lang = lang;
    retranslateAll();
}

void I18n::apply(QWidget* root)
{
    if (!root) return;
    const QString original = root->property("i18nSource").toString();
    const QString source = original.isEmpty() ? root->windowTitle() : original;
    if (!source.isEmpty()) root->setProperty("i18nSource", source);
    if (!source.isEmpty() && !root->windowTitle().isEmpty())
        root->setWindowTitle(t(source));

    auto translateText = [this](QObject* obj, const char* prop, const char* srcProp) {
        const QString src = obj->property(srcProp).toString();
        if (src.isEmpty()) return;
        obj->setProperty(prop, t(src));
    };

    if (auto* w = qobject_cast<QLabel*>(root)) {
        const QString src = w->property("i18nSource").toString();
        if (src.isEmpty()) { w->setProperty("i18nSource", w->text()); translateText(w, "text", "i18nSource"); }
        else w->setText(t(src));
    } else if (auto* b = qobject_cast<QAbstractButton*>(root)) {
        const QString src = b->property("i18nSource").toString();
        if (src.isEmpty()) { b->setProperty("i18nSource", b->text()); translateText(b, "text", "i18nSource"); }
        else b->setText(t(src));
    } else if (auto* g = qobject_cast<QGroupBox*>(root)) {
        const QString src = g->property("i18nSource").toString();
        if (src.isEmpty()) { g->setProperty("i18nSource", g->title()); translateText(g, "title", "i18nSource"); }
        else g->setTitle(t(src));
    } else if (auto* e = qobject_cast<QLineEdit*>(root)) {
        QString src = e->property("i18nSource").toString();
        if (src.isEmpty()) {
            src = e->placeholderText();
            e->setProperty("i18nSource", src);
        }
        if (!src.isEmpty()) e->setPlaceholderText(t(src));
    } else if (auto* tabs = qobject_cast<QTabWidget*>(root)) {
        for (int i = 0; i < tabs->count(); ++i) {
            QString src = tabs->tabBar()->tabData(i).toString();
            if (src.isEmpty()) { src = tabs->tabText(i); tabs->tabBar()->setTabData(i, src); }
            tabs->setTabText(i, t(src));
        }
    } else if (auto* combo = qobject_cast<QComboBox*>(root)) {
        for (int i = 0; i < combo->count(); ++i) {
            QString src = combo->itemData(i, Qt::UserRole + 10).toString();
            if (src.isEmpty()) { src = combo->itemText(i); combo->setItemData(i, src, Qt::UserRole + 10); }
            combo->setItemText(i, t(src));
        }
    } else if (auto* list = qobject_cast<QListWidget*>(root)) {
        for (int i = 0; i < list->count(); ++i) {
            auto* item = list->item(i);
            QString src = item->data(Qt::UserRole + 10).toString();
            if (src.isEmpty()) { src = item->text(); item->setData(Qt::UserRole + 10, src); }
            item->setText(t(src));
        }
    } else if (auto* table = qobject_cast<QTableWidget*>(root)) {
        for (int c = 0; c < table->columnCount(); ++c)
            if (auto* item = table->horizontalHeaderItem(c)) {
                QString src = item->data(Qt::UserRole + 10).toString();
                if (src.isEmpty()) { src = item->text(); item->setData(Qt::UserRole + 10, src); }
                item->setText(t(src));
            }
    }

    for (QObject* child : root->children())
        if (auto* w = qobject_cast<QWidget*>(child)) apply(w);
}

void I18n::retranslateAll()
{
    for (QWidget* w : QApplication::topLevelWidgets()) I18n::instance().apply(w);
}
