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

#include "reone/resource/provider/textures.h"

#include "reone/system/frameperf.h"
#include "reone/system/renderdiag.h"

#include <algorithm>
#include <chrono>
#include <unordered_set>
#include <cstdio>
#include <cmath>

#include <boost/algorithm/string.hpp>

#include "reone/graphics/format/curreader.h"
#include "reone/graphics/format/ddsreader.h"
#include "reone/graphics/format/tgareader.h"
#include "reone/graphics/format/tpcreader.h"
#include "reone/graphics/format/txireader.h"
#include "reone/graphics/options.h"
#include "reone/graphics/texture.h"
#include "reone/graphics/textureutil.h"
#include "reone/graphics/types.h"
#include "reone/resource/k2merge.h"
#include "reone/resource/resources.h"
#include "reone/resource/replacementresources.h"
#include "reone/resource/container/folder.h"
#include "reone/system/exception/endofstream.h"
#include "reone/system/exception/validation.h"
#include "reone/system/logutil.h"
#include "reone/system/stream/memoryinput.h"
#include "reone/system/threadutil.h"

using namespace reone::graphics;

namespace reone {

namespace resource {

void Textures::init() {
}

void Textures::clear() {
    _cache.clear();
    _iconCache.clear();
    _surfaceCache.clear();
    ++_surfaceGeneration;
}

std::shared_ptr<Texture> Textures::get(const std::string &resRef, TextureUsage usage) {
    // "null" (MDL) and "****" (2DA) are the data's spellings of "none".
    if (resRef.empty() || resRef == "null" || resRef == "NULL" || resRef == "****") {
        return nullptr;
    }
    // The cache is keyed lower case, so look up lower case too: a mixed-case
    // name (environment maps named in material data, for one) used to miss
    // every time and reload and re-decode the texture on the main thread.
    std::string lcResRef(boost::to_lower_copy(resRef));
    auto maybeTexture = _cache.find(lcResRef);
    if (maybeTexture != _cache.end()) {
        return maybeTexture->second;
    }
    auto inserted = _cache.insert(std::make_pair(lcResRef, doGet(lcResRef, usage)));

    return inserted.first->second;
}

// K2's UI palette is green and K1's blue; icons from K2 carry the green.
// Hues from green to cyan move to K1's blue, with soft edges, so reds, greys
// and whites stay as they are.
static void shiftGreenToBlue(uint8_t &r, uint8_t &g, uint8_t &b) {
    float fr = r / 255.0f, fg = g / 255.0f, fb = b / 255.0f;
    float mx = std::max({fr, fg, fb}), mn = std::min({fr, fg, fb});
    float d = mx - mn;
    if (d < 1e-4f || mx < 1e-4f) {
        return;
    }
    float s = d / mx;
    float h;
    if (mx == fr) {
        h = std::fmod((fg - fb) / d, 6.0f);
    } else if (mx == fg) {
        h = (fb - fr) / d + 2.0f;
    } else {
        h = (fr - fg) / d + 4.0f;
    }
    h *= 60.0f;
    if (h < 0.0f) {
        h += 360.0f;
    }
    // Green and teal map to K1's icon blue (about 225 degrees), the span
    // compressed so teal does not overshoot into purple.
    float target = 225.0f + (std::clamp(h, 90.0f, 200.0f) - 160.0f) * 0.35f;
    float w = std::clamp((h - 60.0f) / 30.0f, 0.0f, 1.0f) * std::clamp((215.0f - h) / 15.0f, 0.0f, 1.0f);
    w *= std::clamp(s * 4.0f, 0.0f, 1.0f);
    if (w <= 0.0f) {
        return;
    }
    h = std::fmod(h + (target - h) * w + 360.0f, 360.0f);
    float hp = h / 60.0f;
    float c = mx * s;
    float x = c * (1.0f - std::fabs(std::fmod(hp, 2.0f) - 1.0f));
    float m = mx - c;
    float or_ = 0, og = 0, ob = 0;
    int sector = static_cast<int>(hp) % 6;
    switch (sector) {
    case 0: or_ = c; og = x; break;
    case 1: or_ = x; og = c; break;
    case 2: og = c; ob = x; break;
    case 3: og = x; ob = c; break;
    case 4: or_ = x; ob = c; break;
    default: or_ = c; ob = x; break;
    }
    r = static_cast<uint8_t>(std::lround(std::clamp(or_ + m, 0.0f, 1.0f) * 255.0f));
    g = static_cast<uint8_t>(std::lround(std::clamp(og + m, 0.0f, 1.0f) * 255.0f));
    b = static_cast<uint8_t>(std::lround(std::clamp(ob + m, 0.0f, 1.0f) * 255.0f));
}

// Decode a DXT1 or DXT5 level into BGRA8.
static ByteBuffer decodeDXT(const ByteBuffer &blocks, int width, int height, bool dxt5) {
    ByteBuffer out(static_cast<size_t>(width) * height * 4, 0);
    int bw = (width + 3) / 4, bh = (height + 3) / 4;
    size_t blockSize = dxt5 ? 16 : 8;
    auto rgb565 = [](uint16_t c, uint8_t *rgb) {
        rgb[0] = static_cast<uint8_t>(((c >> 11) & 31) * 255 / 31);
        rgb[1] = static_cast<uint8_t>(((c >> 5) & 63) * 255 / 63);
        rgb[2] = static_cast<uint8_t>((c & 31) * 255 / 31);
    };
    for (int by = 0; by < bh; ++by) {
        for (int bx = 0; bx < bw; ++bx) {
            size_t offset = (static_cast<size_t>(by) * bw + bx) * blockSize;
            if (offset + blockSize > blocks.size()) {
                return out;
            }
            auto *b = reinterpret_cast<const uint8_t *>(blocks.data()) + offset;
            uint8_t alpha[8] {};
            uint64_t alphaBits = 0;
            if (dxt5) {
                alpha[0] = b[0];
                alpha[1] = b[1];
                for (int i = 0; i < 6; ++i) {
                    alphaBits |= static_cast<uint64_t>(b[2 + i]) << (8 * i);
                }
                if (alpha[0] > alpha[1]) {
                    for (int i = 1; i < 7; ++i) {
                        alpha[1 + i] = static_cast<uint8_t>(((7 - i) * alpha[0] + i * alpha[1]) / 7);
                    }
                } else {
                    for (int i = 1; i < 5; ++i) {
                        alpha[1 + i] = static_cast<uint8_t>(((5 - i) * alpha[0] + i * alpha[1]) / 5);
                    }
                    alpha[6] = 0;
                    alpha[7] = 255;
                }
                b += 8;
            }
            uint16_t c0 = static_cast<uint16_t>(b[0] | (b[1] << 8));
            uint16_t c1 = static_cast<uint16_t>(b[2] | (b[3] << 8));
            uint8_t col[4][4];
            rgb565(c0, col[0]);
            rgb565(c1, col[1]);
            col[0][3] = col[1][3] = col[2][3] = 255;
            col[3][3] = 255;
            bool fourColors = dxt5 || c0 > c1;
            for (int k = 0; k < 3; ++k) {
                if (fourColors) {
                    col[2][k] = static_cast<uint8_t>((2 * col[0][k] + col[1][k]) / 3);
                    col[3][k] = static_cast<uint8_t>((col[0][k] + 2 * col[1][k]) / 3);
                } else {
                    col[2][k] = static_cast<uint8_t>((col[0][k] + col[1][k]) / 2);
                    col[3][k] = 0;
                }
            }
            if (!fourColors) {
                col[3][3] = 0;
            }
            uint32_t bits = b[4] | (b[5] << 8) | (b[6] << 16) | (static_cast<uint32_t>(b[7]) << 24);
            for (int py = 0; py < 4; ++py) {
                for (int px = 0; px < 4; ++px) {
                    int x = bx * 4 + px, y = by * 4 + py;
                    if (x >= width || y >= height) {
                        continue;
                    }
                    int idx = (bits >> (2 * (py * 4 + px))) & 3;
                    uint8_t *o = reinterpret_cast<uint8_t *>(out.data()) + (static_cast<size_t>(y) * width + x) * 4;
                    o[0] = col[idx][2];
                    o[1] = col[idx][1];
                    o[2] = col[idx][0];
                    o[3] = dxt5 ? alpha[(alphaBits >> (3 * (py * 4 + px))) & 7] : col[idx][3];
                }
            }
        }
    }
    return out;
}

std::shared_ptr<Texture> Textures::getIcon(const std::string &resRef, TextureUsage usage) {
    auto base = get(resRef, usage);
    if (!base || !_k1IconPalette) {
        return base;
    }
    auto *fallback = dynamic_cast<K2FallbackResources *>(&_resources);
    if (!fallback) {
        return base;
    }
    std::string key(boost::to_lower_copy(resRef));
    if (auto cached = _iconCache.find(key); cached != _iconCache.end()) {
        return cached->second;
    }
    std::shared_ptr<Texture> result = base;
    bool k1Has = fallback->primary().find(ResourceId(key, ResType::Tga)) ||
                 fallback->primary().find(ResourceId(key, ResType::Tpc));
    if (!k1Has) {
        PixelFormat format = base->pixelFormat();
        std::vector<Texture::Layer> decoded;
        if ((format == PixelFormat::DXT1 || format == PixelFormat::DXT5) && base->is2D() && !base->layers().empty() && base->layers()[0].pixels) {
            decoded.push_back(Texture::Layer {std::make_shared<ByteBuffer>(decodeDXT(*base->layers()[0].pixels, base->width(), base->height(), format == PixelFormat::DXT5))});
            format = PixelFormat::BGRA8;
        }
        const auto &sourceLayers = decoded.empty() ? base->layers() : decoded;
        bool bgr = format == PixelFormat::BGR8 || format == PixelFormat::BGRA8;
        bool rgb = format == PixelFormat::RGB8 || format == PixelFormat::RGBA8;
        if ((bgr || rgb) && base->is2D() && !sourceLayers.empty()) {
            int stride = (format == PixelFormat::BGRA8 || format == PixelFormat::RGBA8) ? 4 : 3;
            std::vector<Texture::Layer> layers;
            for (const auto &layer : sourceLayers) {
                auto pixels = std::make_shared<ByteBuffer>(*layer.pixels);
                for (size_t i = 0; i + stride <= pixels->size(); i += stride) {
                    auto *p = reinterpret_cast<uint8_t *>(pixels->data() + i);
                    if (bgr) {
                        shiftGreenToBlue(p[2], p[1], p[0]);
                    } else {
                        shiftGreenToBlue(p[0], p[1], p[2]);
                    }
                }
                layers.push_back(Texture::Layer {std::move(pixels)});
            }
            auto copy = std::make_shared<Texture>(base->name(), base->type(), getTextureProperties(usage));
            copy->setFeatures(base->features());
            copy->setPixels(base->width(), base->height(), format, std::move(layers));
            copy->init();
            result = std::move(copy);
        } else {
            warn("K2 icon not recoloured (pixel format " + std::to_string(static_cast<int>(format)) + "): " + resRef, LogChannel::Graphics);
        }
    }
    _iconCache[key] = result;
    return result;
}

// Runtime-only enhancement. Keep the texture's UV domain, TXI, and alpha.
// Four-tap cubic reconstruction at texel centres, bounded by the adjacent
// pair to suppress bright halos. No repacking or shifting atlas tiles.
static void enhanceCitadel(Texture &tex, const std::string &key) {
    static const std::unordered_set<std::string> displays = {
        "leh_scre01","leh_scre02","leh_scre03","leh_panel01","tel_mon1","tel_mon2","tel_hcmp"
    };
    static const std::unordered_set<std::string> surfaces = {
        "tel_hf1","tel_hf2","tel_hf3","tel_hf4","tel_hf5","tel_hf6",
        "tel_hw1","tel_hw2","tel_hw3","tel_hw4","tel_hw5","tel_hw6","tel_hw7","tel_hw8","tel_hw9","tel_hw10",
        "tel_hcl1","tel_hcl2","tel_hcl3","tel_hbms","tel_hbms2","tel_hbms3",
        "tel_fl01","tel_fl02","tel_fl04","tel_fl05","tel_fl06","tel_fl08",
        "tel_wl01","tel_wl03","tel_wl05","tel_wl06","tel_wl07","tel_wl11","tel_wl12",
        "tel_tr01","tel_tr02","tel_tr04","tel_tr08","tel_dor14",
        "tel_bars","tel_cbx","tel_cp01","tel_drd","tel_flft","tel_hdf",
        "tel_hjk","tel_hjk2","tel_hjk3","tel_hl1","tel_hl2","tel_hl5",
        "tel_hs","tel_hscf","tel_hsn1","tel_hsn2","tel_hsn3","tel_hsn4",
        "tel_hsn5","tel_hsn6","tel_hsn7","tel_hsn8","tel_ht1","tel_hw1_na",
        "tel_hw3_na","tel_ja04","tel_ja11","tel_ja16","tel_ja18","tel_ja22",
        "tel_lt02","tel_lt03","tel_nwn2","tel_nwn3","tel_ram2","tel_ramp",
        "tel_tr07","tel_wl04","tel_gr03","tel_gr04","tel_flwr","tel_nelp",
        "tel_rock03","tel_rock07","tel_bscn","tel_tr03","tel_wl13","tel_nshtl",
        "tel_sshtl","tel_fr8tr","tel_bbrds","tel_bbrds3","tel_bbrds4","tel_stl1",
        "tel_stl2","tel_stl3","tel_stl4","tel_stl5","tel_stl6","tel_stl7",
        "tel_bra01","tel_dirt","tel_grass","tel_grassdirt","tel_grss02","tel_grss3",
        "tel_rock","tel_rock02","tel_sand01","tel_sand02","tel_sand04","tel_sand05",
        "tel_shutin","tel_trunk01","tel_dor5","tel_gr01","tel_gr02","tel_tr05",
        "tel_tr06","tel_wl02","tel_wl08","tel_wl09","tel_wl10","tel_fl07",
        "tel_hut","tel_mont","tel_shutcrsh","tel_snw","tel_snwa","tel_snwb",
        "tel_snwc","tel_snwd","tel_snw2","tel_fl03","tel_fl09","tel_ja01",
        "tel_ja02","tel_ja03","tel_ja05","tel_ja06","tel_ja07","tel_ja08",
        "tel_ja11a","tel_ja12","tel_ja13","tel_ja14","tel_ja17","tel_ja19",
        "tel_ja20","tel_ja23","tel_pip","tel_tap"
    };
    const bool screen=displays.count(key)!=0;
    if(!screen && !surfaces.count(key)) return;
    const int n=tex.width(), N=2048;
    const bool dxt5=tex.pixelFormat()==PixelFormat::DXT5;
    if((n!=128 && n!=256 && n!=512 && n!=1024) || n!=tex.height() || !tex.is2D() ||
        tex.layers().size()!=1 || !tex.layers()[0].pixels ||
        tex.features().procedureType!=Texture::ProcedureType::Invalid ||
        (!dxt5 && tex.pixelFormat()!=PixelFormat::DXT1)) return;
    auto &data=*tex.layers()[0].pixels;
    if(data.size()<size_t(n*n/(dxt5?1:2)))return;
    auto input=decodeDXT(data,n,n,dxt5);
    auto src=reinterpret_cast<const uint8_t*>(input.data());
    // DXT1 is opaque in MeshSceneNode::isTransparent. Adding alpha
    // routes entire walls through OIT and drops their depth writes.
    const int stride=dxt5?4:3;
    const bool satin=dxt5 && (key.rfind("tel_hw",0)==0 || key.rfind("tel_sand",0)==0 || key=="tel_grss02") &&
                     !tex.features().envmapTexture.empty();
    // Tileable relief noise at several scales. Never feed detail into alpha.
    const bool rock=key.rfind("tel_rock",0)==0 || key=="tel_mont";
    const bool soil=key.rfind("tel_sand",0)==0 || key=="tel_dirt";
    const bool grass=key=="tel_grass" || key=="tel_grassdirt";
    const bool snow=key.rfind("tel_snw",0)==0;
    const bool bark=key=="tel_trunk01";
    const bool terrain=rock||soil||grass||snow||bark;
    auto noise=[](int x,int y,int sx,int sy){
        auto h=[](int x,int y){
            unsigned u=(x*73856093u)^(y*19349663u);
            u^=u>>16;u*=0x7feb352du;u^=u>>15;
            return (u&65535)/65535.f-.5f;
        };
        int i=x/sx,j=y/sy,ii=(i+1)%(2048/sx),jj=(j+1)%(2048/sy);
        float tx=float(x%sx)/sx,ty=float(y%sy)/sy;
        tx*=tx*(3-2*tx);ty*=ty*(3-2*ty);
        return (1-ty)*((1-tx)*h(i,j)+tx*h(ii,j))+ty*((1-tx)*h(i,jj)+tx*h(ii,jj));
    };
    auto output=std::make_shared<ByteBuffer>(N*N*stride);
    auto dst=reinterpret_cast<uint8_t*>(output->data());
    struct Tap {int i[4];float a,b,c,d;};
    std::vector<Tap> axis(N);
    for(int k=0;k<N;++k){
        float pos=(k+.5f)*n/N-.5f;
        int j=int(std::floor(pos));
        float t=pos-j, u=1-t;
        auto &p=axis[k];
        for(int m=0;m<4;++m)p.i[m]=screen?std::clamp(j+m-1,0,n-1):((j+m-1+n)%n);
        p.a=-.5f*t*u*u; p.d=-.5f*u*t*t;
        p.b=1-2.5f*t*t+1.5f*t*t*t; p.c=1-p.a-p.b-p.d;
    }
    auto blend=[](float a,float b,float c,float d,const Tap &p){
        return std::clamp(a*p.a+b*p.b+c*p.c+d*p.d,std::min(b,c),std::max(b,c));
    };
    std::vector<float> line(n*N*4);
    for(int y=0;y<n;++y){
        auto row=src+y*n*4;
        for(int x=0;x<N;++x){
            auto &p=axis[x];
            for(int c=0;c<4;++c){
                auto r=row+c;
                line[(y*N+x)*4+c]=blend(r[p.i[0]*4],r[p.i[1]*4],r[p.i[2]*4],r[p.i[3]*4],p);
            }
        }
    }
    for(int y=0;y<N;++y){
        auto &p=axis[y];
        auto a=line.data()+p.i[0]*N*4,b=line.data()+p.i[1]*N*4,c=line.data()+p.i[2]*N*4,d=line.data()+p.i[3]*N*4;
        float scan=screen?(.045f*std::cos(y*1.57079633f)):0;
        for(int x=0;x<N;++x){
            unsigned hash=(x*73856093u)^(y*19349663u);
            hash^=hash>>16;hash*=0x7feb352du;hash^=hash>>15;
            float grain=screen?0.f:(float(hash&255)/255-.5f)*8;
            if(terrain){
                if(rock) grain=grain*1.65f+noise(x,y,4,4)*17+noise(x,y,16,8)*14+noise(x,y,32,32)*7;
                if(soil) grain=grain*1.75f+noise(x,y,2,2)*12+noise(x,y,8,8)*8;
                if(grass) grain=grain*1.4f+noise(x,y,2,8)*18+noise(x,y,8,4)*10;
                if(bark) grain+=noise(x,y,4,32)*18+noise(x,y,2,8)*11;
                if(snow) grain=grain*.65f+noise(x,y,4,4)*6+noise(x,y,32,8)*5;
            }
            for(int ch=0;ch<stride;++ch){
                int j=4*x+ch;
                float v=blend(a[j],b[j],c[j],d[j],p);
                if(ch!=3){
                    float adjacent=(a[j]+d[j]+b[4*(screen?std::max(0,x-N/n):(x+N-N/n)%N)+ch]+c[4*(screen?std::min(N-1,x+N/n):(x+N/n)%N)+ch])*.25f;
                    v+=std::clamp((v-adjacent)*(screen?.18f:.34f),-9.f,9.f)+scan*v+grain*std::min(1.f,v/40);
                }
                // Metal shaders read inverse alpha as the reflection weight.
                if(ch==3 && satin) v=255.f-(255.f-v)*.25f;
                dst[(y*N+x)*stride+ch]=uint8_t(std::clamp(v+.5f,0.f,255.f));
            }
        }
    }
    tex.setPixels(N,N,dxt5?PixelFormat::BGRA8:PixelFormat::BGR8,Texture::Layer{std::move(output)});
    std::fprintf(stderr,"HD2K %s %d -> %d channels=%d satin=%d\n",key.c_str(),n,tex.width(),stride,int(satin));
}

std::shared_ptr<Texture> Textures::doGet(const std::string &resRef, TextureUsage usage) {
    if(resRef=="fb_tel_flora"||resRef=="fb_tel_fill"){
        const uint8_t palette[][3]={{117,117,43},{96,128,55},{124,151,72},{72,123,76},{149,172,90},
            {252,177,49},{255,224,87},{255,92,55},{255,137,62},{245,233,200},{255,250,242},{255,155,28}};
        int w=384,h=32;
        auto pixels=std::make_shared<ByteBuffer>(w*h*3);
        auto dst=reinterpret_cast<uint8_t*>(pixels->data());
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)for(int c=0;c<3;c++)
            dst[(y*w+x)*3+c]=resRef=="fb_tel_fill"?153:uint8_t(palette[x/32][c]*(.23f+.77f*y/(h-1)));
        auto t=std::make_shared<Texture>(resRef,TextureType::TwoDim,getTextureProperties(usage));
        t->setPixels(w,h,PixelFormat::RGB8,Texture::Layer{std::move(pixels)});
        t->init();
        return t;
    }

