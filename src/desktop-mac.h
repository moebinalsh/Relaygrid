#pragma once

#include <QImage>
#include <QJsonArray>
#include <QString>

QJsonArray macDesktopWindows();
bool macCaptureAllowed();
bool macRequestCaptureAccess();
bool macReduceMotion();
QImage macCaptureWindow(quint32 windowId, int owner, QString &error);
bool macActivateTerminal(int owner);
