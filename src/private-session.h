#pragma once

#include <QStringList>

QStringList privateCodexArguments(const QString &runtimeDirectory, const QString &model = {});
int runPrivateCodex(const QString &program, const QString &model = {});

QString privateRuntimeDirectory();