    frameperf::Scope perfScope(frameperf::Phase::Resource, resRef);
    std::shared_ptr<Texture> texture;
    std::optional<Texture::Features> features;

    // A bad override may shadow another mod or the original archive. Only
    // retry decode errors. GPU failures and unrelated exceptions must surface.
    bool recovering = false;
    std::string imageSource, metadataSource;
    auto read = [&](ResType type, auto decode) {
        ResourceId id(resRef, type);
        auto attempt = [&](ByteBuffer &bytes, const std::string &source) {
            auto reject = [&](const std::string &why) {
                warn("Texture " + source + " skipped: " + why + ". Trying next source.", LogChannel::Render);
                recovering = true;
            };
            try {
                MemoryInputStream stream(bytes);
                if (!decode(stream, source)) return false;
                if (recovering) {
                    info("Texture fallback loaded: " + source, LogChannel::Render);
                    recovering = false;
                }
                return true;
            } catch (const ValidationException &e) {
                reject(e.what());
            } catch (const EndOfStreamException &e) {
                reject(e.what());
            }
            return false;
        };
        auto replacement = dynamic_cast<ReplacementResources *>(&_resources);
        auto mounts = replacement ? replacement->textureMounts(id) : dynamic_cast<Resources *>(&_resources);
        if (!mounts) {
            if (auto resource = _resources.find(id)) attempt(resource->data, id.string());
            return;
        }
        for (auto &entry : mounts->containers()) {
            auto data = entry.provider->findResourceData(id);
            if (!data) continue;
            frameperf::countResourceLoad();
            auto folder = dynamic_cast<FolderResourceContainer *>(entry.provider.get());
            if (attempt(*data, folder ? folder->sourcePath(id) : id.string())) break;
        }
    };
    read(ResType::Txi, [&](auto &stream, const auto &source) {
        TxiReader reader;
        if (!reader.load(stream, source)) return false;
        features = reader.features();
        metadataSource = source;
        return true;
    });
    read(ResType::Tga, [&](auto &stream, const auto &source) {
        TgaReader reader(stream, resRef, usage);
        reader.load();
        texture = reader.texture();
        imageSource = source;
        return bool(texture);
    });
    if (!texture) {
        read(ResType::Tpc, [&](auto &stream, const auto &source) {
            TpcReader reader(stream, resRef, usage);
            reader.load(source);
            texture = reader.texture();
            if (texture) enhanceCitadel(*texture, resRef);
            imageSource = source;
            return bool(texture);
        });
    }

