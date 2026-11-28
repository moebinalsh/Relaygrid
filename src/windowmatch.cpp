#include "windowmatch.h"

QString uniqueToplevel(const QJsonObject &client, const QJsonArray &windows)
{
    // Hyprland exposes the same stable ID in clients JSON and the Wayland list.
    const auto stableId = client.value("stableId").toString();
    if (!stableId.isEmpty()) {
        for (const auto &entry : windows) {
            if (entry.toObject().value("identifier").toString() == stableId)
                return stableId;
        }
        return {};
    }

    const auto title = client.value("title").toString();
    const auto appId = client.value("class").toString().toCaseFolded();
    const auto initialId = client.value("initialClass").toString().toCaseFolded();
    if (title.isEmpty() || (appId.isEmpty() && initialId.isEmpty()))
        return {};
    QString match;
    for (const auto &entry : windows) {
        const auto window = entry.toObject();
        const auto candidateId = window.value("appId").toString().toCaseFolded();
        const auto identifier = window.value("identifier").toString();
        if (window.value("title").toString() != title || candidateId.isEmpty()
                || (candidateId != appId && candidateId != initialId) || identifier.isEmpty())
            continue;
        if (!match.isEmpty())
            return {};
        match = identifier;
    }
    return match;
}
