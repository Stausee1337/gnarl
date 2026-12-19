#ifndef GNARL_LABEL_POINTER_H_
#define GNARL_LABEL_POINTER_H_

#include "basic/assertions.h"
#include "gnarl/label.h"

namespace gnarl {

template <typename T>
class LabelPointer final {
public:
    LabelPointer() = default;
    LabelPointer(Label label) : m_label(label) {}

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

}

#endif // GNARL_LABEL_POINTER_H_