    if (texture) {
        if (features) {
            // A sidecar changing blending should not disable an embedded cycle.
            const auto &embedded = texture->features();
            if (embedded.procedureType == Texture::ProcedureType::Cycle &&
                features->procedureType == Texture::ProcedureType::Invalid) {
                features->procedureType = embedded.procedureType;
                features->numX = embedded.numX;
                features->numY = embedded.numY;
                features->fps = embedded.fps;
            }
            features->alphaTest = texture->features().alphaTest;
        } else {
            features = texture->features();
            metadataSource = imageSource;
        }
        if (features->procedureType != Texture::ProcedureType::Invalid) {
            int x = features->numX, y = features->numY;
            if (x < 1 || y < 1 || x > texture->width() || y > texture->height() ||
                int64_t(x) * y > 2048 || ((x > 1 || y > 1) && texture->layers().size() != 1)) {
                warn("Texture " + metadataSource + " invalid animation grid " +
                     std::to_string(x) + "x" + std::to_string(y) + ", using static image", LogChannel::Render);
                features->procedureType = Texture::ProcedureType::Invalid;
                features->numX = features->numY = 1;
            } else if (x > 1 || y > 1) {
                convertGridTextureToArray(*texture, x, y);
            }
        }
        texture->setFeatures(*features);
        texture->setAnisotropy(std::max(1.0f, exp2f(static_cast<float>(_options.anisotropicFiltering))));
        texture->init();
    } else {
        warn("Texture not found: " + resRef, LogChannel::Graphics);
        renderdiag::report("texture", resRef, "Texture not found: " + resRef);
    }

