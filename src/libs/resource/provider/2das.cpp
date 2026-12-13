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

#include "reone/resource/provider/2das.h"

#include "reone/resource/format/2dareader.h"
#include "reone/resource/resources.h"
#include "reone/system/stream/memoryinput.h"

namespace reone {

namespace resource {

std::shared_ptr<TwoDA> TwoDAs::get(const std::string &resRef) {
    return _cache.getOrAdd(resRef, [this, &resRef]() {
        auto res = _resources.find(ResourceId(resRef, ResType::TwoDA));
        if (!res) {
            return std::shared_ptr<TwoDA>();
        }
        MemoryInputStream stream(res->data);
        TwoDAReader reader(stream);
        reader.load();
        auto table = reader.twoDA();
        const char *patch = resRef == "placeables" ? "ms_placeables" :
                            resRef == "visualeffects" ? "ms_vfx" : nullptr;
        if (!patch) return table;
        auto additions = _resources.find(ResourceId(patch, ResType::TwoDA));
        if (!additions) return table;
        MemoryInputStream patchStream(additions->data);
        TwoDAReader patchReader(patchStream);
        patchReader.load();
        const auto extra = patchReader.twoDA();
        if (table->columns() != extra->columns()) return table;
        auto rows = table->rows();
        for (const auto &row : extra->rows()) {
            if ((resRef == "placeables" && row.label != std::to_string(rows.size())) ||
                (resRef == "visualeffects" && table->indexByLabel(row.label) != -1)) return table;
            rows.push_back(row);
        }
        return std::make_shared<TwoDA>(table->columns(), std::move(rows));
    });
}

} // namespace resource

} // namespace reone
