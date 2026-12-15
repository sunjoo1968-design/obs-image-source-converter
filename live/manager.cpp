#include "conversion.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/bmem.h>
#include <util/config-file.h>
#include <QAction>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QShowEvent>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>

OBS_DECLARE_MODULE()

namespace {
using namespace image_manager;

QString collectionName()
{
    char *name = obs_frontend_get_current_scene_collection();
    QString value = QString::fromUtf8(name);
    bfree(name);
    return value;
}

QString moduleConfigPath()
{
    char *path = obs_module_config_path("");
    QString result = QDir::cleanPath(QString::fromUtf8(path));
    bfree(path);
    return result;
}

const char *menuTitle = "이미지 소스 일괄 관리";

QString backupDirectory()
{
    return QDir(moduleConfigPath()).filePath(QStringLiteral("backups"));
}

QString backupCollection()
{
    auto *config = obs_frontend_get_user_config();
    const auto leaf = QString::fromUtf8(config ? config_get_string(config, "Basic", "SceneCollectionFile") : nullptr);
    if (leaf.isEmpty() || QFileInfo(leaf).fileName() != leaf || !leaf.endsWith(QStringLiteral(".json")))
        return {};

    const QDir configRoot(moduleConfigPath());
    const QString source = configRoot.absoluteFilePath(QStringLiteral("../../basic/scenes/") + leaf);
    const QString directory = backupDirectory();
    if (!QDir().mkpath(directory))
        return {};
    const QString prefix = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmss-zzz-"));
    const QString suffix = QUuid::createUuid().toString(QUuid::Id128).left(8);
    const QString copy = QDir(directory).filePath(prefix + suffix + QLatin1Char('-') + leaf);
    return QFile::copy(source, copy) ? copy : QString{};
}

struct Request {
    Image image;
    Kind target;
};

struct UndoEntry {
    QByteArray uuid;
    Kind previous;
    QString name;
};

class Manager final : public QDialog {
public:
    explicit Manager(QWidget *parent) : QDialog(parent)
    {
        setObjectName(QStringLiteral("sjImageSourceManager"));
        setWindowTitle(QStringLiteral("이미지 소스 일괄 관리 · SunjooAn v") +
                       QStringLiteral(MANAGER_VERSION));
        resize(860, 480);
        setMinimumSize(680, 360);

        auto *layout = new QVBoxLayout(this);
        auto *header = new QHBoxLayout;
        header->addWidget(&collection, 1);
        auto *reload = new QPushButton(QStringLiteral("새로고침"), this);
        header->addWidget(reload);
        layout->addLayout(header);

        table.setObjectName(QStringLiteral("sourceTable"));
        table.setColumnCount(4);
        table.setHorizontalHeaderLabels({QStringLiteral("소스"), QStringLiteral("유형"),
                                         QStringLiteral("참조"), QStringLiteral("이미지 파일")});
        table.setSelectionMode(QAbstractItemView::ExtendedSelection);
        table.setSelectionBehavior(QAbstractItemView::SelectRows);
        table.setEditTriggers(QAbstractItemView::NoEditTriggers);
        table.verticalHeader()->hide();
        table.horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
        table.horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        table.horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        table.horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
        table.setColumnWidth(0, 185);
        table.setAlternatingRowColors(true);
        layout->addWidget(&table, 1);

        auto *actions = new QHBoxLayout;
        addAction(actions, selectedAsync, "convertSelectedAsync", "선택 → 비동기", Kind::Async, true);
        addAction(actions, allAsync, "convertAllAsync", "전체 → 비동기", Kind::Async, false);
        addAction(actions, selectedStandard, "convertSelectedStandard", "선택 → 일반", Kind::Standard, true);
        addAction(actions, allStandard, "convertAllStandard", "전체 → 일반", Kind::Standard, false);
        undo.setObjectName(QStringLiteral("undoConversion"));
        undo.setText(QStringLiteral("직전 변환 되돌리기"));
        actions->addWidget(&undo);
        backup.setText(QStringLiteral("백업 폴더"));
        actions->addWidget(&backup);
        actions->addStretch();
        layout->addLayout(actions);

        auto *footer = new QHBoxLayout;
        status.setObjectName(QStringLiteral("conversionStatus"));
        status.setWordWrap(true);
        status.setTextInteractionFlags(Qt::TextSelectableByMouse);
        footer->addWidget(&status, 1);
        footer->addWidget(new QLabel(QStringLiteral("SunjooAn · v") + QStringLiteral(MANAGER_VERSION), this));
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
        buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("닫기"));
        footer->addWidget(buttons);
        layout->addLayout(footer);

