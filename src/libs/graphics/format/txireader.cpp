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

#include "reone/graphics/format/txireader.h"

#include "reone/system/logutil.h"
#include "reone/system/stream/input.h"
#include "reone/system/textparse.h"
#include "reone/system/textreader.h"

namespace reone {

namespace graphics {

bool TxiReader::load(IInputStream &in, const std::string &source) {
    auto reader = TextReader(in);
    int lineNo = 0, rejected = 0;
    bool accepted = false;
    while (auto line = reader.readLine()) {
        ++lineNo;
        if (lineNo == 1 && line->compare(0, 3, "\xef\xbb\xbf") == 0) line->erase(0, 3);
        auto end = std::min(line->find('\0'), line->find("//"));
        if (end != std::string::npos) line->resize(end);
        boost::trim(*line);
        if (line->empty() || line->front() == '#' || line->front() == ';') continue;
        std::vector<std::string> tokens;
        boost::split(tokens, *line, boost::is_space(), boost::token_compress_on);
        try {
            processLine(tokens);
            accepted = true;
        } catch (const ValidationException &e) {
            if (++rejected <= 8)
                warn("Texture metadata " + source + " line " + std::to_string(lineNo) +
                     " [" + tokens.front().substr(0, 48) + "] skipped: " + e.what(), LogChannel::Render);
            // Do not shift font glyph indices after a malformed coordinate.
            if (_state != State::None) throw;
        }
    }
    if (_state != State::None) throw ValidationException("Incomplete TXI coordinate table");
    return accepted;
}

static Texture::ProcedureType parseProcedureType(const std::string &str) {
    Texture::ProcedureType result = Texture::ProcedureType::Invalid;
    if (str == "cycle") {
        result = Texture::ProcedureType::Cycle;
    } else if (str == "arturo") {
        result = Texture::ProcedureType::Arturo;
    } else if (str == "water") {
        result = Texture::ProcedureType::Water;
    } else {
        throw ValidationException("Invalid procedure type: " + str);
    }
    return result;
}

void TxiReader::processLine(const std::vector<std::string> &tokens) {
    std::string key;
    glm::vec3 vec;

    switch (_state) {
    case State::None:
        key = boost::to_lower_copy(tokens[0]);
        if (key == "blending") {
            _features.blending = parseBlending(tokenAt(tokens, 1));
        } else if (key == "wateralpha") {
            _features.waterAlpha = parseFloat(tokenAt(tokens, 1));
        } else if (key == "cube") {
            _features.cube = parseInt(tokenAt(tokens, 1)) != 0;
        } else if (key == "envmaptexture") {
            _features.envmapTexture = tokenAt(tokens, 1);
        } else if (key == "bumpyshinytexture") {
            _features.bumpyShinyTexture = tokenAt(tokens, 1);
        } else if (key == "bumpmaptexture") {
            _features.bumpmapTexture = tokenAt(tokens, 1);
        } else if (key == "bumpmapscaling") {
            _features.bumpMapScaling = parseFloat(tokenAt(tokens, 1));
        } else if (key == "numchars") {
            _features.numChars = parseInt(tokenAt(tokens, 1));
        } else if (key == "fontheight") {
            _features.fontHeight = parseFloat(tokenAt(tokens, 1));
        } else if (key == "spacingr") {
            _features.spacingR = parseFloat(tokenAt(tokens, 1));
        } else if (key == "upperleftcoords") {
            _upperLeftCoordCount = parseInt(tokenAt(tokens, 1));
            reserveBounded(_features.upperLeftCoords, _upperLeftCoordCount);
            if (_upperLeftCoordCount > 0) _state = State::UpperLeftCoords;
        } else if (key == "lowerrightcoords") {
            _lowerRightCoordCount = parseInt(tokenAt(tokens, 1));
            reserveBounded(_features.lowerRightCoords, _lowerRightCoordCount);
            if (_lowerRightCoordCount > 0) _state = State::LowerRightCoords;
        } else if (key == "proceduretype") {
            _features.procedureType = parseProcedureType(boost::to_lower_copy(tokenAt(tokens, 1)));
        } else if (key == "numx") {
            _features.numX = parseInt(tokenAt(tokens, 1));
        } else if (key == "numy") {
            _features.numY = parseInt(tokenAt(tokens, 1));
        } else if (key == "fps") {
            _features.fps = parseInt(tokenAt(tokens, 1));
        } else if (key == "decal") {
            _features.decal = parseInt(tokenAt(tokens, 1)) != 0;
        }
        break;

    case State::UpperLeftCoords:
        vec = glm::vec3(
            parseDouble(tokenAt(tokens, 0)),
            parseDouble(tokenAt(tokens, 1)),
            parseDouble(tokenAt(tokens, 2)));

        _features.upperLeftCoords.push_back(vec);
        if (_features.upperLeftCoords.size() == _upperLeftCoordCount) {
            _state = State::None;
        }
        break;

    case State::LowerRightCoords:
        vec = glm::vec3(
            parseDouble(tokenAt(tokens, 0)),
            parseDouble(tokenAt(tokens, 1)),
            parseDouble(tokenAt(tokens, 2)));

        _features.lowerRightCoords.push_back(vec);
        if (_features.lowerRightCoords.size() == _lowerRightCoordCount) {
            _state = State::None;
        }
        break;
    }
}

Texture::Blending TxiReader::parseBlending(const std::string &s) const {
    auto lc = boost::to_lower_copy(s);
    if (lc == "default") {
        return Texture::Blending::Default;
    } else if (lc == "additive") {
        return Texture::Blending::Additive;
    } else if (lc == "punchthrough") {
        return Texture::Blending::PunchThrough;
    } else {
        throw ValidationException("Unsupported blending: " + lc);
    }
}

} // namespace graphics

} // namespace reone
