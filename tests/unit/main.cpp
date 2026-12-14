#include "hscam/camera_info.hpp"
#include "hscam/capture_bundle.hpp"
#include "hscam/error.hpp"
#include "hscam/geometry.hpp"
#include "hscam/raw/render.hpp"
#include "raw_capture.hpp"
#include "fps_search.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
void require(bool value, const char *message) { if (!value) throw std::runtime_error(message); }

void geometryAndModeIds()
{
    using namespace hscam;
    static_assert(Size{2, 3}.area() == 6);
    static_assert(Rect{1, 2, 3, 4}.right() == 4);
    static_assert(Rect{1, 2, 3, 4}.bottom() == 6);
    SensorMode mode; mode.size={1456,96}; mode.format={"SBGGR10_CSI2P"}; mode.bitDepth=10;
    const auto a=stableModeId(mode); const auto b=stableModeId(mode);
    require(!a.empty()&&a==b,"mode ID must be stable"); mode.size.height=88; require(a!=stableModeId(mode),"different mode must have different ID");
}

void raw10Unpack()
{
    using namespace hscam; BundleManifest m; m.configuration.stream.size={4,1}; m.configuration.stream.format={"SRGGB10_CSI2P"}; m.observedPlanes={{5,5}};
    const std::array<std::byte,5> bytes{std::byte{0x00},std::byte{0x00},std::byte{0x00},std::byte{0xff},std::byte{0xf9}};
    const auto raw=raw::decodeRaw(m,bytes); require(raw.pixels.size()==4,"RAW10 pixel count"); require(raw.pixels[0]==1&&raw.pixels[1]==2&&raw.pixels[2]==3&&raw.pixels[3]==1023,"RAW10 unpack values");
}

void raw12Unpack()
{
    using namespace hscam; BundleManifest m; m.configuration.stream.size={2,1}; m.configuration.stream.format={"SBGGR12_CSI2P"}; m.observedPlanes={{3,3}};
    const std::array<std::byte,3> bytes{std::byte{0x12},std::byte{0xab},std::byte{0xc3}}; const auto raw=raw::decodeRaw(m,bytes); require(raw.pixels[0]==0x123&&raw.pixels[1]==0xabc,"RAW12 unpack values");
}

void rawPartialGroups()
{
    using namespace hscam;
    BundleManifest raw10; raw10.configuration.stream.size={1,1}; raw10.configuration.stream.format={"SRGGB10_CSI2P"}; raw10.observedPlanes={{2,2}};
    const std::array<std::byte,2> ten{std::byte{0xff},std::byte{0x03}}; const auto decoded10=raw::decodeRaw(raw10,ten); require(decoded10.pixels.size()==1&&decoded10.pixels[0]==1023,"partial RAW10 group");
    BundleManifest raw12; raw12.configuration.stream.size={1,1}; raw12.configuration.stream.format={"SRGGB12_CSI2P"}; raw12.observedPlanes={{2,2}};
    const std::array<std::byte,2> twelve{std::byte{0x12},std::byte{0x03}}; const auto decoded12=raw::decodeRaw(raw12,twelve); require(decoded12.pixels.size()==1&&decoded12.pixels[0]==0x123,"partial RAW12 group");
}

