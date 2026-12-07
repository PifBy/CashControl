#ifndef CACHE_H
#define CACHE_H

#include <QHash>
#include <utility>

// Невеликий кеш ключ -> значення, щоб не перераховувати одне й те саме щоразу
// (наприклад, іконки категорій). При переповненні просто скидається.
template <typename Key, typename Value>
class ValueCache
{
private:
    QHash<Key, Value> m_entries;
    qsizetype m_maxSize;

public:
    explicit ValueCache(qsizetype maxSize = 256)
        : m_maxSize(maxSize) {}

    bool contains(const Key& key) const
    {
        return m_entries.contains(key);
    }

    Value value(const Key& key, const Value& defaultValue = Value()) const
    {
        return m_entries.value(key, defaultValue);
    }

    void insert(const Key& key, const Value& value)
    {
        if (m_maxSize > 0 && m_entries.size() >= m_maxSize && !m_entries.contains(key)) {
            m_entries.clear();
        }
        m_entries.insert(key, value);
    }

    template <typename Factory>
    Value getOrCompute(const Key& key, Factory&& factory)
    {
        const auto it = m_entries.constFind(key);
        if (it != m_entries.constEnd()) {
            return it.value();
        }

        Value computed = std::forward<Factory>(factory)();
        insert(key, computed);
        return computed;
    }

    void clear()
    {
        m_entries.clear();
    }

    qsizetype size() const
    {
        return m_entries.size();
    }

    bool isEmpty() const
    {
        return m_entries.isEmpty();
    }
};

#endif // CACHE_H
