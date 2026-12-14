#include "sensor_subdevice.hpp"
#include "hscam/error.hpp"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/ioctl.h>
#include <sys/sysmacros.h>
#include <fcntl.h>
#include <unistd.h>
#include <utility>

#include <linux/v4l2-subdev.h>

namespace hscam::media {
namespace {

std::string lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return std::tolower(c); });
    return value;
}

std::string readLine(const std::filesystem::path &path)
{
    std::ifstream in(path);
    std::string line;
    std::getline(in, line);
    return line;
}

Rect fromV4l2(const v4l2_rect &r)
{
    return {r.left, r.top, static_cast<std::uint32_t>(r.width), static_cast<std::uint32_t>(r.height)};
}

v4l2_rect toV4l2(Rect r)
{
    return {r.x, r.y, r.width, r.height};
}

std::optional<Rect> getSelection(int fd, unsigned pad, std::uint32_t target, std::uint32_t which)
{
    v4l2_subdev_selection selection{};
    selection.which = which;
    selection.pad = pad;
    selection.target = target;
    if (::ioctl(fd, VIDIOC_SUBDEV_G_SELECTION, &selection) < 0)
        return std::nullopt;
    return fromV4l2(selection.r);
}

struct Candidate {
    std::string node;
    std::string name;
    int score{};
};

std::vector<Candidate> candidatesFromSystemDevices(const std::string &model,
                                                    const std::vector<std::int64_t> &devices)
{
    std::vector<Candidate> out;
    const std::string wanted = lower(model);
    // Some pipeline handlers (e.g. rpi/pisp on libcamera 0.7) list only the
    // video capture nodes in SystemDevices and omit the sensor subdev node.
    // When SystemDevices produced no model-name match, scan sysfs for
    // v4l-subdev nodes whose name matches the camera model, e.g.
    // "ov5647 10-0036".
    for (const auto raw : devices) {
        const auto dev = static_cast<dev_t>(raw);
        std::filesystem::path sys = "/sys/dev/char/" + std::to_string(major(dev)) + ":" + std::to_string(minor(dev));
        std::error_code ec;
        auto resolved = std::filesystem::canonical(sys, ec);
        if (ec)
            continue;
        const std::string base = resolved.filename().string();
        if (!base.starts_with("v4l-subdev"))
            continue;
        const std::string name = readLine(std::filesystem::path("/sys/class/video4linux") / base / "name");
        int score = 1;
        if (!wanted.empty() && lower(name).find(wanted) != std::string::npos)
            score = 100;
        out.push_back({"/dev/" + base, name, score});
    }
    const bool modelMatched = std::any_of(out.begin(), out.end(),
                                          [](const Candidate &c) { return c.score >= 100; });
    if (!modelMatched) {
        std::error_code ec;
        for (const auto &entry : std::filesystem::directory_iterator(
                 std::filesystem::path("/sys/class/video4linux"), ec)) {
            const std::string base = entry.path().filename().string();
            if (!base.starts_with("v4l-subdev"))
                continue;
            const std::string name =
                readLine(std::filesystem::path("/sys/class/video4linux") / base / "name");
            if (wanted.empty() || lower(name).find(wanted) == std::string::npos)
                continue;
            out.push_back({"/dev/" + base, name, 100});
        }
    }
    std::sort(out.begin(), out.end(), [](const Candidate &a, const Candidate &b) { return a.score > b.score; });
    return out;
}

} // namespace

SensorSubdevice::SensorSubdevice(int fd, SensorSubdeviceInfo info) : fd_(fd), info_(std::move(info)) {}
SensorSubdevice::~SensorSubdevice() { if (fd_ >= 0) ::close(fd_); }
SensorSubdevice::SensorSubdevice(SensorSubdevice &&other) noexcept
    : fd_(std::exchange(other.fd_, -1)), info_(std::move(other.info_)) {}