void rawFormatAndRenderCoverage()
{
    using namespace hscam;

    require(raw::describePixelFormat("SRGGB10_CSI2P").bayer == raw::BayerOrder::RGGB,
            "RGGB format mapping");
    require(raw::describePixelFormat("SGRBG10_CSI2P").bayer == raw::BayerOrder::GRBG,
            "GRBG format mapping");
    require(raw::describePixelFormat("SGBRG10_CSI2P").bayer == raw::BayerOrder::GBRG,
            "GBRG format mapping");
    require(raw::describePixelFormat("SBGGR10_CSI2P").bayer == raw::BayerOrder::BGGR,
            "BGGR format mapping");

    // Padded rows must not leak padding bytes into decoded pixels.
    BundleManifest padded;
    padded.configuration.stream.size = {2, 2};
    padded.configuration.stream.format = {"SRGGB8"};
    padded.observedPlanes = {{4, 8}};
    const std::array<std::byte, 8> bytes{
        std::byte{1}, std::byte{2}, std::byte{0xee}, std::byte{0xee},
        std::byte{3}, std::byte{4}, std::byte{0xdd}, std::byte{0xdd}};
    const auto decoded = raw::decodeRaw(padded, bytes);
    require(decoded.pixels == std::vector<std::uint16_t>({1, 2, 3, 4}),
            "raw decoder must honor padded stride");

    // A Bayer phase change must be represented by the negotiated pixel
    // format. The same first sample is red in RGGB and blue in BGGR.
    BundleManifest rggb = padded;
    rggb.observedPlanes = {{2, 4}};
    const std::array<std::byte, 4> bayer{
        std::byte{255}, std::byte{64}, std::byte{64}, std::byte{16}};
    const auto redPhase = raw::renderPreview(rggb, bayer);
    BundleManifest bggr = rggb;
    bggr.configuration.stream.format = {"SBGGR8"};
    const auto bluePhase = raw::renderPreview(bggr, bayer);
    require(redPhase.pixels[0] == 255 && bluePhase.pixels[2] == 255,
            "Bayer phase must follow negotiated pixel format");

    BundleManifest oddOrigin = rggb;
    oddOrigin.configuration.sensor.crop = Rect{1, 0, 2, 2};
    oddOrigin.configuration.stream.format = {"SGRBG8"};
    const auto greenPhase = raw::renderPreview(oddOrigin, bayer);
    require(greenPhase.pixels[1] == 255,
            "odd crop origin phase must follow negotiated format");

    // Exact bilinear fixture: every sample of each Bayer colour has a
    // constant value, so interpolation must reproduce the same RGB triplet
    // at every pixel.
    BundleManifest fixture;
    fixture.configuration.stream.size = {4, 4};
    fixture.configuration.stream.format = {"SRGGB8"};
    fixture.observedPlanes = {{4, 16}};
    std::array<std::byte, 16> fixtureBytes{};
    for (std::uint32_t y = 0; y < 4; ++y) {
        for (std::uint32_t x = 0; x < 4; ++x) {
            const bool xe = (x & 1U) == 0;
            const bool ye = (y & 1U) == 0;
            const unsigned value = ye && xe ? 255U :
                                   (!ye && !xe ? 0U : 128U);
            fixtureBytes[static_cast<std::size_t>(y) * 4 + x] =
                static_cast<std::byte>(value);
        }
    }
    const auto fixtureImage = raw::renderPreview(fixture, fixtureBytes);
    for (std::size_t i = 0; i < fixtureImage.pixels.size(); i += 3) {
        require(fixtureImage.pixels[i] == 255 &&
                fixtureImage.pixels[i + 1] == 128 &&
                fixtureImage.pixels[i + 2] == 0,
                "bilinear demosaic fixture must be deterministic");
    }

    BundleManifest mono;
    mono.configuration.stream.size = {2, 1};
    mono.configuration.stream.format = {"Y8"};
    mono.observedPlanes = {{2, 2}};
    const std::array<std::byte, 2> gray{std::byte{32}, std::byte{200}};
    const auto image = raw::renderPreview(mono, gray);
    require(image.pixels[0] == image.pixels[1] &&
            image.pixels[1] == image.pixels[2] &&
            image.pixels[3] == image.pixels[4] &&
            image.pixels[4] == image.pixels[5],
            "monochrome preview must produce neutral RGB");

    bool truncated = false;
    try {
        (void)raw::decodeRaw(padded,
            std::span<const std::byte>(bytes.data(), bytes.size() - 1));
    } catch (const Error &) {
        truncated = true;
    }
    require(truncated, "truncated raw payload must be rejected");
}

void yuv420InfersPaddedChromaStride()
{
    using namespace hscam;

    BundleManifest inferred;
    inferred.configuration.stream.size = {4, 4};
    inferred.configuration.stream.format = {"YUV420"};
    inferred.observedPlanes = {
        {8, 32},
        {0, 8},
        {0, 8},
    };

    BundleManifest explicitStride = inferred;
    explicitStride.observedPlanes[1].stride = 4;
    explicitStride.observedPlanes[2].stride = 4;

    std::array<std::byte, 48> payload{};
    // Y plane: neutral luma, with four padding bytes on every row.
    for (std::size_t y = 0; y < 4; ++y)
        for (std::size_t x = 0; x < 4; ++x)
            payload[y * 8 + x] = std::byte{128};

    // U plane starts at 32. Row 0 is neutral; row 1 is strongly blue.
    payload[32] = payload[33] = std::byte{128};
    payload[36] = payload[37] = std::byte{255};
    // V plane starts at 40 and stays neutral.
    payload[40] = payload[41] = std::byte{128};
    payload[44] = payload[45] = std::byte{128};

    const auto inferredImage = raw::renderPreview(inferred, payload);
    const auto explicitImage = raw::renderPreview(explicitStride, payload);

    require(inferredImage.pixels == explicitImage.pixels,
            "YUV420 unknown chroma stride must follow padded luma stride");
}

