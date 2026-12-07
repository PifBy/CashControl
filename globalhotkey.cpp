#include "globalhotkey.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace {
constexpr int kHotkeyId = 0x4343; // "CC"
}

class GlobalHotkey::Filter : public QAbstractNativeEventFilter
{
public:
    explicit Filter(GlobalHotkey* owner) : m_owner(owner) {}

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr*) override
    {
        if (eventType == "windows_generic_MSG") {
            const MSG* msg = static_cast<const MSG*>(message);
            if (msg->message == WM_HOTKEY && int(msg->wParam) == kHotkeyId) {
                emit m_owner->activated();
                return true;
            }
        }
        return false;
    }

private:
    GlobalHotkey* m_owner;
};

GlobalHotkey::GlobalHotkey(QObject* parent) : QObject(parent)
{
    // Клавіші вже може займати інша програма - тоді просто працює Ctrl+N у вікні
    m_registered = RegisterHotKey(nullptr, kHotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'N');

    if (m_registered) {
        m_filter = new Filter(this);
        QCoreApplication::instance()->installNativeEventFilter(m_filter);
    }
}

GlobalHotkey::~GlobalHotkey()
{
    if (m_registered) {
        UnregisterHotKey(nullptr, kHotkeyId);
        QCoreApplication::instance()->removeNativeEventFilter(m_filter);
        delete m_filter;
    }
}

#else // не Windows

class GlobalHotkey::Filter {};

GlobalHotkey::GlobalHotkey(QObject* parent) : QObject(parent) {}
GlobalHotkey::~GlobalHotkey() = default;

#endif
