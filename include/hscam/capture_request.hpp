#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "hscam/geometry.hpp"
#include "hscam/pixel_format.hpp"

namespace hscam {

enum class NegotiationPolicy { Exact, AllowAdjustments };
enum class StreamKind { Raw, Processed };
enum class RawRepresentation { Auto, Uncompressed, Compressed };
enum class SampleAlignment { Native, Left, Right };

// Position of a mode's sensor readout window: the top-left corner of the
// V4L2 CROP rectangle, in native pixel-array coordinates. The mode keeps the
// window size. An axis left empty keeps the driver default (centred on the
// hscam OV5647 driver). Applied after libcamera configuration.
struct CropOffset {
    std::optional<std::int32_t> x;
    std::optional<std::int32_t> y;
};

struct SensorRequest {
    std::optional<std::string> modeId;
    // Sensor crop whose size is the readout size (native ROI sensors only).
    std::optional<Rect> crop;
    // Moves a mode's fixed-size readout window. Exclusive with crop.
    std::optional<CropOffset> cropOffset;
};

struct StreamRequest {
    StreamKind kind{StreamKind::Raw};
    std::optional<Size> size;
    std::optional<PixelFormat> format;
    RawRepresentation representation{RawRepresentation::Auto};
    std::optional<SampleAlignment> sampleAlignment; // explicit container alignment override (nullopt = platform default)
    unsigned bufferCount{};
};

struct TimingRequest {
    std::optional<std::chrono::microseconds> frameDuration;
    std::optional<std::chrono::microseconds> exposure;
    std::optional<double> analogueGain;
};

struct CaptureRequest {
    SensorRequest sensor;
    StreamRequest stream;
    TimingRequest timing;
    NegotiationPolicy negotiation{NegotiationPolicy::AllowAdjustments};
};

} // namespace hscam
