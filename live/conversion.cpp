#include "conversion.hpp"

#include <obs-frontend-api.h>
#include <QFileInfo>
#include <QUuid>
#include <cstring>
#include <map>
#include <utility>

namespace image_manager {
namespace {
using Data = std::unique_ptr<obs_data_t, decltype(&obs_data_release)>;
using Array = std::unique_ptr<obs_data_array_t, decltype(&obs_data_array_release)>;

QByteArray temporaryName()
{
    return QByteArrayLiteral("__sj_image_") + QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
}

struct SceneItems {
    obs_scene_t *scene;
    std::vector<obs_sceneitem_t *> items;
};

std::vector<SceneItems> findItems(obs_source_t *source)
{
    struct Search {
        obs_source_t *source;
        std::vector<SceneItems> scenes;
    } search{source, {}};
    obs_enum_all_sources([](void *opaque, obs_source_t *candidate) {
        auto &state = *static_cast<Search *>(opaque);
        auto *scene = obs_group_or_scene_from_source(candidate);
        if (!scene || obs_source_removed(candidate))
            return true;

        struct Matches {
            obs_source_t *source;
            SceneItems result;
        } matches{state.source, {scene, {}}};
        obs_scene_enum_items(scene, [](obs_scene_t *, obs_sceneitem_t *item, void *data) {
            auto &match = *static_cast<Matches *>(data);
            if (obs_sceneitem_get_source(item) == match.source)
                match.result.items.push_back(item);
            return true;
        }, &matches);
        if (!matches.result.items.empty())
            state.scenes.push_back(std::move(matches.result));
        return true;
    }, &search);
    return search.scenes;
}

struct Item {
    Array saved{obs_data_array_create(), obs_data_array_release};
    int64_t id;
    int order;
    bool selected;

    explicit Item(obs_sceneitem_t *item)
        : id(obs_sceneitem_get_id(item)),
          order(obs_sceneitem_get_order_position(item)),
          selected(obs_sceneitem_selected(item))
    {
        obs_sceneitem_save(item, saved.get());
    }