void bundleRejectsTrailingPayload()
{
    using namespace hscam;
    const auto path = std::filesystem::temp_directory_path() /
                      "hscam-validation-unit.hscap";
    std::error_code ec;
    std::filesystem::remove_all(path, ec);

    CaptureConfiguration cfg;
    cfg.stream.kind = StreamKind::Raw;
    cfg.stream.size = {2, 1};
    cfg.stream.format = {"SRGGB8"};
    cfg.stream.frameBytes = 2;

    std::array<std::byte, 2> pixels{std::byte{1}, std::byte{2}};
    PlaneView plane{pixels, 2, 2, -1};
    FrameMetadata metadata;
    metadata.sequence = 1;

    {
        BundleWriter writer(path, "test-camera", "synthetic", cfg);
        writer.append(metadata, std::span<const PlaneView>(&plane, 1));
        writer.finalize();
    }

    {
        std::ofstream out(path / "frames.bin", std::ios::binary | std::ios::app);
        out.put('x');
    }

    bool rejected = false;
    try {
        BundleReader reader(path);
        (void)reader;
    } catch (const Error &) {
        rejected = true;
    }
    require(rejected, "reader must reject unindexed trailing payload");

    const auto recovered = recoverBundle(path);
    require(recovered.discardedPayloadBytes == 1,
            "recovery must discard trailing payload");
    BundleReader reader(path);
    require(reader.manifest().frameCount == 1,
            "recovered validation fixture frame count");

    std::filesystem::remove_all(path, ec);
}

void bundleRecovery()
{
    using namespace hscam; const auto path=std::filesystem::temp_directory_path()/"hscam-recovery-unit.hscap"; std::error_code ec; std::filesystem::remove_all(path,ec);
    CaptureConfiguration cfg; cfg.stream.kind=StreamKind::Raw; cfg.stream.size={4,2}; cfg.stream.format={"SRGGB8"}; cfg.stream.frameBytes=8;
    std::array<std::byte,8> pixels{std::byte{0},std::byte{1},std::byte{2},std::byte{3},std::byte{4},std::byte{5},std::byte{6},std::byte{7}};
    PlaneView plane{pixels,4,8,-1}; FrameMetadata metadata; metadata.sequence=1;
    { BundleWriter writer(path,"test-camera","synthetic",cfg); writer.append(metadata,std::span<const PlaneView>(&plane,1)); metadata.sequence=2; writer.append(metadata,std::span<const PlaneView>(&plane,1)); }
    {
        std::ifstream in(path/"manifest.json"); std::ostringstream text; text<<in.rdbuf(); auto manifest=text.str(); const auto needle=std::string{"\"frame_count\": 2"}; const auto pos=manifest.find(needle); require(pos!=std::string::npos,"recovery fixture manifest frame count"); manifest.replace(pos,needle.size(),"\"frame_count\": 0"); std::ofstream out(path/"manifest.json",std::ios::trunc); out<<manifest;
    }
    { std::ofstream out(path/"frames.idx",std::ios::binary|std::ios::app); const std::array<char,3> partial{'x','y','z'}; out.write(partial.data(),partial.size()); }
    { std::ofstream out(path/"frames.bin",std::ios::binary|std::ios::app); const std::array<char,2> junk{'q','r'}; out.write(junk.data(),junk.size()); }
    {
        std::ifstream in(path/"metadata.jsonl",std::ios::binary); std::ostringstream text; text<<in.rdbuf(); const auto firstLineEnd=text.str().find('\n'); require(firstLineEnd!=std::string::npos,"recovery fixture metadata"); std::filesystem::resize_file(path/"metadata.jsonl",firstLineEnd+1,ec); require(!ec,"truncate recovery metadata"); std::ofstream out(path/"metadata.jsonl",std::ios::binary|std::ios::app); out<<"{\"frame\":1";
    }
    const auto recovered=recoverBundle(path); require(!recovered.wasComplete,"recovery fixture must be incomplete"); require(recovered.recoveredFrames==2,"recover both complete indexed frames"); require(recovered.discardedIndexBytes==3,"discard partial index record"); require(recovered.discardedPayloadBytes==2,"discard unreferenced payload bytes"); require(recovered.discardedMetadataBytes>0,"discard partial metadata line"); require(recovered.synthesizedMetadataFrames==1,"synthesize missing metadata");
    BundleReader reader(path); require(!reader.manifest().complete,"recovered bundle remains marked incomplete"); require(reader.manifest().frameCount==2,"recovered manifest frame count"); require(reader.readFrame(1).size()==pixels.size(),"recovered second payload");
    std::ifstream metadataFile(path/"metadata.jsonl"); std::ostringstream metadataText; metadataText<<metadataFile.rdbuf(); require(metadataText.str().find("recovered_without_metadata")!=std::string::npos,"recovered metadata marker"); std::filesystem::remove_all(path,ec);
}