    return texture;
}

ITextures::SurfaceDetailState Textures::surfaceDetail() {
    if (_options.normalMaps != _surfaceEnabled ||
        _options.normalMapTest != _surfaceTest ||
        _options.normalMapFolder != _surfaceFolder) {
        _surfaceEnabled = _options.normalMaps;
        _surfaceTest = _options.normalMapTest;
        _surfaceFolder = _options.normalMapFolder;
        _surfaceCache.clear();
        _surfaceFound = 0;
        _surfaceMissing = 0;
        _surfaceMissingSample.clear();
        _surfaceRejected = 0;
        _surfaceLoadMicros = 0;
        ++_surfaceGeneration;
    }
    SurfaceDetailState state;
    state.generation = _surfaceGeneration;
    state.enabled = _surfaceEnabled;
    state.strength = glm::clamp(_options.normalMapStrength, 0.0f, 1.0f);
    return state;
}

std::shared_ptr<Texture> Textures::getSurfaceMap(const std::string &texture, surfacedetail::MapKind kind) {
    if (!surfaceDetail().enabled || texture.empty()) {
        return nullptr;
    }
    auto key = surfacedetail::mapFileName(texture, kind);
    auto it = _surfaceCache.find(key);
    if (it != _surfaceCache.end()) {
        return it->second;
    }
    auto start = std::chrono::steady_clock::now();
    auto map = loadSurfaceMap(texture, kind);
    _surfaceLoadMicros += std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
    _surfaceCache.insert({key, map});
    return map;
}

std::shared_ptr<Texture> Textures::loadSurfaceMap(const std::string &texture, surfacedetail::MapKind kind) {
    auto name = surfacedetail::mapFileName(texture, kind);
    std::shared_ptr<Texture> map;
    if (_surfaceTest) {
        static constexpr int kTestMapSize = 256;
        auto rgba = kind == surfacedetail::MapKind::Normal
                        ? surfacedetail::proceduralNormalMap(texture, kTestMapSize)
                        : surfacedetail::proceduralMaterialMap(texture, kTestMapSize);
        auto pixels = std::make_shared<ByteBuffer>(rgba.begin(), rgba.end());
        map = std::make_shared<Texture>(name, TextureType::TwoDim, getTextureProperties(TextureUsage::BumpMap));
        map->setPixels(kTestMapSize, kTestMapSize, PixelFormat::RGBA8, Texture::Layer {std::move(pixels)});
    } else {
        // Only ever read: the folder is the player's own, outside the game install.
        auto found = surfacedetail::findMapFile(_surfaceFolder, texture, kind);
        if (!found) {
            ++_surfaceMissing;
            if (_surfaceMissingSample.size() < 8) {
                _surfaceMissingSample.push_back(name);
            }
            return nullptr;
        }
        const auto &path = *found;
        try {
            std::ifstream file(path, std::ios::binary);
            ByteBuffer bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            auto stream = MemoryInputStream(bytes);
            if (path.extension() == ".dds") {
                auto reader = DdsReader(stream, name, TextureUsage::BumpMap, Texture::supportsBC7());
                reader.load();
                map = reader.texture();
            } else {
                auto reader = TgaReader(stream, name, TextureUsage::BumpMap);
                reader.load();
                map = reader.texture();
            }
        } catch (const std::exception &ex) {
            warn("Surface map not loaded: " + path.string() + ": " + ex.what(), LogChannel::Graphics);
            map = nullptr;
        }
        if (!map || !map->is2D() || map->isGrayscale()) {
            // A height map or a cube map is not a tangent-space map: the
            // surface keeps its plain normal.
            ++_surfaceRejected;
            return nullptr;
        }
    }
    map->setAnisotropy(std::max(1.0f, exp2f(static_cast<float>(_options.anisotropicFiltering))));
    map->init();
    ++_surfaceFound;
    return map;
}

std::string Textures::surfaceDetailJson() {
    auto state = surfaceDetail();
    const auto &tangents = surfacedetail::tangentStats();
    std::string folder = _surfaceFolder;
    boost::replace_all(folder, "\\", "/");
    boost::replace_all(folder, "\"", "'");
    std::string sample;
    for (const auto &name : _surfaceMissingSample) {
        sample += (sample.empty() ? "\"" : ",\"") + name + "\"";
    }
    return str(boost::format("{\"enabled\":%d,\"test\":%d,\"strength\":%g,\"folder\":\"%s\",\"generation\":%d,"
                             "\"found\":%d,\"missing\":%d,\"rejected\":%d,\"load_ms\":%.3f,"
                             "\"tangent_meshes\":%d,\"tangent_vertices\":%d,\"tangent_ms\":%.3f,\"missing_sample\":[%s]}") %
               (state.enabled ? 1 : 0) % (_surfaceTest ? 1 : 0) % state.strength % folder % state.generation %
               _surfaceFound % _surfaceMissing % _surfaceRejected % (_surfaceLoadMicros / 1000.0) %
               tangents.meshes % tangents.vertices % (tangents.micros / 1000.0) % sample);
}

void Textures::applyAnisotropy() {
    float anisotropy = std::max(1.0f, exp2f(static_cast<float>(_options.anisotropicFiltering)));
    for (auto &[resRef, texture] : _cache) {
        if (texture) {
            texture->applyAnisotropy(anisotropy);
        }
    }
}

} // namespace resource

} // namespace reone