SensorSubdevice &SensorSubdevice::operator=(SensorSubdevice &&other) noexcept
{
    if (this != &other) {
        if (fd_ >= 0) ::close(fd_);
        fd_ = std::exchange(other.fd_, -1);
        info_ = std::move(other.info_);
    }
    return *this;
}

std::optional<SensorSubdevice> SensorSubdevice::discover(
    const std::string &sensorModel,
    const std::vector<std::int64_t> &systemDevices)
{
    struct Probe {
        SensorSubdeviceInfo info;
        int score{};
    };

    std::optional<Probe> best;
    bool ambiguousBest = false;

    for (const auto &candidate :
         candidatesFromSystemDevices(sensorModel, systemDevices)) {
        const int fd =
            ::open(candidate.node.c_str(), O_RDWR | O_CLOEXEC);
        if (fd < 0)
            continue;

        for (unsigned pad = 0; pad < 8; ++pad) {
            auto current = getSelection(
                fd, pad, V4L2_SEL_TGT_CROP,
                V4L2_SUBDEV_FORMAT_ACTIVE);
            auto bounds = getSelection(
                fd, pad, V4L2_SEL_TGT_CROP_BOUNDS,
                V4L2_SUBDEV_FORMAT_ACTIVE);
            auto native = getSelection(
                fd, pad, V4L2_SEL_TGT_NATIVE_SIZE,
                V4L2_SUBDEV_FORMAT_ACTIVE);
            auto def = getSelection(
                fd, pad, V4L2_SEL_TGT_CROP_DEFAULT,
                V4L2_SUBDEV_FORMAT_ACTIVE);

            if (!current && !bounds && !native)
                continue;

            SensorSubdeviceInfo info;
            info.deviceNode = candidate.node;
            info.name = candidate.name;
            info.pad = pad;
            info.currentCrop = current;
            info.capabilities.sensorCropQueryable =
                current.has_value();
            info.capabilities.sensorCropBounds = bounds;
            info.capabilities.sensorNativeSize = native;
            info.capabilities.sensorDefaultCrop = def;

            if (current) {
                v4l2_subdev_selection sel{};
                sel.which = V4L2_SUBDEV_FORMAT_TRY;
                sel.pad = pad;
                sel.target = V4L2_SEL_TGT_CROP;
                sel.r = toV4l2(*current);
                info.capabilities.sensorCropTryable =
                    ::ioctl(
                        fd, VIDIOC_SUBDEV_S_SELECTION,
                        &sel) == 0;

                // TRY-only probe: does the sensor honour a smaller crop
                // size (native ROI), or only move a fixed-size window?
                if (info.capabilities.sensorCropTryable &&
                    current->width >= 4 && current->height >= 4) {
                    const Rect smaller{current->x, current->y,
                                       (current->width / 2) & ~1U,
                                       (current->height / 2) & ~1U};
                    v4l2_subdev_format fmt{};
                    fmt.which = V4L2_SUBDEV_FORMAT_TRY;
                    fmt.pad = pad;
                    if (::ioctl(fd, VIDIOC_SUBDEV_G_FMT, &fmt) == 0) {
                        fmt.format.width = smaller.width;
                        fmt.format.height = smaller.height;
                        (void)::ioctl(fd, VIDIOC_SUBDEV_S_FMT, &fmt);
                    }
                    sel = {};
                    sel.which = V4L2_SUBDEV_FORMAT_TRY;
                    sel.pad = pad;
                    sel.target = V4L2_SEL_TGT_CROP;
                    sel.r = toV4l2(smaller);
                    info.capabilities.sensorCropSizeMutable =
                        ::ioctl(fd, VIDIOC_SUBDEV_S_SELECTION, &sel) == 0 &&
                        fromV4l2(sel.r).size() == smaller.size();
                }

                sel = {};
                sel.which = V4L2_SUBDEV_FORMAT_ACTIVE;
                sel.pad = pad;
                sel.target = V4L2_SEL_TGT_CROP;
                sel.r = toV4l2(*current);
                info.capabilities.sensorCropSettable =
                    ::ioctl(
                        fd, VIDIOC_SUBDEV_S_SELECTION,
                        &sel) == 0;
                info.capabilities.sensorCropExact =
                    info.capabilities.sensorCropSettable &&
                    fromV4l2(sel.r) == *current;
            }

            // A model/name match is the strongest signal. Native
            // geometry and mutable crop support make a subdevice more
            // sensor-like, but are deliberately weaker signals.
            int score = candidate.score;
            if (native)
                score += 16;
            if (bounds)
                score += 8;
            if (current)
                score += 4;
            if (info.capabilities.sensorCropTryable)
                score += 2;
            if (info.capabilities.sensorCropSettable)
                score += 1;

            if (!best || score > best->score) {
                best = Probe{std::move(info), score};
                ambiguousBest = false;
            } else if (score == best->score &&
                       (info.deviceNode != best->info.deviceNode ||
                        info.pad != best->info.pad)) {
                ambiguousBest = true;
            }
        }

        ::close(fd);
    }

    // A wrong crop target is worse than no crop support. If two
    // subdevices are equally plausible, leave sensor cropping
    // disabled and continue to support normal libcamera capture.
    if (!best || ambiguousBest)
        return std::nullopt;

    const int fd =
        ::open(best->info.deviceNode.c_str(), O_RDWR | O_CLOEXEC);
    if (fd < 0)
        return std::nullopt;

    return SensorSubdevice(fd, std::move(best->info));
}

