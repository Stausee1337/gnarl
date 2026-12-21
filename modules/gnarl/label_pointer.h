#ifndef GNARL_LABEL_POINTER_H_
#define GNARL_LABEL_POINTER_H_

#include <utility>
#include <vector>

#include "basic/assertions.h"
#include "gnarl/label.h"

namespace gnarl {

template <typename T>
class LabelPointer final {
public:
    LabelPointer() = default;
    LabelPointer(Label label) : m_label(std::move(label)) {}

    const Label& label() const { return m_label; }

    T* ptr() { return m_ptr; }
    const T* ptr() const { return m_ptr; }

    bool initialized() const { return m_ptr != nullptr; }

    void initialize(T* ptr) {
        DCHECK(ptr != nullptr);
        DCHECK(m_ptr == nullptr);
        m_ptr = ptr;
    }

private:
    T* m_ptr = nullptr;
    Label m_label;
};

template <typename T>
class UniqueLabelList final {
public:
    using container_type = std::vector<LabelPointer<T>>;
    using iterator = typename container_type::iterator;
    using const_iterator = typename container_type::const_iterator;

    bool empty() const { return m_labels.empty(); }
    size_t size() const { return m_labels.size(); }

    LabelPointer<T>& operator[](size_t index) { return m_labels[index]; }
    const LabelPointer<T>& operator[](size_t index) const { return m_labels[index]; }

    iterator begin() { return m_labels.begin(); }
    iterator end() { return m_labels.end(); }
    const_iterator begin() const { return m_labels.begin(); }
    const_iterator end() const { return m_labels.end(); }

    bool contains(const Label& label) const {
        for (const LabelPointer<T>& existing : m_labels) {
            if (existing.label().same_identity(label))
                return true;
        }
        return false;
    }

    void push_back(LabelPointer<T>&& label) {
        m_labels.push_back(std::move(label));
    }

private:
    container_type m_labels;
};

}

#endif // GNARL_LABEL_POINTER_H_