        timer.setInterval(25);
        connect(&timer, &QTimer::timeout, this, [this] { next(); });
        connect(reload, &QPushButton::clicked, this, [this] {
            if (!busy())
                refresh();
        });
        connect(&table, &QTableWidget::itemSelectionChanged, this, [this] { updateActions(); });
        connect(&undo, &QPushButton::clicked, this, [this] { undoLast(); });
        connect(&backup, &QPushButton::clicked, this, [] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(backupDirectory()));
        });
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(this, &QDialog::finished, this, [this] {
            if (busy())
                finish();
        });
        status.setText(QStringLiteral("현재 장면 모음의 이미지 소스를 선택하거나 전체 변환하세요."));
    }

    void collectionChanging()
    {
        timer.stop();
        snapshotPending = false;
        active.reset();
        requests.clear();
        history.clear();
        completed.clear();
        failures.clear();
        rows.clear();
        table.setRowCount(0);
        status.setText(QStringLiteral("장면 모음이 바뀌었습니다."));
        updateActions();
    }

    void refresh()
    {
        const auto selected = selectedIds();
        rows = imagesInCollection();
        std::sort(rows.begin(), rows.end(), [](const Image &a, const Image &b) {
            return QString::localeAwareCompare(a.name, b.name) < 0;
        });
        table.setRowCount(0);
        collection.setText(QStringLiteral("%1   ·   이미지 소스 %2개").arg(collectionName()).arg(rows.size()));
        int row = 0;
        for (const auto &image : rows) {
            table.insertRow(row);
            table.setItem(row, 0, new QTableWidgetItem(image.name));
            table.setItem(row, 1, new QTableWidgetItem(image.kind == Kind::Async ? QStringLiteral("비동기")
                                                                             : QStringLiteral("일반")));
            auto *uses = new QTableWidgetItem(QString::number(image.uses));
            uses->setTextAlignment(Qt::AlignCenter);
            table.setItem(row, 2, uses);
            auto *path = new QTableWidgetItem(image.path);
            path->setToolTip(image.path);
            table.setItem(row, 3, path);
            if (selected.contains(image.uuid))
                table.selectionModel()->select(table.model()->index(row, 0),
                    QItemSelectionModel::Select | QItemSelectionModel::Rows);
            ++row;
        }
        updateActions();
    }

protected:
    void showEvent(QShowEvent *event) override
    {
        QDialog::showEvent(event);
        if (!busy())
            refresh();
    }