void bundleRoundTrip()
{
    using namespace hscam; const auto path=std::filesystem::temp_directory_path()/"hscam-unit.hscap"; std::error_code ec; std::filesystem::remove_all(path,ec);
    CaptureConfiguration cfg; cfg.stream.kind=StreamKind::Raw; cfg.stream.size={4,2}; cfg.stream.format={"SRGGB8"}; cfg.stream.frameBytes=8;
    std::array<std::byte,8> pixels{std::byte{0},std::byte{64},std::byte{128},std::byte{255},std::byte{255},std::byte{128},std::byte{64},std::byte{0}}; PlaneView plane{pixels,4,8,-1}; FrameMetadata metadata; metadata.sequence=7; metadata.sensorTimestamp=std::chrono::nanoseconds(9007199254740993LL);
    { BundleWriter writer(path,"test-camera","synthetic",cfg); writer.append(metadata,std::span<const PlaneView>(&plane,1)); writer.finalize(); }
    BundleReader reader(path); require(reader.manifest().complete,"finalized bundle must be complete"); require(reader.manifest().frameCount==1,"bundle frame count"); require(reader.manifest().observedPlanes.at(0).stride==4,"bundle stride"); const auto &storedMetadata=reader.frameMetadata(0); require(storedMetadata.sequence && *storedMetadata.sequence==7,"bundle metadata sequence"); require(storedMetadata.sensorTimestamp && storedMetadata.sensorTimestamp->count()==9007199254740993LL,"bundle metadata timestamp"); require(storedMetadata.status=="complete","bundle metadata status"); const auto stored=reader.readFrame(0); require(stored.size()==pixels.size(),"bundle payload size"); require(std::equal(stored.begin(),stored.end(),pixels.begin()),"bundle payload equality"); const auto preview=raw::renderPreview(reader.manifest(),stored); require(preview.pixels.size()==4*2*3,"preview RGB size");
    { std::ifstream metadataFile(path/"metadata.jsonl"); std::ostringstream metadataText; metadataText<<metadataFile.rdbuf(); require(metadataText.str().find("9007199254740993")!=std::string::npos,"64-bit timestamp must be serialized exactly"); }
    const auto png=path/"preview.png"; raw::writePng(png,preview); { std::ifstream image(png,std::ios::binary); std::array<unsigned char,8> signature{}; image.read(reinterpret_cast<char*>(signature.data()),signature.size()); const std::array<unsigned char,8> expected{137,80,78,71,13,10,26,10}; require(signature==expected,"PNG signature"); }
    std::filesystem::remove_all(path,ec);
}
}

