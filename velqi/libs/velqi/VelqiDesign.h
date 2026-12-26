#pragma once
#include <QEasingCurve>
namespace Velqi::Design {
constexpr int gap=8, inset=16, gutter=24;
constexpr int controlRadius=8, panelRadius=16, indicator=20;
constexpr int feedback=110, transition=150;
constexpr auto easing=QEasingCurve::OutCubic;
}
