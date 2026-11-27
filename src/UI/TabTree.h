#pragma once

#include <cstddef>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Modo {

// Identity-based relationships survive changes to tab indices. The owner removes
// a tab before destroying it or transferring it to another window.
template<typename T>
class TabTree {
public:
    T parent(T tab) const
    {
        auto it = m_parents.find(tab);
        return it == m_parents.end() ? T {} : it->second;
    }

    bool is_descendant(T tab, T ancestor) const
    {
        for (auto current = parent(tab); current != T {}; current = parent(current)) {
            if (current == ancestor)
                return true;
        }
        return false;
    }

    bool set_parent(T tab, T new_parent)
    {
        if (tab == T {} || tab == new_parent || (new_parent != T {} && is_descendant(new_parent, tab)))
            return false;
        auto old_parent = parent(tab);
        if (old_parent == new_parent)
            return true;
        if (old_parent != T {} && --m_child_counts.at(old_parent) == 0)
            m_child_counts.erase(old_parent);
        if (new_parent == T {})
            m_parents.erase(tab);
        else {
            m_parents[tab] = new_parent;
            ++m_child_counts[new_parent];
        }
        return true;
    }

    bool has_children(T tab) const
    {
        return m_child_counts.contains(tab);
    }

    bool collapsed(T tab) const { return m_collapsed.contains(tab); }
    void set_collapsed(T tab, bool collapsed)
    {
        if (collapsed)
            m_collapsed.insert(tab);
        else
            m_collapsed.erase(tab);
    }

    bool visible(T tab) const
    {
        for (auto current = parent(tab); current != T {}; current = parent(current)) {
            if (collapsed(current))
                return false;
        }
        return true;
    }

    int depth(T tab) const
    {
        int depth = 0;
        for (auto current = parent(tab); current != T {}; current = parent(current))
            ++depth;
        return depth;
    }

    bool reveal(T tab)
    {
        bool changed = false;
        for (auto current = parent(tab); current != T {}; current = parent(current))
            changed |= m_collapsed.erase(current) != 0;
        return changed;
    }

    void replace(T old_tab, T new_tab)
    {
        set_parent(new_tab, parent(old_tab));
        for (auto& entry : m_parents) {
            if (entry.second == old_tab)
                entry.second = new_tab;
        }
        if (auto children = m_child_counts.extract(old_tab); !children.empty()) {
            children.key() = new_tab;
            m_child_counts.insert(std::move(children));
        }
        if (m_collapsed.erase(old_tab))
            m_collapsed.insert(new_tab);
        set_parent(old_tab, T {});
    }

    void remove(T tab)
    {
        auto new_parent = parent(tab);
        std::vector<T> children;
        for (auto const& entry : m_parents) {
            if (entry.second == tab)
                children.push_back(entry.first);
        }
        for (auto child : children)
            set_parent(child, new_parent);
        set_parent(tab, T {});
        m_collapsed.erase(tab);
    }

    // Preserve the current order of siblings while gathering each subtree.
    std::vector<T> preorder(std::vector<T> const& tabs) const
    {
        std::unordered_set<T> present(tabs.begin(), tabs.end());
        std::unordered_map<T, std::vector<T>> children;
        for (auto tab : tabs) {
            auto owner = parent(tab);
            children[present.contains(owner) ? owner : T {}].push_back(tab);
        }
        std::vector<T> result;
        std::vector<T> pending;
        auto append_children = [&](T owner) {
            auto const& siblings = children[owner];
            pending.insert(pending.end(), siblings.rbegin(), siblings.rend());
        };
        append_children(T {});
        while (!pending.empty()) {
            auto tab = pending.back();
            pending.pop_back();
            result.push_back(tab);
            append_children(tab);
        }
        return result;
    }

private:
    std::unordered_map<T, T> m_parents;
    std::unordered_map<T, std::size_t> m_child_counts;
    std::unordered_set<T> m_collapsed;
};

}