void bayer16ContainerDecode()
{
    using namespace hscam;
    // Left-aligned (top-aligned) 10-bit samples in 16-bit little-endian containers.
    {
        BundleManifest m; m.configuration.stream.size={4,1}; m.configuration.stream.format={"SGBRG16"};
        m.observedPlanes={{8,8}}; m.configuration.stream.dataBits=10; m.configuration.stream.sampleAlignment=SampleAlignment::Left;
        const std::array<std::byte,8> bytes{std::byte{0x00},std::byte{0x00}, // 0
                                            std::byte{0x40},std::byte{0x00}, // 64   (=1<<6)
                                            std::byte{0x00},std::byte{0x80}, // 32768(=512<<6)
                                            std::byte{0xA0},std::byte{0xFF}};  // 65408(=1022<<6)
        const auto raw=raw::decodeRaw(m,bytes);
        require(raw.pixels.size()==4,"16-bit container pixel count");
        require(raw.pixels[0]==0&&raw.pixels[1]==1&&raw.pixels[2]==512&&raw.pixels[3]==1022,"left-aligned 10-bit extraction");
        require(raw.bitDepth==10,"left-aligned decode bit depth");
    }
    // Right-aligned 10-bit samples in 16-bit containers.
    {
        BundleManifest m; m.configuration.stream.size={4,1}; m.configuration.stream.format={"SGBRG16"};
        m.observedPlanes={{8,8}}; m.configuration.stream.dataBits=10; m.configuration.stream.sampleAlignment=SampleAlignment::Right;
        const std::array<std::byte,8> bytes{std::byte{0x00},std::byte{0x00}, // 0
                                            std::byte{0x01},std::byte{0x00}, // 1
                                            std::byte{0xFF},std::byte{0x01}, // 511
                                            std::byte{0xFE},std::byte{0x03}}; // 1022
        const auto raw=raw::decodeRaw(m,bytes);
        require(raw.pixels[0]==0&&raw.pixels[1]==1&&raw.pixels[2]==511&&raw.pixels[3]==1022,"right-aligned 10-bit extraction");
        require(raw.bitDepth==10,"right-aligned decode bit depth");
    }
    // Native 16-bit sensor: containers kept as-is, bit depth 16.
    {
        BundleManifest m; m.configuration.stream.size={4,1}; m.configuration.stream.format={"SGBRG16"};
        m.observedPlanes={{8,8}}; m.configuration.stream.dataBits=16; m.configuration.stream.sampleAlignment=SampleAlignment::Native;
        const std::array<std::byte,8> bytes{std::byte{0x00},std::byte{0x00}, // 0
                                            std::byte{0x00},std::byte{0x10}, // 4096
                                            std::byte{0xFF},std::byte{0x07}, // 2047
                                            std::byte{0x00},std::byte{0x10}}; // 4096
        const auto raw=raw::decodeRaw(m,bytes);
        require(raw.pixels[0]==0&&raw.pixels[1]==4096&&raw.pixels[2]==2047&&raw.pixels[3]==4096,"native 16-bit kept");
        require(raw.bitDepth==16,"native 16-bit bit depth");
    }
    // Legacy bundle: no data_bits/alignment recorded -> 16-bit treated as native (backward compatible).
    {
        BundleManifest m; m.configuration.stream.size={2,1}; m.configuration.stream.format={"SGBRG16"};
        m.observedPlanes={{4,4}};
        const std::array<std::byte,4> bytes{std::byte{0x00},std::byte{0x10}, // 4096
                                            std::byte{0xFF},std::byte{0x7E}}; // 32511
        const auto raw=raw::decodeRaw(m,bytes);
        require(raw.pixels[0]==4096&&raw.pixels[1]==32511,"legacy 16-bit native decode");
        require(raw.bitDepth==16,"legacy 16-bit bit depth");
    }
}

void manifestRawMetadataRoundTrip()
{
    using namespace hscam; const auto path=std::filesystem::temp_directory_path()/"hscam-rawmeta-unit.hscap"; std::error_code ec; std::filesystem::remove_all(path,ec);
    CaptureConfiguration cfg; cfg.stream.kind=StreamKind::Raw; cfg.stream.size={4,1}; cfg.stream.format={"SGBRG16"};
    cfg.stream.requestedFormat=PixelFormat{"SBGGR10"}; cfg.stream.representation=RawRepresentation::Uncompressed;
    cfg.stream.storageBits=16; cfg.stream.dataBits=10; cfg.stream.sampleAlignment=SampleAlignment::Left; cfg.stream.frameBytes=8;
    std::array<std::byte,8> pixels{}; PlaneView plane{pixels,8,8,-1}; FrameMetadata metadata; metadata.sequence=1;
    { BundleWriter writer(path,"test-camera","synthetic",cfg); writer.append(metadata,std::span<const PlaneView>(&plane,1)); writer.finalize(); }
    BundleReader reader(path); const auto &m=reader.manifest();
    require(m.configuration.stream.format.name=="SGBRG16","roundtrip negotiated format");
    require(m.configuration.stream.representation==RawRepresentation::Uncompressed,"roundtrip representation");
    require(m.configuration.stream.storageBits==16,"roundtrip storage bits");
    require(m.configuration.stream.dataBits==10,"roundtrip data bits");
    require(m.configuration.stream.sampleAlignment==SampleAlignment::Left,"roundtrip alignment");
    require(m.configuration.stream.requestedFormat && m.configuration.stream.requestedFormat->name=="SBGGR10","roundtrip requested format");
    std::filesystem::remove_all(path,ec);
}