std::optional<Rect> SensorSubdevice::currentCrop() const
{
    if (fd_ < 0)
        return std::nullopt;
    return getSelection(fd_, info_.pad, V4L2_SEL_TGT_CROP, V4L2_SUBDEV_FORMAT_ACTIVE);
}

CropProbe SensorSubdevice::setSelection(Rect requested, std::uint32_t which) const
{
    if (fd_ < 0)
        throw Unsupported("sensor subdevice is not open");
    v4l2_subdev_selection selection{};
    selection.which = which;
    selection.pad = info_.pad;
    selection.target = V4L2_SEL_TGT_CROP;
    selection.r = toV4l2(requested);
    if (::ioctl(fd_, VIDIOC_SUBDEV_S_SELECTION, &selection) < 0)
        throw Unsupported("VIDIOC_SUBDEV_S_SELECTION failed for " + info_.deviceNode + ": " + std::strerror(errno));
    const Rect negotiated = fromV4l2(selection.r);
    return {requested, negotiated, requested == negotiated};
}

CropProbe SensorSubdevice::tryCrop(Rect requested) const
{
    setFormatSize(requested.size(), V4L2_SUBDEV_FORMAT_TRY);
    return setSelection(requested, V4L2_SUBDEV_FORMAT_TRY);
}

CropProbe SensorSubdevice::setCrop(Rect requested)
{
    auto result = setSelection(requested, V4L2_SUBDEV_FORMAT_ACTIVE);
    info_.currentCrop = result.negotiated;
    return result;
}

void SensorSubdevice::setFormatSize(Size size, std::uint32_t which) const
{
    if (fd_ < 0)
        throw Unsupported("sensor subdevice is not open");
    v4l2_subdev_format format{};
    format.which = which;
    format.pad = info_.pad;
    if (::ioctl(fd_, VIDIOC_SUBDEV_G_FMT, &format) < 0)
        throw Unsupported("VIDIOC_SUBDEV_G_FMT failed for " + info_.deviceNode + ": " + std::strerror(errno));
    format.format.width = size.width;
    format.format.height = size.height;
    if (::ioctl(fd_, VIDIOC_SUBDEV_S_FMT, &format) < 0)
        throw Unsupported("VIDIOC_SUBDEV_S_FMT failed for " + info_.deviceNode + ": " + std::strerror(errno));
}

void SensorSubdevice::setFormatSize(Size size)
{
    setFormatSize(size, V4L2_SUBDEV_FORMAT_ACTIVE);
}

} // namespace hscam::media