private:
    QLabel collection;
    QLabel status;
    QTableWidget table;
    QPushButton selectedAsync, allAsync, selectedStandard, allStandard, undo, backup;
    QTimer timer;
    QElapsedTimer elapsed;
    std::vector<Image> rows;
    std::vector<Request> requests;
    std::vector<UndoEntry> history;
    std::vector<UndoEntry> completed;
    QStringList failures;
    QString snapshot;
    std::unique_ptr<Conversion> active;
    std::size_t current = 0;
    bool undoing = false;
    bool snapshotPending = false;

    bool busy() const { return timer.isActive(); }

    void addAction(QHBoxLayout *layout, QPushButton &button, const char *name, const char *title,
                   Kind target, bool onlySelected)
    {
        button.setObjectName(QString::fromUtf8(name));
        button.setText(QString::fromUtf8(title));
        layout->addWidget(&button);
        connect(&button, &QPushButton::clicked, this, [this, target, onlySelected] {
            if (busy())
                return;
            const auto selected = selectedIds();
            refresh();
            for (const auto &row : rows) {
                if (row.kind != target && (!onlySelected || selected.contains(row.uuid)))
                    requests.push_back({row, target});
            }
            start(false);
        });
    }

    QSet<QByteArray> selectedIds() const
    {
        QSet<QByteArray> selected;
        for (const auto &index : table.selectionModel()->selectedRows()) {
            const auto row = static_cast<std::size_t>(index.row());
            if (row < rows.size())
                selected.insert(rows[row].uuid);
        }
        return selected;
    }

    void updateActions()
    {
        const auto selected = selectedIds();
        const bool allowAsync = !busy() && obs_source_load_state(typeId(Kind::Async)) == OBS_MODULE_ENABLED;
        const bool allowStandard = !busy() && obs_source_load_state(typeId(Kind::Standard)) == OBS_MODULE_ENABLED;
        const auto has = [&](Kind kind, bool onlySelected) {
            return std::any_of(rows.begin(), rows.end(), [&](const Image &image) {
                return image.kind == kind && (!onlySelected || selected.contains(image.uuid));
            });
        };
        allAsync.setEnabled(allowAsync && has(Kind::Standard, false));
        selectedAsync.setEnabled(allowAsync && has(Kind::Standard, true));
        allStandard.setEnabled(allowStandard && has(Kind::Async, false));
        selectedStandard.setEnabled(allowStandard && has(Kind::Async, true));
        undo.setEnabled(!busy() && !history.empty());
        backup.setEnabled(QDir(backupDirectory()).exists());
        if (!busy() && !allowAsync)
            status.setText(QStringLiteral("동봉된 xObsAsyncImageSource를 불러온 뒤 비동기 변환을 사용할 수 있습니다."));
    }

    void undoLast()
    {
        if (busy())
            return;
        refresh();
        for (const auto &entry : history) {
            const auto match = std::find_if(rows.begin(), rows.end(), [&](const Image &image) {
                return image.uuid == entry.uuid && image.kind == opposite(entry.previous);
            });
            if (match != rows.end())
                requests.push_back({*match, entry.previous});
        }
        if (requests.empty()) {
            history.clear();
            status.setText(QStringLiteral("되돌릴 수 있는 이미지 소스가 없습니다."));
            updateActions();
            return;
        }
        start(true);
    }

    void start(bool undoOperation)
    {
        if (requests.empty())
            return;
        current = 0;
        undoing = undoOperation;
        completed.clear();
        failures.clear();
        snapshot.clear();
        snapshotPending = true;
        status.setText(QStringLiteral("장면 모음을 백업하는 중입니다."));
        timer.start();
        updateActions();
        obs_frontend_save();
        QMetaObject::invokeMethod(this, [this] {
            if (!busy() || !snapshotPending)
                return;
            snapshot = backupCollection();
            snapshotPending = false;
            next();
        }, Qt::QueuedConnection);
    }

    void next()
    {
        if (snapshotPending)
            return;
        if (current >= requests.size()) {
            finish();
            return;
        }
        const auto &request = requests[current];
        if (!active) {
            status.setText(QStringLiteral("%1/%2  %3")
                .arg(current + 1).arg(requests.size()).arg(request.image.name));
            active = std::make_unique<Conversion>(request.image, request.target);
            elapsed.restart();
        }

        if (active->error.isEmpty() && active->ready()) {
            const auto uuid = active->commit();
            if (!uuid.isEmpty())
                completed.push_back({uuid, request.image.kind, request.image.name});
        } else if (active->error.isEmpty() && elapsed.elapsed() < 10000) {
            return;
        } else if (active->error.isEmpty()) {
            active->error = QStringLiteral("대상 소스에서 이미지를 불러오지 못했습니다.");
        }
        if (!active->error.isEmpty())
            failures.append(QStringLiteral("%1 — %2").arg(request.image.name, active->error));

        if (undoing && active->error.isEmpty()) {
            history.erase(std::remove_if(history.begin(), history.end(), [&](const UndoEntry &entry) {
                return entry.uuid == request.image.uuid;
            }), history.end());
        }
        active.reset();
        ++current;
    }

    void finish()
    {
        timer.stop();
        snapshotPending = false;
        active.reset();
        const auto pending = requests.size() - current;
        const auto changed = completed.size();
        if (!undoing && changed > 0)
            history = std::move(completed);
        requests.clear();
        refresh();
        QString summary = undoing ? QStringLiteral("%1개를 되돌렸습니다.").arg(changed)
                                  : QStringLiteral("%1개를 변환했습니다.").arg(changed);
        if (pending > 0)
            summary += QStringLiteral(" 남은 %1개 작업을 중단했습니다.").arg(pending);
        if (!failures.isEmpty())
            summary += QStringLiteral(" %1개 실패 · %2").arg(failures.size()).arg(failures.front());
        if (changed > 0 && snapshot.isEmpty())
            summary += QStringLiteral(" 장면 모음 백업을 만들지 못했습니다.");
        status.setText(summary);
        QStringList details = failures;
        if (!snapshot.isEmpty())
            details.append(QDir::toNativeSeparators(snapshot));
        status.setToolTip(details.join(QLatin1Char('\n')));
    }
};

QPointer<Manager> manager;
QPointer<QAction> action;

void onFrontendEvent(enum obs_frontend_event event, void *)
{
    if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING && manager)
        manager->collectionChanging();
    if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED && manager && manager->isVisible())
        manager->refresh();
    if (event == OBS_FRONTEND_EVENT_EXIT && manager) {
        manager->collectionChanging();
        delete manager.data();
    }
}
} // namespace

MODULE_EXPORT const char *obs_module_description()
{
    return "SunjooAn OBS Image Source Manager";
}

bool obs_module_load()
{
    action = static_cast<QAction *>(obs_frontend_add_tools_menu_qaction(menuTitle));
    if (!action)
        return false;
    action->setObjectName(QStringLiteral("sjImageSourceManagerAction"));
    QObject::connect(action, &QAction::triggered, action, [] {
        if (!manager)
            manager = new Manager(static_cast<QWidget *>(obs_frontend_get_main_window()));
        manager->show();
        manager->raise();
        manager->activateWindow();
    });
    obs_frontend_add_event_callback(onFrontendEvent, nullptr);
    blog(LOG_INFO, "[Sunjoo Image Source Manager] SunjooAn v%s loaded", MANAGER_VERSION);
    return true;
}

void obs_module_unload()
{
    obs_frontend_remove_event_callback(onFrontendEvent, nullptr);
    delete manager.data();
    delete action.data();
}
