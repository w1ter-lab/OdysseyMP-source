/*
 * Copyright (c) 2020-2023 The reone project contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "reone/graphics/format/tpcreader.h"

#include "reone/graphics/format/txireader.h"
#include "reone/graphics/textureutil.h"
#include "reone/system/exception/validation.h"
#include "reone/system/stream/memoryinput.h"

#include <cmath>

#include <glm/common.hpp>

namespace reone {

namespace graphics {

void TpcReader::load(const std::string &source) {
    uint32_t dataSize = _tpc.readUint32();

    // The public TPC header's second field: the alpha a cut-out ("Punch-Through")
    // texel must exceed to be drawn, as a fraction (1/255 steps in K1).
    float alphaTest = _tpc.readFloat();

    uint16_t width = _tpc.readUint16();
    uint16_t height = _tpc.readUint16();
    _encoding = static_cast<EncodingType>(_tpc.readByte());
    _numMipMaps = _tpc.readByte();

    if (width == 0 || height == 0) {
        throw ValidationException("TPC has a zero dimension");
    }

    bool cubemap = height / width == kNumCubeFaces;
    if (cubemap) {
        _width = width;
        _height = width;
        _numLayers = kNumCubeFaces;
    } else {
        _width = width;
        _height = height;
        _numLayers = 1;
    }

    if (dataSize > 0) {
        _dataSize = dataSize;
        _compressed = true;
    } else {
        int w, h;
        getMipMapSize(0, w, h);
        _dataSize = getMipMapDataSize(w, h);
    }

    if (_compressed && _dataSize < getMipMapDataSize(_width, _height))
        throw ValidationException("TPC compressed layer is shorter than its dimensions");
    if (_dataSize > INT32_MAX || _tpc.length() < 128 + int64_t(_dataSize) * _numLayers)
        throw ValidationException("Truncated TPC layer");
    loadLayers();
    loadFeatures(source);
    // Animated TPCs can store one full mip chain per frame, even when
    // the header advertises one mip. GL expects only the base DXT blocks.
    const auto baseSize = getMipMapDataSize(_width, _height);
    if (_compressed && _dataSize > baseSize) {
        const int nx = _features.numX, ny = _features.numY;
        bool packed = _features.procedureType == Texture::ProcedureType::Cycle &&
            nx > 0 && ny > 0 && int64_t(nx) * ny <= 2048 &&
            _width % nx == 0 && _height % ny == 0 &&
            (_width / nx) % 4 == 0 && (_height / ny) % 4 == 0;
        if (packed) {
            const int w = _width / nx, h = _height / ny;
            int64_t stride = 0;
            for (int x = w, y = h;; x = std::max(x / 2, 1), y = std::max(y / 2, 1)) {
                stride += getMipMapDataSize64(x, y);
                if (x == 1 && y == 1) break;
            }
            if (stride * nx * ny == _dataSize) {
                const int row = getMipMapDataSize(w, 4);
                for (auto &layer : _layers) {
                    ByteBuffer atlas(baseSize);
                    for (int i = 0; i < nx * ny; ++i) {
                        for (int y = 0; y < h / 4; ++y) {
                            auto dst = ((i / nx * (h / 4) + y) * nx + i % nx) * row;
                            std::copy_n(layer.pixels->begin() + i * stride + y * row, row, atlas.begin() + dst);
                        }
                    }
                    layer.pixels->swap(atlas);
                }
            }
        }
        for (auto &layer : _layers) layer.pixels->resize(baseSize);
    }
    _features.alphaTest = std::isfinite(alphaTest) ? glm::clamp(alphaTest, 0.0f, 1.0f) : 0.0f;
    loadTexture();
}

void TpcReader::loadLayers() {
    _tpc.seek(128);

    _tpc.checkCount(_numLayers);
    _layers.reserve(_numLayers);

    for (int i = 0; i < _numLayers; ++i) {
        auto pixels = std::make_shared<ByteBuffer>(_tpc.readBytes(_dataSize));

        // Ignore mip maps
        for (int j = 1; j < _numMipMaps; ++j) {
            int w, h;
            getMipMapSize(j, w, h);
            _tpc.skipBytes(getMipMapDataSize(w, h));
        }

        _layers.push_back(Texture::Layer {std::move(pixels)});
    }
}

void TpcReader::loadFeatures(const std::string &source) {
    auto pos = _tpc.position();
    auto length = _tpc.length();
    if (pos >= length) {
        return;
    }
    _txiData = _tpc.readBytes(static_cast<int>(length - pos));

    auto txi = MemoryInputStream(_txiData);
    auto reader = TxiReader();
    reader.load(txi, (source.empty() ? _resRef + ".tpc" : source) + " (embedded TXI)");

    _features = reader.features();
}

void TpcReader::loadTexture() {
    _texture = std::make_shared<Texture>(
        _resRef,
        _numLayers == kNumCubeFaces ? TextureType::CubeMap : TextureType::TwoDim,
        getTextureProperties(_usage));
    _texture->setPixels(_width, _height, getPixelFormat(), _layers);
    _texture->setFeatures(_features);
}

void TpcReader::getMipMapSize(int index, int &width, int &height) const {
    // The mip count is a byte from the file; shifting an int by 32 or more is undefined.
    int shift = glm::min(index, 31);
    width = glm::max(1, _width >> shift);
    height = glm::max(1, _height >> shift);
}

int TpcReader::getMipMapDataSize(int width, int height) const {
    int64_t size = getMipMapDataSize64(width, height);
    if (size > INT32_MAX) {
        throw ValidationException("TPC mip map is too large");
    }
    return static_cast<int>(size);
}

int64_t TpcReader::getMipMapDataSize64(int64_t width, int64_t height) const {
    if (_compressed) {
        switch (_encoding) {
        case EncodingType::RGB:
            return std::max<int64_t>(8, ((width + 3) / 4) * ((height + 3) / 4) * 8);
        case EncodingType::RGBA:
            return std::max<int64_t>(16, ((width + 3) / 4) * ((height + 3) / 4) * 16);
        default:
            break;
        }
    } else {
        switch (_encoding) {
        case EncodingType::Grayscale:
            return width * height;
        case EncodingType::RGB:
            return 3 * width * height;
        case EncodingType::RGBA:
            return 4 * width * height;
        }
    }

    throw ValidationException("Unable to compute TPC mip map size");
}

PixelFormat TpcReader::getPixelFormat() const {
    if (!_compressed) {
        switch (_encoding) {
        case EncodingType::Grayscale:
            return PixelFormat::R8;
        case EncodingType::RGB:
            return PixelFormat::RGB8;
        case EncodingType::RGBA:
            return PixelFormat::RGBA8;
        default:
            throw ValidationException("Unsupported uncompressed TPC encoding: " + std::to_string(static_cast<int>(_encoding)));
        }
    } else
        switch (_encoding) {
        case EncodingType::RGB:
            return PixelFormat::DXT1;
        case EncodingType::RGBA:
            return PixelFormat::DXT5;
        default:
            throw ValidationException("Unsupported compressed TPC encoding: " + std::to_string(static_cast<int>(_encoding)));
        }
}

} // namespace graphics

} // namespace reone
