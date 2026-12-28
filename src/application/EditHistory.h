#pragma once
#include <optional>
#include <utility>

namespace pt {
// 旧板存操作差异，独立画板存隐式共享快照；仅成功提交或回放才能移动历史游标。
template<class Container>
class EditHistory final {
    using Index=typename Container::size_type;
    using Entry=typename Container::value_type;
public:
    Index position() const { return m_position; }
    bool canUndo() const { return m_position>0; }
    bool canRedo() const { return m_position<m_entries.size(); }
    bool dirty() const { return !m_saved || *m_saved!=m_position; }
    void markSaved() { m_saved=m_position; }
    const Entry& at(Index index) const { return m_entries.at(index); }
    const Entry& previous() const { return at(m_position-1); }
    const Entry& next() const { return at(m_position); }
    Entry& last() { return m_entries.back(); }
    void reset() {
        Container{}.swap(m_entries);
        m_position=0;
        markSaved();
    }
    void commit(Entry entry,Index limit=0) {
        if (m_saved && *m_saved>m_position) m_saved.reset();
        m_entries.resize(m_position);
        if (limit && m_position==limit) {
            m_entries.erase(m_entries.begin());
            --m_position;
            if (m_saved && !*m_saved) m_saved.reset();
            else if (m_saved) --*m_saved;
        }
        m_entries.push_back(std::move(entry));
        ++m_position;
    }
    template<class Replay> bool undo(Replay replay) {
        if (!canUndo() || !replay(previous())) return false;
        --m_position;
        return true;
    }
    template<class Replay> bool redo(Replay replay) {
        if (!canRedo() || !replay(next())) return false;
        ++m_position;
        return true;
    }
private:
    Container m_entries;
    Index m_position=0;
    std::optional<Index> m_saved=0;
};
}
