#ifndef GNARL_LABEL_POINTER_H_
#define GNARL_LABEL_POINTER_H_

#include "gnarl/label.h"

namespace gnarl {

template <typename T>
class LabelPointer final {
public:
    LabelPointer() = default;
    LabelPointer(Label label) : m_label(label) {}

private:
    T* m_ptr = nullptr;
    Label m_label;
};

}

#endif // GNARL_LABEL_POINTER_H_
