#pragma once

#include <obs.h>
#include <QString>
#include <memory>
#include <vector>

namespace image_manager {

enum class Kind { Standard, Async };
const char *typeId(Kind kind);
Kind opposite(Kind kind);

struct Image {
    QByteArray uuid;
    QString name;
    QString path;
    Kind kind;
    int uses = 0;
};

std::vector<Image> imagesInCollection();

// Owns a staged source and the frontend save deferral until it is committed or cancelled.
class Conversion {
public:
    Conversion(const Image &image, Kind target);
    ~Conversion();
    Conversion(const Conversion &) = delete;
    Conversion &operator=(const Conversion &) = delete;

    QString error;
    bool ready() const;
    QByteArray commit();

private:
    std::unique_ptr<obs_source_t, decltype(&obs_source_release)> original{nullptr, obs_source_release};
    std::unique_ptr<obs_source_t, decltype(&obs_source_release)> staged{nullptr, obs_source_release};
    QByteArray originalName;
    QByteArray originalConfiguration;
    bool savingDeferred = false;
    bool needsImage = false;
    bool changed = false;
};

} // namespace image_manager
