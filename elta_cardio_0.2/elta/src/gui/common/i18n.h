#pragma once
#include <QtWidgets>
#include <QtCore>

class I18n
{
public:
    enum class Lang { Ru, En };
    static I18n& instance();
    Lang lang() const { return m_lang; }
    void setLang(Lang lang);
    QString t(const QString& source) const;
    void apply(QWidget* root);
    static void retranslateAll();
private:
    I18n();
    Lang m_lang = Lang::Ru;
    QHash<QString, QString> m_dict;
};
