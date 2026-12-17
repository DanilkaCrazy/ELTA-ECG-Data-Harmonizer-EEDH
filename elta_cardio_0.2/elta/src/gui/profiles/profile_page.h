#pragma once
#include <QtWidgets>
#include "gui/common/ui_kit.h"
#include "gui/common/icons.h"
#include "app/app_state.h"
#include "adapters/storage/profile_store.h"
#include <functional>

class ProfilePage : public QWidget
{
public:
    ProfilePage(QSharedPointer<AppState> state, std::function<void(int)> navigate, QWidget* parent = nullptr)
        : QWidget(parent), m_state(std::move(state)), m_navigate(std::move(navigate)),
          m_store(QCoreApplication::applicationDirPath())
    {
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(24, 20, 24, 20);
        root->setSpacing(14);
        auto* head = new QHBoxLayout;
        auto* left = new QVBoxLayout;
        left->addWidget(ui::label("Профили экспериментов", "title"));
        left->addWidget(ui::label("Наборы параметров обработки и контроля качества для серии экспериментов", "muted"));
        head->addLayout(left, 1);
        auto* add = new QPushButton(ico::make(ico::Kind::Add), "Новый профиль");
        m_del = new QPushButton(ico::make(ico::Kind::Delete), "Удалить профиль");
        m_apply = ui::primary("Применить профиль");
        connect(add, &QPushButton::clicked, this, &ProfilePage::addProfile);
        connect(m_del, &QPushButton::clicked, this, &ProfilePage::deleteProfile);
        connect(m_apply, &QPushButton::clicked, this, [this] {
            m_state->activeProfile = current();
            m_state->recentTasks.prepend("Профиль применён: " + m_state->activeProfile.name);
            m_navigate(4);
        });
        head->addWidget(add); head->addWidget(m_del); head->addWidget(m_apply);
        root->addLayout(head);

        auto* body = new QHBoxLayout;
        body->setSpacing(12);
        m_list = new QListWidget;
        m_list->setFixedWidth(260);
        connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) { showProfile(row); });
        body->addWidget(m_list);

        auto* form = ui::card();
        auto* f = qobject_cast<QVBoxLayout*>(form->layout());
        m_name = new QLineEdit;
        m_target = new QSpinBox; m_target->setRange(50, 2000);
        m_episode = new QDoubleSpinBox; m_episode->setRange(0, 3600); m_episode->setDecimals(1);
        m_qc = new QComboBox;
        m_qc->addItems({"RHYTHM_ANALYSIS", "BEAT_CLASSIFICATION", "MORPHOLOGY_ANALYSIS",
                        "TWELVE_LEAD_ANALYSIS", "GENERAL_ML_TRAINING"});
        f->addWidget(ui::label("Имя профиля"));
        f->addWidget(m_name);
        f->addWidget(ui::label("Целевая частота, Гц"));
        f->addWidget(m_target);
        f->addWidget(ui::label("Окно эпизода, с"));
        f->addWidget(m_episode);
        f->addWidget(ui::label("Профиль QC"));
        f->addWidget(m_qc);
        f->addWidget(ui::label("Отведения", "section"));
        m_leads = new QGridLayout;
        m_leadChecks.clear();
        const QStringList names{"I", "II", "III", "aVR", "aVL", "aVF", "V1", "V2", "V3", "V4", "V5", "V6"};
        for (int i = 0; i < names.size(); ++i) {
            auto* c = new QCheckBox(names[i]);
            c->setChecked(true);
            m_leadChecks << c;
            m_leads->addWidget(c, i / 6, i % 6);
        }
        f->addLayout(m_leads);
        f->addStretch();
        body->addWidget(form, 1);
        root->addLayout(body);

        m_state->profiles = m_store.load();
        if (m_state->profiles.isEmpty()) {
            Profile p; p.name = "RHYTHM_ANALYSIS"; p.targetFs = 250; p.episodeWindow = 10;
            p.leads = names;
            m_state->profiles << p;
            m_store.save(m_state->profiles);
        }
        reload();
    }

    void refresh() { reload(); }

private:
    void reload()
    {
        m_list->clear();
        for (const auto& p : m_state->profiles)
            m_list->addItem(p.name + " · " + QString::number(p.targetFs, 'f', 0) + " Гц");
        if (m_list->count()) m_list->setCurrentRow(0);
        else showProfile(-1);
    }

    Profile current() const
    {
        Profile p;
        const int row = m_list->currentRow();
        if (row >= 0 && row < m_state->profiles.size()) p = m_state->profiles[row];
        p.name = m_name->text();
        p.targetFs = m_target->value();
        p.episodeWindow = m_episode->value();
        p.qcProfile = m_qc->currentText();
        p.leads.clear();
        for (int i = 0; i < m_leadChecks.size(); ++i)
            if (m_leadChecks[i]->isChecked()) p.leads << m_leadChecks[i]->text();
        return p;
    }

    void showProfile(int row)
    {
        bool valid = row >= 0 && row < m_state->profiles.size();
        m_del->setEnabled(valid);
        m_apply->setEnabled(valid);
        if (!valid) return;
        const auto& p = m_state->profiles[row];
        m_name->setText(p.name);
        m_target->setValue(int(p.targetFs));
        m_episode->setValue(p.episodeWindow);
        m_qc->setCurrentText(p.qcProfile);
        for (auto* c : m_leadChecks) c->setChecked(p.leads.contains(c->text()));
    }

    void addProfile()
    {
        Profile p;
        p.name = "Профиль " + QString::number(m_state->profiles.size() + 1);
        p.targetFs = 250; p.episodeWindow = 10;
        for (auto* c : m_leadChecks) if (c->isChecked()) p.leads << c->text();
        m_state->profiles << p;
        m_store.save(m_state->profiles);
        reload();
        m_list->setCurrentRow(m_state->profiles.size() - 1);
    }

    void deleteProfile()
    {
        const int row = m_list->currentRow();
        if (row < 0 || row >= m_state->profiles.size()) return;
        if (QMessageBox::question(this, "Удалить профиль", "Удалить выбранный профиль?") != QMessageBox::Yes) return;
        m_state->profiles.remove(row);
        m_store.save(m_state->profiles);
        reload();
    }

    QSharedPointer<AppState> m_state;
    std::function<void(int)> m_navigate;
    JsonProfileStore m_store;
    QListWidget* m_list;
    QLineEdit* m_name;
    QSpinBox* m_target;
    QDoubleSpinBox* m_episode;
    QComboBox* m_qc;
    QGridLayout* m_leads;
    QVector<QCheckBox*> m_leadChecks;
    QPushButton *m_del, *m_apply;
};