void rawEncodingClassification()
{
    using namespace hscam;
    // Unpacked Bayer containers: one class, with their encoded bit depth.
    require(classifyRawEncoding("SGBRG16") == RawEncoding::UnpackedBayer, "SGBRG16 unpacked class");
    require(classifyRawEncoding("SBGGR10") == RawEncoding::UnpackedBayer, "SBGGR10 unpacked class");
    require(classifyRawEncoding("sgbrg12") == RawEncoding::UnpackedBayer, "unpacked class is case-insensitive");
    require(bayerBitDepth("SGBRG16") == 16, "SGBRG16 bit depth");
    require(bayerBitDepth("SBGGR8") == 8, "SBGGR8 bit depth");
    require(bayerBitDepth("SRGGB") == 0, "bare Bayer prefix carries no bit depth");
    // CSI-2 packed Bayer is its own class (not unpacked Bayer).
    require(classifyRawEncoding("SGBRG10_CSI2P") == RawEncoding::Csi2PackedBayer, "CSI-2 packed class");
    require(bayerBitDepth("SGBRG10_CSI2P") == 10, "CSI-2 packed bit depth");
    // PiSP COMP1 compression is its own class.
    require(classifyRawEncoding("GBRG_PISP_COMP1") == RawEncoding::PispComp1, "COMP1 class");
    require(bayerBitDepth("GBRG_PISP_COMP1") == 0, "COMP1 carries no Bayer bit depth");
    // Processed and unknown names are not raw encodings.
    require(classifyRawEncoding("UYVY") == RawEncoding::Unknown, "UYVY unknown class");
    require(classifyRawEncoding("YUV420") == RawEncoding::Unknown, "YUV420 unknown class");
    // Unpacked format names: explicit support only, no silent fallback.
    require(unpackedBayerFormatName(8) == "SBGGR8", "8-bit unpacked name");
    require(unpackedBayerFormatName(10) == "SBGGR10", "10-bit unpacked name");
    require(unpackedBayerFormatName(12) == "SBGGR12", "12-bit unpacked name");
    require(unpackedBayerFormatName(14) == "SBGGR14", "14-bit unpacked name");
    require(unpackedBayerFormatName(16) == "SBGGR16", "16-bit unpacked name");
    bool threw{};
    try { unpackedBayerFormatName(11); } catch (const NegotiationFailed &) { threw = true; }
    require(threw, "unsupported bit depth must throw");
    threw = false;
    try { unpackedBayerFormatName(0); } catch (const NegotiationFailed &) { threw = true; }
    require(threw, "unknown bit depth must throw");
}

void manifestRawValidation()
{
    using namespace hscam; const auto path=std::filesystem::temp_directory_path()/"hscam-rawvalid-unit.hscap"; std::error_code ec; std::filesystem::remove_all(path,ec);
    CaptureConfiguration cfg; cfg.stream.kind=StreamKind::Raw; cfg.stream.size={4,1}; cfg.stream.format={"SGBRG16"};
    cfg.stream.representation=RawRepresentation::Uncompressed; cfg.stream.storageBits=16; cfg.stream.dataBits=10;
    cfg.stream.sampleAlignment=SampleAlignment::Left; cfg.stream.frameBytes=8;
    std::array<std::byte,8> pixels{}; PlaneView plane{pixels,8,8,-1}; FrameMetadata metadata; metadata.sequence=1;
    { BundleWriter writer(path,"test-camera","synthetic",cfg); writer.append(metadata,std::span<const PlaneView>(&plane,1)); writer.finalize(); }
    { BundleReader ok(path); require(ok.manifest().configuration.stream.dataBits==10,"consistent fixture parses"); }
    const auto manifestFile=path/"manifest.json";
    const std::string original=[&]{ std::ifstream in(manifestFile); std::ostringstream out; out<<in.rdbuf(); return out.str(); }();
    const auto expectRejected=[&](const std::string &from,const std::string &to,const char *why){
        std::string text=original;
        const std::size_t pos=text.find(from);
        require(pos!=std::string::npos,why);
        text.replace(pos,from.size(),to);
        { std::ofstream out(manifestFile,std::ios::trunc); out<<text; out.flush(); }
        bool threw{};
        try { BundleReader reader(path); } catch (const Error &) { threw=true; }
        require(threw,why);
        { std::ofstream restore(manifestFile,std::ios::trunc); restore<<original; restore.flush(); }
    };
    expectRejected("\"representation\": \"uncompressed\"","\"representation\": \"lossless\"","unknown representation value rejected");
    expectRejected("\"sample_alignment\": \"left\"","\"sample_alignment\": \"middle\"","unknown alignment value rejected");
    expectRejected("\"data_bits\": 10","\"data_bits\": 20","data_bits above storage_bits rejected");
    expectRejected("\"data_bits\": 10","\"data_bits\": 16","left alignment without narrower data rejected");
    expectRejected("\"storage_bits\": 16","\"storage_bits\": 12","storage_bits mismatching pixel format rejected");
    expectRejected("\"pixel_format\": \"SGBRG16\"","\"pixel_format\": \"GBRG_PISP_COMP1\"","representation/encoding mismatch rejected");
    // A PiSP COMP1 bundle records the compressed class and no container metadata.
    std::filesystem::remove_all(path,ec);
    CaptureConfiguration comp; comp.stream.kind=StreamKind::Raw; comp.stream.size={4,1}; comp.stream.format={"GBRG_PISP_COMP1"};
    comp.stream.representation=RawRepresentation::Compressed; comp.stream.frameBytes=4;
    std::array<std::byte,4> compPixels{}; PlaneView compPlane{compPixels,4,4,-1};
    { BundleWriter writer(path,"test-camera","synthetic",comp); writer.append(metadata,std::span<const PlaneView>(&compPlane,1)); writer.finalize(); }
    BundleReader compReader(path); const auto &m=compReader.manifest();
    require(m.configuration.stream.representation==RawRepresentation::Compressed,"COMP1 recorded compressed");
    require(m.configuration.stream.storageBits==0&&m.configuration.stream.dataBits==0,"COMP1 carries no container metadata");
    require(m.configuration.stream.sampleAlignment==SampleAlignment::Native,"COMP1 alignment native");
    std::filesystem::remove_all(path,ec);
}


