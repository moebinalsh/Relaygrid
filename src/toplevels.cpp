#include "ext-foreign-toplevel-list-v1-client.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <memory>
#include <vector>
#include <wayland-client.h>

namespace {
struct Toplevel {
    ext_foreign_toplevel_handle_v1 *handle;
    QString title;
    QString appId;
    QString identifier;
    bool ready = false;
    bool closed = false;
};

struct State {
    ext_foreign_toplevel_list_v1 *list = nullptr;
    std::vector<std::unique_ptr<Toplevel>> windows;
};

const ext_foreign_toplevel_handle_v1_listener handleListener{
    [](void *data, auto *) { static_cast<Toplevel *>(data)->closed = true; },
    [](void *data, auto *) { static_cast<Toplevel *>(data)->ready = true; },
    [](void *data, auto *, const char *value) { static_cast<Toplevel *>(data)->title = QString::fromUtf8(value); },
    [](void *data, auto *, const char *value) { static_cast<Toplevel *>(data)->appId = QString::fromUtf8(value); },
    [](void *data, auto *, const char *value) { static_cast<Toplevel *>(data)->identifier = QString::fromUtf8(value); }
};

const ext_foreign_toplevel_list_v1_listener listListener{
    [](void *data, auto *, auto *handle) {
        auto &state = *static_cast<State *>(data);
        auto entry = std::make_unique<Toplevel>();
        entry->handle = handle;
        ext_foreign_toplevel_handle_v1_add_listener(handle, &handleListener, entry.get());
        state.windows.push_back(std::move(entry));
    },
    [](void *, auto *) {}
};

const wl_registry_listener registryListener{
    [](void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t) {
        auto &state = *static_cast<State *>(data);
        if (QByteArrayView(interface) != "ext_foreign_toplevel_list_v1")
            return;
        state.list = static_cast<ext_foreign_toplevel_list_v1 *>(
            wl_registry_bind(registry, name, &ext_foreign_toplevel_list_v1_interface, 1));
        ext_foreign_toplevel_list_v1_add_listener(state.list, &listListener, &state);
    },
    [](void *, wl_registry *, uint32_t) {}
};
}

int printWaylandToplevels()
{
    auto *display = wl_display_connect(nullptr);
    if (!display)
        return 1;
    State state;
    auto *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registryListener, &state);
    const bool ok = wl_display_roundtrip(display) >= 0 && state.list
        && wl_display_roundtrip(display) >= 0 && wl_display_roundtrip(display) >= 0;
    QJsonArray windows;
    for (const auto &entry : state.windows) {
        if (entry->ready && !entry->closed && !entry->identifier.isEmpty())
            windows.append(QJsonObject{{"title", entry->title}, {"appId", entry->appId},
                                       {"identifier", entry->identifier}});
        ext_foreign_toplevel_handle_v1_destroy(entry->handle);
    }
    if (state.list)
        ext_foreign_toplevel_list_v1_destroy(state.list);
    wl_registry_destroy(registry);
    wl_display_disconnect(display);
    if (!ok)
        return 1;
    QFile output;
    if (!output.open(stdout, QIODevice::WriteOnly))
        return 1;
    output.write(QJsonDocument(windows).toJson(QJsonDocument::Compact));
    return 0;
}
