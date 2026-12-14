#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "hscam/capture_bundle.hpp"
#include "hscam/geometry.hpp"

namespace hscam::raw {

enum class BayerOrder { None, RGGB, GRBG, GBRG, BGGR };
enum class RawKind { Bayer, Mono, Yuv420 };

struct RawLayout {
    RawKind kind{RawKind::Bayer};
    BayerOrder bayer{BayerOrder::None};
    unsigned bitDepth{};
    bool csi2Packed{};
};

struct RawFrame16 {
    Size size;
    unsigned bitDepth{};
    BayerOrder bayer{BayerOrder::None};
    std::vector<std::uint16_t> pixels;
};

struct RenderedImage {
    Size size;
    unsigned channels{3};
    std::vector<std::uint8_t> pixels;
};

// Checks that a frame really carries a 2x2 colour mosaic. In a valid Bayer
// frame neighbouring rows (and columns) hold different colours, so
// |p(y) - p(y+1)| is clearly larger than |p(y) - p(y+2)| (same colour).
// A ratio near or below 1 means no colour alternation along that axis,
// e.g. sensor skipping/binning that mixes or repeats Bayer rows.
struct BayerCheck {
    double phaseMean[2][2]{};   // [y % 2][x % 2], unsaturated samples
    double rowAlternation{};    // mean|p(y)-p(y+1)| / mean|p(y)-p(y+2)|
    double columnAlternation{}; // same along x
    std::size_t samples{};
};

RawLayout describePixelFormat(const std::string &pixelFormat);
RawFrame16 decodeRaw(const BundleManifest &manifest, std::span<const std::byte> payload);
RenderedImage renderPreview(const BundleManifest &manifest, std::span<const std::byte> payload);
// The undemosaiced samples as grey levels: shows what the sensor delivered.
RenderedImage renderMosaic(const BundleManifest &manifest, std::span<const std::byte> payload);
// skipRows leaves out leading rows (the first row of these modes is often dark).
BayerCheck checkBayer(const RawFrame16 &raw, unsigned skipRows = 2);
void writePng(const std::filesystem::path &path, const RenderedImage &image);

} // namespace hscam::raw
