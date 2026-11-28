#pragma once

#include <QStringList>

QStringList privateCodexArguments(const QString &runtimeDirectory);
int runPrivateCodex(const QString &program);

QString privateRuntimeDirectory();