    bool insert(obs_scene_t *scene, obs_source_t *source) const
    {
        Data data{obs_data_array_item(saved.get(), 0), obs_data_release};
        obs_data_set_string(data.get(), "name", obs_source_get_name(source));
        obs_data_set_string(data.get(), "source_uuid", obs_source_get_uuid(source));
        obs_sceneitems_add(scene, saved.get());
        auto *item = obs_scene_find_sceneitem_by_id(scene, id);
        if (!item || obs_sceneitem_get_source(item) != source)
            return false;
        obs_sceneitem_set_order_position(item, order);
        obs_sceneitem_select(item, selected);
        return true;
    }
};

struct SceneChange {
    obs_scene_t *scene;
    std::vector<Item> items;
    Data hotkeys;
};

std::size_t replaceSceneItems(const SceneChange &change, obs_source_t *target)
{
    std::size_t inserted = 0;
    // Exclude rendering between remove/add. Each scene API manages its own locks and hotkeys.
    obs_enter_graphics();
    for (const auto &entry : change.items) {
        auto *old = obs_scene_find_sceneitem_by_id(change.scene, entry.id);
        if (!old)
            break;
        obs_sceneitem_remove(old);
        if (!entry.insert(change.scene, target))
            break;
        ++inserted;
    }
    obs_leave_graphics();
    obs_hotkeys_load_source(obs_scene_get_source(change.scene), change.hotkeys.get());
    return inserted;
}

void restoreSceneItems(const SceneChange &scene, obs_source_t *original, std::size_t count)
{
    obs_enter_graphics();
    for (std::size_t i = 0; i < count; ++i) {
        const auto &entry = scene.items[i];
        auto *current = obs_scene_find_sceneitem_by_id(scene.scene, entry.id);
        if (current && obs_sceneitem_get_source(current) == original)
            continue;
        if (current)
            obs_sceneitem_remove(current);
        if (!entry.insert(scene.scene, original))
            blog(LOG_ERROR, "[Sunjoo Image Source Manager] Could not restore scene item %lld",
                 static_cast<long long>(entry.id));
    }
    obs_leave_graphics();
    obs_hotkeys_load_source(obs_scene_get_source(scene.scene), scene.hotkeys.get());
}
} // namespace

const char *typeId(Kind kind)
{
    return kind == Kind::Async ? "xObsAsyncImageSource" : "image_source";
}

Kind opposite(Kind kind)
{
    return kind == Kind::Async ? Kind::Standard : Kind::Async;
}

std::vector<Image> imagesInCollection()
{
    std::map<QByteArray, Image> found;
    obs_enum_all_sources([](void *data, obs_source_t *source) {
        auto *scene = obs_group_or_scene_from_source(source);
        if (!scene || obs_source_removed(source))
            return true;
        obs_scene_enum_items(scene, [](obs_scene_t *, obs_sceneitem_t *item, void *opaque) {
            auto *child = obs_sceneitem_get_source(item);
            if (obs_source_removed(child))
                return true;
            const char *id = obs_source_get_unversioned_id(child);
            if (!id)
                return true;
            bool asAsync = std::strcmp(id, typeId(Kind::Async)) == 0;
            if (!asAsync && std::strcmp(id, typeId(Kind::Standard)) != 0)
                return true;
            auto &result = *static_cast<std::map<QByteArray, Image> *>(opaque);
            QByteArray uuid{obs_source_get_uuid(child)};
            auto [entry, added] = result.try_emplace(uuid);
            if (added) {
                Data settings{obs_source_get_settings(child), obs_data_release};
                entry->second = {uuid, QString::fromUtf8(obs_source_get_name(child)),
                    QString::fromUtf8(obs_data_get_string(settings.get(), "file")),
                    asAsync ? Kind::Async : Kind::Standard, 0};
            }
            ++entry->second.uses;
            return true;
        }, data);
        return true;
    }, &found);
    std::vector<Image> images;
    images.reserve(found.size());
    for (auto &entry : found)
        images.push_back(std::move(entry.second));
    return images;
}

Conversion::Conversion(const Image &image, Kind target)
{
    original.reset(obs_get_source_by_uuid(image.uuid.constData()));
    if (!original || obs_source_removed(original.get()) ||
        std::strcmp(obs_source_get_unversioned_id(original.get()), typeId(image.kind)) != 0) {
        error = QStringLiteral("이미지 소스가 바뀌었습니다.");
        return;
    }
    if (obs_source_load_state(typeId(target)) != OBS_MODULE_ENABLED) {
        error = QStringLiteral("대상 이미지 소스 플러그인을 불러오지 못했습니다.");
        return;
    }

    originalName = obs_source_get_name(original.get());
    Data serialized{obs_save_source(original.get()), obs_data_release};
    // Clone settings, filters and hotkeys instead of modifying the live data returned by OBS.
    originalConfiguration = obs_data_get_json(serialized.get());
    Data clone{obs_data_create_from_json(originalConfiguration.constData()), obs_data_release};
    if (!clone) {
        error = QStringLiteral("이미지 소스 설정을 복사하지 못했습니다.");
        return;
    }
    QByteArray name = temporaryName();
    obs_data_set_string(clone.get(), "name", name.constData());
    obs_data_erase(clone.get(), "uuid");
    obs_data_set_string(clone.get(), "id", typeId(target));
    obs_data_set_string(clone.get(), "versioned_id", typeId(target));
    Array filters{obs_data_get_array(clone.get(), "filters"), obs_data_array_release};
    for (std::size_t index = 0; index < obs_data_array_count(filters.get()); ++index) {
        Data filter{obs_data_array_item(filters.get(), index), obs_data_release};
        obs_data_erase(filter.get(), "uuid");
    }

    obs_frontend_defer_save_begin();
    savingDeferred = true;
    staged.reset(obs_load_source(clone.get()));
    if (!staged) {
        error = QStringLiteral("대상 이미지 소스를 만들지 못했습니다.");
        return;
    }
    obs_source_load2(staged.get());
    obs_source_inc_showing(staged.get());
    Data settings{obs_source_get_settings(original.get()), obs_data_release};
    auto path = QString::fromUtf8(obs_data_get_string(settings.get(), "file"));
    needsImage = obs_source_get_width(original.get()) > 0 || QFileInfo(path).isFile();
}

Conversion::~Conversion()
{
    if (staged) {
        obs_source_dec_showing(staged.get());
        if (!changed)
            obs_source_remove(staged.get());
        staged.reset();
    }
    if (savingDeferred)
        obs_frontend_defer_save_end();
    if (changed)
        obs_frontend_save();
}

bool Conversion::ready() const
{
    return staged && (!needsImage || (obs_source_get_width(staged.get()) > 0 &&
                                    obs_source_get_height(staged.get()) > 0));
}

QByteArray Conversion::commit()
{
    if (!ready() || obs_source_removed(original.get()) || obs_source_removed(staged.get()) ||
        originalName != obs_source_get_name(original.get())) {
        error = QStringLiteral("이미지 소스가 바뀌었습니다.");
        return {};
    }
    Data current{obs_save_source(original.get()), obs_data_release};
    if (originalConfiguration != obs_data_get_json(current.get())) {
        error = QStringLiteral("작업 중 이미지 설정이 변경되었습니다. 다시 시도하세요.");
        return {};
    }

    std::vector<SceneChange> scenes;
    for (const auto &entry : findItems(original.get())) {
        auto *sceneSource = obs_scene_get_source(entry.scene);
        SceneChange snapshot{entry.scene, {}, {obs_hotkeys_save_source(sceneSource), obs_data_release}};
        for (auto *item : entry.items)
            snapshot.items.emplace_back(item);
        scenes.push_back(std::move(snapshot));
    }
    if (scenes.empty()) {
        error = QStringLiteral("장면에서 이미지 참조를 찾을 수 없습니다.");
        return {};
    }

    for (std::size_t index = 0; index < scenes.size(); ++index) {
        const auto inserted = replaceSceneItems(scenes[index], staged.get());
        if (inserted != scenes[index].items.size()) {
            restoreSceneItems(scenes[index], original.get(), inserted + 1);
            while (index > 0) {
                --index;
                restoreSceneItems(scenes[index], original.get(), scenes[index].items.size());
            }
            error = QStringLiteral("장면 항목을 교체하지 못해 원래 소스로 되돌렸습니다.");
            return {};
        }
    }

    obs_source_set_name(original.get(), temporaryName().constData());
    obs_source_set_name(staged.get(), originalName.constData());
    obs_source_remove(original.get());
    changed = true;
    return obs_source_get_uuid(staged.get());
}

} // namespace image_manager