void qualificationRawSelection()
{
    using namespace hscam;
    using namespace hscam::qualification;

    CaptureRequest request;
    request.stream.kind = StreamKind::Raw;
    RawCaptureSelection selection;
    selection.representation = RawRepresentation::Uncompressed;
    selection.format = PixelFormat{"SBGGR10"};
    selection.sampleAlignment = SampleAlignment::Left;
    applyRawCaptureSelection(request, selection);
    require(request.stream.format && request.stream.format->name == "SBGGR10",
            "RAW selection propagates explicit pixel format");
    require(request.stream.representation == RawRepresentation::Uncompressed,
            "RAW selection propagates representation");
    require(request.stream.sampleAlignment == SampleAlignment::Left,
            "RAW selection propagates sample alignment");

    CaptureConfiguration config;
    config.stream.kind = StreamKind::Raw;
    config.stream.format = {"SGBRG16"};
    config.stream.representation = RawRepresentation::Uncompressed;
    config.stream.dataBits = 10;
    config.stream.storageBits = 16;
    verifyRawCaptureSelection(request, config, true);

    config.stream.format = {"GBRG_PISP_COMP1"};
    bool rejected{};
    try { verifyRawCaptureSelection(request, config, false); }
    catch (const NegotiationFailed &) { rejected = true; }
    require(rejected, "uncompressed request must reject a COMP1 adjustment");

    // Automatic recording may allow compressed RAW for timing measurements,
    // but the visual evidence stage must refuse undecodable COMP1 frames.
    request.stream.representation = RawRepresentation::Auto;
    request.stream.format.reset();
    verifyRawCaptureSelection(request, config, false);
    rejected = false;
    try { verifyRawCaptureSelection(request, config, true); }
    catch (const Unsupported &) { rejected = true; }
    require(rejected, "COMP1 cannot satisfy PNG evidence requirement");

    config.stream.format = {"SGBRG10_CSI2P"};
    verifyRawCaptureSelection(request, config, true);

    request.stream.kind = StreamKind::Processed;
    applyRawCaptureSelection(request, selection);
    require(!request.stream.format && request.stream.representation == RawRepresentation::Auto,
            "processed capture ignores RAW selection");
    verifyRawCaptureSelection(request, config, true);
}


