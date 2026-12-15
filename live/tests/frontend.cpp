#include <obs-frontend-api.h>
#include <obs-module.h>
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QUuid>
#include <cmath>
#include <cstring>
#include <memory>

OBS_DECLARE_MODULE()

namespace {
using Source = std::unique_ptr<obs_source_t, decltype(&obs_source_release)>;
const char *sharedName = "QA 공유 이미지";
const char *onlyName = "QA 단독 이미지";
const char *standard = "image_source";
const char *async = "xObsAsyncImageSource";

struct Find {
    obs_scene_t *scene;
    int64_t id;
};

struct Test {
    QTimer *timer = nullptr;
    QDialog *dialog = nullptr;
    Find sceneItem{}, groupItem{}, secondItem{};
    QString path;
    int step = 0;
    int ticks = 0;
} test;

void result(const QString &message)
{
    if (test.timer)
        test.timer->stop();
    QFile file(QDir(qEnvironmentVariable("SJ_IMAGE_TEST")).filePath(QStringLiteral("result.txt")));
    if (file.open(QIODevice::WriteOnly))
        file.write(message.toUtf8());
    blog(LOG_INFO, "[ImageManager Test] %s", qPrintable(message));
    QTimer::singleShot(250, qApp, [] {
        static_cast<QWidget *>(obs_frontend_get_main_window())->close();
    });
}

bool require(bool condition, const char *message)
{
    if (!condition)
        result(QStringLiteral("FAIL: ") + QString::fromUtf8(message));
    return condition;
}

bool kind(const char *name, const char *id)
{
    Source source{obs_get_source_by_name(name), obs_source_release};
    return source && std::strcmp(obs_source_get_unversioned_id(source.get()), id) == 0;
}

bool click(const char *name)
{
    auto *button = test.dialog->findChild<QPushButton *>(QString::fromUtf8(name));
    if (!require(button && button->isEnabled(), name))
        return false;
    button->click();
    return true;
}

bool selectShared()
{
    auto *table = test.dialog->findChild<QTableWidget *>(QStringLiteral("sourceTable"));
    for (int i = 0; i < table->rowCount(); ++i) {
        if (table->item(i, 0)->text() == QString::fromUtf8(sharedName)) {
            table->selectRow(i);
            return true;
        }
    }
    return require(false, "Shared source listed in manager");
}

bool rendersExpectedPixel(obs_source_t *source)
{
    obs_enter_graphics();
    auto *render = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    auto *readback = gs_stagesurface_create(48, 36, GS_RGBA);
    bool matches = false;
    if (render && readback && gs_texrender_begin(render, 48, 36)) {
        vec4 clear{};
        gs_clear(GS_CLEAR_COLOR, &clear, 0, 0);
        gs_ortho(0, 48, 0, 36, -100, 100);
        gs_blend_state_push();
        gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
        obs_source_video_render(source);
        gs_blend_state_pop();
        gs_texrender_end(render);
        gs_stage_texture(readback, gs_texrender_get_texture(render));
        uint8_t *pixels = nullptr;
        uint32_t stride = 0;
        if (gs_stagesurface_map(readback, &pixels, &stride)) {
            const auto *pixel = pixels + 18 * stride + 24 * 4;
            matches = pixel[0] == 210 && pixel[1] == 40 && pixel[2] == 90 && pixel[3] == 255;
            gs_stagesurface_unmap(readback);
        }
    }
    if (readback)
        gs_stagesurface_destroy(readback);
    if (render)
        gs_texrender_destroy(render);
    obs_leave_graphics();
    return matches;
}

bool sharedDetails()
{
    Source shared{obs_get_source_by_name(sharedName), obs_source_release};
    auto *placed = obs_scene_find_sceneitem_by_id(test.sceneItem.scene, test.sceneItem.id);
    auto *nested = obs_scene_find_sceneitem_by_id(test.groupItem.scene, test.groupItem.id);
    auto *referenced = obs_scene_find_sceneitem_by_id(test.secondItem.scene, test.secondItem.id);
    if (!require(placed && nested && referenced && shared, "All original scene item IDs retained"))
        return false;
    if (!require(obs_sceneitem_get_source(placed) == shared.get() &&
        obs_sceneitem_get_source(nested) == shared.get() && obs_sceneitem_get_source(referenced) == shared.get(),
        "Scene and group references share a single replacement"))
        return false;
    obs_sceneitem_crop crop{};
    vec2 position{};
    obs_sceneitem_get_crop(placed, &crop);
    obs_sceneitem_get_pos(placed, &position);
    if (!require(crop.left == 3 && crop.top == 1 && obs_sceneitem_locked(placed) &&
        std::abs(position.x - 21.5f) < 0.01f && position.y == 34 &&
        obs_sceneitem_get_order_position(placed) == 0 && !obs_sceneitem_visible(referenced),
        "Transform, crop, lock, visibility and layering retained"))
        return false;

    Source filter{obs_source_get_filter_by_name(shared.get(), "QA Color"), obs_source_release};
    if (!require(filter && !obs_source_enabled(filter.get()), "Source filter retained"))
        return false;
    std::unique_ptr<obs_data_t, decltype(&obs_data_release)> settings{
        obs_source_get_settings(shared.get()), obs_data_release};
    return require(QString::fromUtf8(obs_data_get_string(settings.get(), "file")) == test.path &&
        obs_source_get_width(shared.get()) == 48 && obs_source_get_height(shared.get()) == 36 &&
        rendersExpectedPixel(shared.get()), "Korean path and actual rendered pixel retained");
}

void verify()
{
    auto *status = test.dialog->findChild<QLabel *>(QStringLiteral("conversionStatus"));
    const auto summary = status->text();
    if (++test.ticks > 600) {
        result(QStringLiteral("FAIL: timed out at %1, %2").arg(test.step).arg(summary));
        return;
    }
    if (summary.contains(QStringLiteral("실패"))) {
        result(QStringLiteral("FAIL: ") + summary);
        return;
    }
    if (!summary.contains(QStringLiteral("변환했습니다.")) &&
        !summary.contains(QStringLiteral("되돌렸습니다.")))
        return;
    test.ticks = 0;
    switch (test.step++) {
    case 0:
        if (require(kind(sharedName, async) && kind(onlyName, standard), "Individual conversion") &&
            sharedDetails())
            click("convertAllAsync");
        break;
    case 1:
        if (require(kind(sharedName, async) && kind(onlyName, async), "Batch conversion") &&
            sharedDetails())
            click("undoConversion");
        break;
    case 2:
        if (require(kind(sharedName, async) && kind(onlyName, standard), "Undo last action") &&
            sharedDetails())
            click("convertAllStandard");
        break;
    case 3:
        if (require(kind(sharedName, standard) && kind(onlyName, standard), "Batch reversal") &&
            sharedDetails())
            click("convertAllAsync");
        break;
    case 4:
        if (require(kind(sharedName, async) && kind(onlyName, async), "Repeated batch conversion") &&
            sharedDetails() && selectShared())
            click("convertSelectedStandard");
        break;
    case 5:
        if (require(kind(sharedName, standard) && kind(onlyName, async), "Individual reversal") &&
            sharedDetails()) {
            obs_frontend_save();
            test.dialog->grab().save(QDir(qEnvironmentVariable("SJ_IMAGE_TEST")).filePath(QStringLiteral("manager.png")));
            result(QStringLiteral("PASS: Tools menu, individual and batch conversion/reversal, undo, Korean PNG, group/reference/geometry and filter preservation"));
        }
        break;
    }
}

void setup()
{
    auto *main = static_cast<QWidget *>(obs_frontend_get_main_window());
    auto *action = main->findChild<QAction *>(QStringLiteral("sjImageSourceManagerAction"));
    if (!require(action && action->text().contains(QStringLiteral("이미지 소스")), "Tools menu action"))
        return;

    QDir fixture(qEnvironmentVariable("SJ_IMAGE_TEST"));
    fixture.mkpath(QStringLiteral("한글 폴더"));
    test.path = fixture.absoluteFilePath(QStringLiteral("한글 폴더/검증 😺.png"));
    QImage image(48, 36, QImage::Format_ARGB32);
    image.fill(QColor(210, 40, 90));
    if (!require(image.save(test.path), "Write Korean-path fixture"))
        return;
    const auto collection = QByteArrayLiteral("SJImageQA") + QUuid::createUuid().toByteArray(QUuid::Id128);
    if (!require(obs_frontend_add_scene_collection(collection.constData()), "Create clean test collection"))
        return;

    Source current{obs_frontend_get_current_scene(), obs_source_release};
    auto *scene = obs_scene_from_source(current.get());
    auto *second = obs_scene_create("QA Second Scene");
    auto *group = obs_scene_add_group(scene, "QA Group");
    auto *groupScene = obs_sceneitem_group_get_scene(group);
    auto *data = obs_data_create();
    obs_data_set_string(data, "file", test.path.toUtf8().constData());
    Source first{obs_source_create(standard, sharedName, data, nullptr), obs_source_release};
    Source only{obs_source_create(standard, onlyName, data, nullptr), obs_source_release};
    obs_data_release(data);
    if (!require(first && only && second && groupScene, "Create scene fixtures"))
        return;

    Source filter{obs_source_create_private("color_filter", "QA Color", nullptr), obs_source_release};
    obs_source_filter_add(first.get(), filter.get());
    obs_source_set_enabled(filter.get(), false);

    auto *placed = obs_scene_add(scene, first.get());
    obs_sceneitem_set_order_position(placed, 0);
    vec2 position{};
    vec2_set(&position, 21.5f, 34.0f);
    obs_sceneitem_set_pos(placed, &position);
    obs_sceneitem_crop crop{3, 1, 0, 0};
    obs_sceneitem_set_crop(placed, &crop);
    obs_sceneitem_set_locked(placed, true);
    auto *nested = obs_scene_add(groupScene, first.get());
    auto *referenced = obs_scene_add(second, first.get());
    obs_sceneitem_set_visible(referenced, false);
    obs_scene_add(scene, only.get());
    test.sceneItem = {scene, obs_sceneitem_get_id(placed)};
    test.groupItem = {groupScene, obs_sceneitem_get_id(nested)};
    test.secondItem = {second, obs_sceneitem_get_id(referenced)};
    obs_scene_release(second);

    action->trigger();
    test.dialog = main->findChild<QDialog *>(QStringLiteral("sjImageSourceManager"));
    if (!require(test.dialog && test.dialog->isVisible() &&
        test.dialog->windowTitle().contains(QStringLiteral("SunjooAn v2.0.0")), "Open Tools manager and version label"))
        return;
    auto *table = test.dialog->findChild<QTableWidget *>(QStringLiteral("sourceTable"));
    if (!require(table && table->rowCount() == 2, "One row per shared source") ||
        !selectShared() || !click("convertSelectedAsync"))
        return;
    test.timer = new QTimer(main);
    QObject::connect(test.timer, &QTimer::timeout, test.timer, verify);
    test.timer->start(25);
}

void event(enum obs_frontend_event value, void *)
{
    if (value == OBS_FRONTEND_EVENT_FINISHED_LOADING)
        QTimer::singleShot(500, qApp, setup);
    if (value == OBS_FRONTEND_EVENT_EXIT && test.timer)
        test.timer->stop();
}
} // namespace

bool obs_module_load()
{
    if (qEnvironmentVariableIsEmpty("SJ_IMAGE_TEST"))
        return false;
    obs_frontend_add_event_callback(event, nullptr);
    return true;
}
