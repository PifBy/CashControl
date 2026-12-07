#ifndef GLOBALHOTKEY_H
#define GLOBALHOTKEY_H

#include <QObject>

// Глобальна гаряча клавіша Ctrl+Alt+N: відкриває «Нова операція» з будь-якого
// місця системи, поки програма запущена (навіть згорнута).
// Працює у Windows; на інших системах registered() == false, а швидке
// додавання доступне лише всередині програми (Ctrl+N).
class GlobalHotkey : public QObject
{
    Q_OBJECT

public:
    explicit GlobalHotkey(QObject* parent = nullptr);
    ~GlobalHotkey() override;

    bool registered() const { return m_registered; }
    static QString description() { return QStringLiteral("Ctrl+Alt+N"); }

signals:
    void activated();

private:
    bool m_registered = false;
    class Filter;
    Filter* m_filter = nullptr;
};

#endif // GLOBALHOTKEY_H