void qualificationFpsSearch()
{
    using hscam::qualification::assessFpsProbe;
    using hscam::qualification::fpsFinalCandidates;
    using hscam::internal::json::Value;

    auto measurement = [](double fps, std::int64_t maximumIntervalNs,
                          std::int64_t deliveredDurationUs) {
        return Value::Object{
            {"status", "pass"},
            {"stats", Value::Object{
                {"measured_fps", fps},
                {"max_interval_ns", maximumIntervalNs}
            }},
            {"last_frame_duration_us", deliveredDurationUs}
        };
    };
    constexpr std::int64_t requestedUs = 34440;
    constexpr double ratio = 0.99;

    // The measured 28.84 FPS meets 99% of the requested 29.04 FPS.
    auto healthy = measurement(28.839924343, 50000000, 34420);
    const auto stable = assessFpsProbe(healthy, requestedUs, ratio, 25, 1.5);
    require(stable.stable(), "close-to-limit FPS may pass the average FPS gate");

    // A longer validation can expose a single skipped/jittery interval,
    // although the capture-health worker itself reports status 'pass'.
    const auto delayed = assessFpsProbe(
        measurement(28.839924343, 52000000, 34420), requestedUs, ratio, 25, 1.5);
    require(!delayed.stable() &&
            std::find(delayed.reasons.begin(), delayed.reasons.end(),
                      "max_interval_exceeded") != delayed.reasons.end(),
            "maximum timestamp gap must be diagnosed separately");

    const auto tooSlow = assessFpsProbe(
        measurement(27.0, 45000000, 34420), requestedUs, ratio, 25, 1.5);
    require(!tooSlow.stable() &&
            std::find(tooSlow.reasons.begin(), tooSlow.reasons.end(),
                      "measured_fps_below_minimum") != tooSlow.reasons.end(),
            "insufficient average FPS should have explicit rejection reason");

    const auto delivered = assessFpsProbe(
        measurement(29.03, 45000000, 35000), requestedUs, ratio, 25, 1.5);
    require(!delivered.stable() &&
            std::find(delivered.reasons.begin(), delivered.reasons.end(),
                      "delivered_frame_duration_exceeded") != delivered.reasons.end(),
            "negotiated frame duration should be checked separately");

    const std::vector<std::pair<std::int64_t, bool>> shortProbes{
        {100000, true}, {34440, true}, {32879, false},
        {37562, true}, {34440, true}, {25075, false}
    };
    const auto candidates = fpsFinalCandidates(shortProbes);
    require(candidates == std::vector<std::int64_t>{34440, 37562, 100000},
            "full-length validation retries slower short-stable candidates");
}

void bayerAlternationCheck()
{
    using namespace hscam;
    // Smooth scene, 10-bit, OV5647-like unbalanced channel gains.
    const auto scene = [](unsigned x, unsigned y) { return 300.0 + 2.0 * x + 3.0 * y; };
    raw::RawFrame16 valid{{64, 32}, 10, raw::BayerOrder::GBRG, std::vector<std::uint16_t>(64 * 32)};
    const double gain[2][2]{{1.0, 0.6}, {0.55, 1.0}}; // G B / R G
    for (unsigned y = 0; y < 32; ++y)
        for (unsigned x = 0; x < 64; ++x)
            valid.pixels[y * 64 + x] = static_cast<std::uint16_t>(scene(x, y) * gain[y % 2][x % 2]);
    auto check = raw::checkBayer(valid);
    require(check.rowAlternation > 2.0 && check.columnAlternation > 2.0, "valid mosaic alternates on both axes");
    require(check.phaseMean[0][0] > check.phaseMean[0][1], "phase means follow the mosaic");

    // Every row of the same colour type (row-mixed readout): columns alternate, rows do not.
    auto repeated = valid;
    for (unsigned y = 0; y < 32; ++y)
        for (unsigned x = 0; x < 64; ++x)
            repeated.pixels[y * 64 + x] = static_cast<std::uint16_t>(scene(x, y) * gain[0][x % 2]);
    check = raw::checkBayer(repeated);
    require(check.rowAlternation < 1.2, "repeated row type is flagged");
    require(check.columnAlternation > 2.0, "column alternation still detected");

    // Mosaic view keeps the samples (grey, no interpolation).
    BundleManifest m;
    m.configuration.stream.size = {2, 1};
    m.configuration.stream.format = {"SGBRG10_CSI2P"};
    m.observedPlanes = {{4, 4}};
    const std::array<std::byte, 4> packed{std::byte{0xff}, std::byte{0x00}, std::byte{0x03}, std::byte{0}}; // 1023, 0
    const auto grey = raw::renderMosaic(m, packed);
    require(grey.pixels.size() == 6 && grey.pixels[0] == 255 && grey.pixels[1] == 255 && grey.pixels[3] == 0,
            "mosaic renders samples as grey");
}

int main(){try{geometryAndModeIds();raw10Unpack();raw12Unpack();rawPartialGroups();rawFormatAndRenderCoverage();yuv420InfersPaddedChromaStride();bundleRejectsTrailingPayload();bundleRecovery();bundleRoundTrip();bayer16ContainerDecode();manifestRawMetadataRoundTrip();rawEncodingClassification();manifestRawValidation();qualificationRawSelection();qualificationFpsSearch();bayerAlternationCheck();std::cout<<"hscam unit tests passed\n";return 0;}catch(const std::exception&e){std::cerr<<"unit test failed: "<<e.what()<<'\n';return 1;}}
