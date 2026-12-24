#pragma once
#include <QList>
#include <QRect>
#include <QScreen>
#include <QString>
#include <qt_windows.h>

struct DisplayInfo {
    QString device;
    QRect area;
    bool primary = false;
    HMONITOR handle = nullptr;

    static QList<DisplayInfo> all();
    static DisplayInfo resolve(const QString& device);
    static QScreen* screen(HMONITOR monitor);
};
