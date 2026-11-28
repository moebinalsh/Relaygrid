#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

QString uniqueToplevel(const QJsonObject &client, const QJsonArray &windows);
