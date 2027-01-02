#pragma once
#include "txvr_pad_labels.h"
namespace txvr::hints {
// The Sony driver may expose Touch bindings. Explicit Index profiles
// still name real Index buttons, even with a PS VR2 headset.
inline Family physicalFamily(std::string_view path,bool sonyHeadset) noexcept {
    const auto family=identify(path);
    return sonyHeadset && family==Family::Touch ? Family::Sense : family;
}
// Compact physical labels for actions that accept either face button.
inline const wchar_t* facePair(Family family,bool right,bool pl) noexcept {
    switch(family) {
        case Family::Sense:
            if(!pl)return right?L"Cross/Circle":L"Square/Triangle";
            return right?L"\u2715/\u25cb":L"\u25a1/\u25b3";
        case Family::Touch:return right?L"A/B":L"X/Y";
        case Family::Index:return right?L"R A/B":L"L A/B";
        default:return pl?(right?L"prawe":L"lewe"):(right?L"right":L"left");
    }
}
}
