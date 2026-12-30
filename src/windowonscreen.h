#ifndef WINDOWONSCREEN_H
#define WINDOWONSCREEN_H

#include <QRect>

// Where a window saved at another start opens: at the same place, moved and made smaller only as much as is needed to
// have all of it, with its title bar, on the screen. window is without the frame, titleHeight is above it, screen is
// the free part of the screen (QScreen::availableGeometry()).
inline QRect windowOnScreen(const QRect &window, int titleHeight, const QRect &screen) {
    const QRect space = screen.adjusted(0, titleHeight, 0, 0);
    const QSize size = window.size().expandedTo(QSize(320, 240)).boundedTo(space.size());
    return QRect(QPoint(qBound(space.left(), window.left(), space.right() + 1 - size.width()),
                        qBound(space.top(), window.top(), space.bottom() + 1 - size.height())),
                 size);
}

#endif // WINDOWONSCREEN_H
