"""Build a private Midnight Signal module from files on this machine."""

import argparse
import json
import os
import re
import struct
import subprocess
from datetime import datetime
from pathlib import Path
from uuid import UUID
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

from pykotor.common.language import Language, LocalizedString
from pykotor.common.misc import ResRef
from pykotor.extract.installation import Installation, SearchLocation
from pykotor.resource.formats.bwm import read_bwm
from pykotor.resource.formats.erf import ERF, ERFType, write_erf
from pykotor.resource.formats.gff import GFFList, bytes_gff, read_gff
from pykotor.resource.formats.lyt import read_lyt
from pykotor.resource.formats.rim import read_rim
from pykotor.resource.formats.tlk import TLK, read_tlk, write_tlk
from pykotor.resource.generics.dlg import DLG, DLGEntry, DLGLink, DLGReply, bytes_dlg
from pykotor.resource.type import ResourceType as T

from staging import add_staging
from cinematics import add_cinematics


ROOT = Path(__file__).resolve().parent
CONTENT = ROOT / "content"
SOURCE_AREA = "262tel"
MODULE = "fb_midnight"


def add_strings(game, destination, language, stations, lines, production=False):
    talk = TLK() if production else read_tlk(game / "dialog.tlk")
    side = 0 if language == "en" else 1
    talk.language = Language.ENGLISH if side == 0 else Language.RUSSIAN
    refs = {key: talk.add(pair[side]) for key, pair in lines.items()}
    for station in stations:
        refs[station["tag"]] = talk.add(station[language])
    refs["engineer"] = talk.add("Outpost engineer" if side == 0 else "Инженер аванпоста")
    refs["pilot"] = talk.add("Shuttle pilot" if side == 0 else "Пилот шаттла")
    refs["passenger"] = talk.add("Rescued passenger" if side == 0 else "Спасённый пассажир")
    refs["title"] = talk.add("Midnight Signal" if side == 0 else "Полуночный сигнал")
    # Append optional text so existing mission string IDs stay stable.
    if "intro_call" in lines:
        extra = json.loads((CONTENT / "cinematics/gnomes.json").read_text(encoding="utf-8"))["lines"]
        assert not refs.keys() & extra.keys()
        refs.update({key: talk.add(pair[side]) for key, pair in extra.items()})
        lines = lines | extra
    destination.parent.mkdir(parents=True, exist_ok=True)
    write_tlk(talk, destination)
    decoded = read_tlk(destination)
    for key, pair in lines.items():
        assert decoded.entries[refs[key]].text == pair[side], key
    if language == "ru":
        use_private_utf8_table(destination)
    return {key: 0x10000000 | value for key, value in refs.items()} if production else refs


def use_private_utf8_table(path):
    # This engine build has no Russian TLK code-page mapping. Its multibyte
    # reader passes text through unchanged. Use that reader in the private
    # game view and preserve the original entry flags and voice references.
    data = path.read_bytes()
    _, count, text_start = struct.unpack_from("<III", data, 8)
    entries = bytearray(data[:text_start])
    payload = bytearray()
    struct.pack_into("<I", entries, 8, int(Language.JAPANESE))
    for row in range(count):
        fields = 20 + 40 * row + 28
        offset, size = struct.unpack_from("<II", entries, fields)
        text = data[text_start + offset:text_start + offset + size].decode("cp1251").encode("utf-8")
        struct.pack_into("<II", entries, fields, len(payload), len(text))
        payload.extend(text)
    path.write_bytes(entries + payload)


def add_gff(archive, resref, kind, gff):
    archive.set_data(resref, kind, bytes_gff(gff, kind))


def verify_station_floors(game, stations, align=False):
    installation = Installation(game)
    location = [SearchLocation.CHITIN]
    layout = read_lyt(installation.resource(SOURCE_AREA, T.LYT, location).data)
    walkable = []
    for room in layout.rooms:
        resource = installation.resource(room.model, T.WOK, location)
        if resource:
            walkable.extend(read_bwm(resource.data).walkable_faces())
    for station in stations:
        x, y, z = (station[axis] for axis in ("x", "y", "z"))
        heights = []
        for face in walkable:
            a, b, c = face.v1, face.v2, face.v3
            area = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y)
            if abs(area) < 1e-8:
                continue
            u = ((b.y - c.y) * (x - c.x) + (c.x - b.x) * (y - c.y)) / area
            v = ((c.y - a.y) * (x - c.x) + (a.x - c.x) * (y - c.y)) / area
            w = 1 - u - v
            floor_z = u * a.z + v * b.z + w * c.z
            if min(u, v, w) >= -1e-6 and abs(z - floor_z) < .3:
                heights.append(floor_z)
        if not heights:
            raise ValueError(f"Station is outside the walkable floor: {station['tag']}")
        if align:
            station["z"] = min(heights, key=lambda floor_z: abs(floor_z - z))
    print(f"Verified walkable floor below {len(stations)} stations")


def build_recording_dialogue(refs, speaker):
    def node(kind, line):
        result = kind()
        result.text = LocalizedString(refs[line])
        result.plot_index = -1
        result.plot_xp_percentage = 0.0
        return result

    dialogue = DLG()
    preface = node(DLGEntry, speaker["prelude"])
    invitation = node(DLGReply, "chapter_record")
    message = node(DLGEntry, speaker["message"])
    message.script1 = ResRef("ms_use")
    message.links = [DLGLink(node(DLGReply, "chapter_end"), 0)]
    invitation.links = [DLGLink(message, 0)]
    preface.links = [DLGLink(invitation, 0), DLGLink(node(DLGReply, "chapter_later"), 1)]
    dialogue.starters = [DLGLink(node(DLGEntry, "chapter_recorded"), 0), DLGLink(preface, 1),
                         DLGLink(node(DLGEntry, "chapter_waiting"), 2)]
    dialogue.starters[0].active1 = ResRef("ms_bm_recorded")
    dialogue.starters[1].active1 = ResRef("ms_bm_live")
    return bytes_dlg(dialogue, file_format=T.DLG)


def add_broadcast_journal(game, override, refs, production):
    if production:
        from pykotor.resource.formats.gff import GFF, GFFContent
        journal = GFF(GFFContent.JRL)
        journal.root.set_list("Categories", GFFList())
    else:
        retail = Installation(game).resource("global", T.JRL, [SearchLocation.CHITIN])
        journal = read_gff(retail.data)
    quest = journal.root.get("Categories").add(0)
    quest.set_string("Tag", "ms_before_midnight")
    quest.set_locstring("Name", LocalizedString(refs["title" if "journal_finale_done" in refs else "chapter_title"]))
    quest.set_uint32("PlanetID", 0)
    quest.set_uint32("PlotIndex", 0xFFFFFFFF)
    quest.set_uint32("Priority", 1)
    entries = GFFList()
    states = [(10, "chapter_tasks"), (20, "chapter_need_power"), (30, "chapter_need_messages"),
              (40, "chapter_mix"), (50, "chapter_schedule")]
    if "journal_finale_done" in refs:
        states[0:0] = [(1, "intro_objective"), (2, "journal_need_heat"), (3, "journal_need_radio"),
                       (4, "first"), (5, "journal_clear_runway")]
        states.append((60, "journal_finale_done"))
    for state, line in states:
        entry = entries.add(0)
        entry.set_uint32("ID", state)
        entry.set_uint16("End", int(state == states[-1][0]))
        entry.set_locstring("Text", LocalizedString(refs[line]))
        entry.set_single("XP_Percentage", 0.0)
    quest.set_list("EntryList", entries)
    if "gn_title" in refs:
        optional = [
            ("ms_whiteout", "gn_trail", 4, ("gn_pad", "gn_west", "gn_thaw", "gn_happy")),
            ("ms_clutter", "gn_lost", 3, ("gn_look", "gn_paper", "gn_return")),
            ("ms_gnomes", "gn_title", 5, ("gn_find", "gn_trace", "gn_duet", "gn_vote", "gn_endguard", "gn_endchef")),
            ("ms_santa", "gn_santa", 4, ("gn_snowj", "gn_compassj", "gn_holidayj", "gn_santadone")),
        ]
        for tag, title, end_state, lines in optional:
            side = journal.root.get("Categories").add(0)
            side.set_string("Tag", tag)
            side.set_locstring("Name", LocalizedString(refs[title]))
            side.set_uint32("PlanetID", 0)
            side.set_uint32("PlotIndex", 0xFFFFFFFF)
            side.set_uint32("Priority", 0)
            pages = GFFList()
            for state, line in enumerate(lines, 1):
                page = pages.add(0)
                page.set_uint32("ID", state)
                page.set_uint16("End", int(state >= end_state))
                page.set_locstring("Text", LocalizedString(refs[line]))
                page.set_single("XP_Percentage", 0.0)
            side.set_list("EntryList", pages)
    (override / ("ms_journal.jrl" if production else "global.jrl")).write_bytes(bytes_gff(journal, T.JRL))


def build_module(game, mod_path, script_output, compiler, stations, refs, finale_open, rescue=None,
                 tree_preview=False, chapter=None, production=False, cinematic=False, qa_open=False):
    mod = ERF(ERFType.MOD)
    modules = game / "Modules"
    source = read_rim(modules / f"{SOURCE_AREA}.rim")
    supplemental = read_rim(modules / f"{SOURCE_AREA}_s.rim")
    panels = read_rim(modules / "101per_s.rim")
    area = read_gff(source.get(SOURCE_AREA, T.ARE))
    area.root.set_resref("OnEnter", "")
    area.root.set_string("Tag", MODULE)
    area.root.set_locstring("Name", LocalizedString(refs["title"]))
    area.root.set_uint32("DynAmbientColor", 3946819)
    add_gff(mod, SOURCE_AREA, T.ARE, area)

    info = read_gff(source.get("module", T.IFO))
    info.root.set_binary("Mod_ID", UUID("91d2e6a3-e9d7-464f-b3ab-66f11571e33b").bytes)
    info.root.set_string("Mod_Tag", MODULE)
    info.root.set_locstring("Mod_Name", LocalizedString(refs["title"]))
    if cinematic:
        info.root.set_resref("Mod_OnHeartbeat", "ms_intro_tick")
    add_gff(mod, "module", T.IFO, info)

    git = read_gff(source.get(SOURCE_AREA, T.GIT))
    for key in ("CameraList", "Creature List", "Encounter List", "Placeable List",
                "SoundList", "StoreList", "TriggerList", "WaypointList"):
        git.root.set_list(key, GFFList())
    # Keep ordinary interior doors so corridors retain their original navigation.
    # Detach every transition and erase scripted door templates.
    for door in git.root.get("Door List"):
        for key in ("LinkedToModule", "TransitionDestin", "OnOpen", "OnClosed",
                    "OnFailToOpen", "OnClick", "OnHeartbeat", "OnDialog"):
            if door.exists(key):
                door.remove(key)
        door.set_string("LinkedTo", "")
        door.set_resref("LinkedToModule", "")
        door.set_uint8("LinkedToFlags", 0)
        door.set_uint8("Locked", 0)
        door.set_uint8("KeyRequired", 0)
        door.set_uint8("Plot", 1)
        if rescue:
            x, y = door.get("X"), door.get("Y")
            named_doors = {(-17, 43): "ms_west_outer", (-18, 51): "ms_west_inner",
                           (-5, 64): "ms_hall_entry", (7, 64): "ms_airlock"}
            if chapter:
                named_doors[(17, 54)] = "ms_service_door"
            if name := named_doors.get((round(x), round(y))):
                door.set_string("Tag", name)
                door.set_uint8("Locked", int(name == "ms_airlock"))
        template = str(door.get("TemplateResRef"))
        if mod.get(template, T.UTD) is None:
            data = supplemental.get(template, T.UTD)
            if data is not None:
                utd = read_gff(data)
                for key, field_type, _ in list(utd.root):
                    if field_type.name == "ResRef" and (key.startswith("On") or key == "Conversation"):
                        utd.root.set_resref(key, "")
                add_gff(mod, template, T.UTD, utd)

    props = (rescue["props"] if rescue else []) + (chapter["props"] if chapter else [])
    if cinematic:
        winter = json.loads((CONTENT / "cinematics/gnomes.json").read_text(encoding="utf-8"))["winter"]
        verify_station_floors(game, [obj for obj in winter if obj["x"] < 300], align=True)
        props.extend(winter)
        for obj in props:
            if obj["tag"] in {"ms_flight_case","ms_bags","ms_tea_table","ms_bench_w","ms_bench_e"}:
                obj["script"] = "ms_winter"
        props.append({"tag": "ms_bonus", "appearance": 138, "script": "ms_gnomes", "spawn": False})
        for prop in props:
            if prop["tag"] in {"ms_cup_a", "ms_cup_b", "ms_pack"}:
                prop["script"] = "ms_gnomes"
            if prop["tag"] == "ms_bench_w":
                prop["script"] = "ms_cards"
            if prop["tag"] == "ms_spares":
                prop["script"] = "ms_santa"
        if {p["tag"] for p in props if p.get("script") == "ms_gnomes"} != {"ms_cup_a", "ms_cup_b", "ms_pack", "ms_bonus"}:
            raise ValueError("Missing holiday props")
    for spec in stations + props:
        tag = spec["tag"]
        interactive = tag in refs
        panel = read_gff(panels.get("comppnl001", T.UTP))
        panel.root.set_string("Tag", tag)
        panel.root.set_resref("TemplateResRef", tag)
        panel.root.set_resref("Conversation", "")
        panel.root.set_locstring("LocName", LocalizedString(refs[tag] if interactive else -1))
        panel.root.set_resref("OnUsed", spec.get("script", "ms_use") if interactive else "")
        if "appearance" in spec:
            panel.root.set_uint32("Appearance", spec["appearance"])
        if not interactive:
            panel.root.set_uint8("Useable", 0)
        panel.root.set_uint8("HasInventory", 0)
        panel.root.set_uint8("LightState", 0)
        add_gff(mod, tag, T.UTP, panel)

        if not spec.get("spawn", True):
            continue
        placement = git.root.get("Placeable List").add(9)
        placement.set_resref("TemplateResRef", tag)
        for axis in ("x", "y", "z", "bearing"):
            placement.set_single(axis.capitalize(), spec[axis])
        if "mount_height" in spec:
            placement.set_single("Z", spec["z"] + spec["mount_height"])

    crew_template = "p_handmaiden006"
    crew = read_gff(supplemental.get(crew_template, T.UTC))
    crew.root.set_string("Tag", "ms_crew")
    crew.root.set_locstring("FirstName", LocalizedString(refs["engineer"]))
    crew.root.set_locstring("LastName", LocalizedString(-1))
    crew.root.set_resref("Conversation", "")
    crew.root.set_resref("TemplateResRef", "ms_crew")
    for key, field_type, _ in list(crew.root):
        if field_type.name == "ResRef" and key.startswith("Script"):
            crew.root.set_resref(key, "")
    add_gff(mod, "ms_crew", T.UTC, crew)
    spawn = git.root.get("Creature List").add(4)
    spawn.set_resref("TemplateResRef", "ms_crew")
    crew_x, crew_y = (.65, 38.3) if cinematic else (-1.0, 40.0)
    for key, value in (("XPosition", crew_x), ("YPosition", crew_y), ("ZPosition", 21.37),
                       ("XOrientation", -.8 if cinematic else 0.0), ("YOrientation", .6 if cinematic else -1.0)):
        spawn.set_single(key, value)

    crew.root.set_string("Tag", "ms_pilot")
    crew.root.set_locstring("FirstName", LocalizedString(refs["pilot"]))
    crew.root.set_resref("TemplateResRef", "ms_pilot")
    if rescue:
        crew.root.set_uint16("Appearance_Type", 37)
        crew.root.set_uint8("Gender", 0)
    if chapter and not production:
        crew.root.set_resref("Conversation", "ms_pilot")
    if production:
        crew.root.set_resref("Conversation", "ms_report")
        crew.root.set_resref("ScriptDialogue", "ms_use")
    add_gff(mod, "ms_pilot", T.UTC, crew)
    crew.root.set_string("Tag", "ms_passenger")
    crew.root.set_locstring("FirstName", LocalizedString(refs["passenger"]))
    crew.root.set_resref("TemplateResRef", "ms_passenger")
    if rescue:
        crew.root.set_uint16("Appearance_Type", 188)
        crew.root.set_uint8("Gender", 1)
    if chapter:
        if not production:
            crew.root.set_resref("Conversation", "ms_passenger")
        crew.root.set_locstring("FirstName", LocalizedString(refs["ms_passenger_name"]))
    add_gff(mod, "ms_passenger", T.UTC, crew)
    if rescue:
        crew.root.set_string("Tag", "ms_passenger2")
        crew.root.set_resref("TemplateResRef", "ms_passenger2")
        crew.root.set_uint16("Appearance_Type", 347)
        crew.root.set_uint8("Gender", 0)
        if chapter:
            if not production:
                crew.root.set_resref("Conversation", "ms_passenger2")
            crew.root.set_locstring("FirstName", LocalizedString(refs["ms_passenger2_name"]))
        add_gff(mod, "ms_passenger2", T.UTC, crew)

    if cinematic:
        actors = json.loads((CONTENT / "cinematics/gnomes.json").read_text(encoding="utf-8"))["actors"]
        verify_station_floors(game, actors, align=True)
        for actor in actors:
            tag = actor["tag"]
            npc = read_gff(mod.get("ms_pilot", T.UTC))
            npc.root.set_string("Tag", tag)
            npc.root.set_resref("TemplateResRef", tag)
            npc.root.set_locstring("FirstName", LocalizedString(refs[tag]))
            npc.root.set_uint16("Appearance_Type", actor["appearance"])
            npc.root.set_resref("ScriptDialogue", actor.get("script", "ms_gnomes"))
            npc.root.set_uint8("Plot", 1)
            npc.root.set_list("Equip_ItemList", GFFList())
            npc.root.set_list("ItemList", GFFList())
            add_gff(mod, tag, T.UTC, npc)
            if actor.get("spawn", True):
                placed = git.root.get("Creature List").add(4)
                placed.set_resref("TemplateResRef", tag)
                for axis in "xyz":
                    placed.set_single(axis.upper()+"Position", actor[axis])
                placed.set_single("XOrientation", actor["dx"])
                placed.set_single("YOrientation", actor["dy"])
        import io, math, wave
        for key, hz in (("ms_bass", 392), ("ms_chime", 587.33)):
            buf = io.BytesIO()
            with wave.open(buf, "wb") as wav:
                wav.setparams((1, 2, 24000, 0, "NONE", ""))
                def strike(t):
                    phase = 2 * math.pi * hz * t
                    return int(5200 * min(t * 300, 1) * math.exp(-8*t) *
                               (math.sin(phase) + .32 * math.sin(2.73 * phase) + .12 * math.sin(4.19 * phase)))
                wav.writeframes(b"".join(struct.pack("<h", strike(i/24000)) for i in range(16800)))
            mod.set_data(key, T.WAV, buf.getvalue())
        # Small socket wrench: paired clicks, brushed metal and a closing latch.
        import random
        rng = random.Random(351)
        samples = [0.] * 24000
        for start, freq, gain in [(0,880,1),(.09,1420,.62),(.16,1550,.52),(.21,1570,.42),
                                  (.39,940,.89),(.48,1450,.56),(.55,1560,.43),(.72,485,1.1)]:
            for j in range(5100):
                t = j / 24000
                ring = sum(math.sin(2*math.pi*t*freq*m) for m in (1,2.38,3.8))
                samples[int(start*24000)+j] += gain*(1650*ring*math.exp(-38*t)+
                                                     5900*rng.uniform(-1,1)*math.exp(-108*t))
        buf = io.BytesIO()
        with wave.open(buf, "wb") as wav:
            wav.setparams((1,2,24000,0,"NONE",""))
            wav.writeframes(struct.pack("<24000h", *map(int,samples)))
        mod.set_data("ms_ratchet", T.WAV, buf.getvalue())
        # Damp snow: short low thud with a softer granular tail.
        buf = io.BytesIO()
        with wave.open(buf, "wb") as wav:
            wav.setparams((1,2,24000,0,"NONE",""))
            tail, data = 0., []
            for j in range(9600):
                t = j / 24000
                tail = .72*tail + .28*rng.uniform(-1,1)
                data.append(int(min(1,t*650)*(14000*tail*math.exp(-13*t) +
                                  5400*math.sin(2*math.pi*(168-180*t)*t)*math.exp(-34*t))))
            wav.writeframes(struct.pack("<9600h",*data))
        mod.set_data("ms_snowhit", T.WAV, buf.getvalue())
    if chapter and not production:
        for tag, speaker in chapter["speakers"].items():
            mod.set_data(tag, T.DLG, build_recording_dialogue(refs, speaker))

    mod_root = mod_path.parent.parent
    arrival_sound, radio_sound, heater_sound, radio_static = add_staging(
        game, mod_root, mod, git, panels.get("comppnl001", T.UTP),
        rescue=bool(rescue), tree_preview=tree_preview, production=production, cinematic=cinematic)
    if cinematic:
        add_cinematics(game, mod, SOURCE_AREA, git, panels.get("comppnl001", T.UTP), refs)
    if chapter:
        add_broadcast_journal(game, mod_root / "Override", refs, production)
    add_gff(mod, SOURCE_AREA, T.GIT, git)
    if not production:
        mod.set_data(SOURCE_AREA, T.PTH, supplemental.get(SOURCE_AREA, T.PTH))
    constants = {f"MS_{key.upper()}": str(refs[key]) for key in refs if not key.startswith("ms_")}
    constants["MS_FINALE_OPEN"] = 'GetGlobalBoolean("FB_MIDNIGHT_OPEN")' if production else str(int(finale_open))
    constants["MS_RESCUE_LAYOUT"] = str(int(bool(rescue)))
    constants["MS_RESCUE_SOUND"] = str(arrival_sound)
    constants["MS_RESCUE_RADIO"] = str(radio_sound)
    constants["MS_HEATER_SOUND"] = str(heater_sound)
    constants["MS_RADIO_STATIC"] = str(radio_static)
    constants["MS_RATCHET"] = str(radio_static + 1)
    constants["MS_BEFORE_MIDNIGHT"] = str(int(bool(chapter)))
    constants["MS_NONBLOCKING"] = str(int(production))
    constants["MS_CINEMATIC"] = str(int(cinematic))
    if qa_open:
        constants["MS_FINALE_OPEN"] = "1"
    if not chapter:
        for key in re.findall(r"\bMS_(?:CHAPTER_[A-Z_]+|PILOT_MESSAGE|TECH_MESSAGE|COURIER_MESSAGE)\b",
                              (CONTENT / "ms_use.nss").read_text(encoding="ascii")):
            constants[key] = "0"
    script_output.mkdir(parents=True, exist_ok=True)
    scripts = sorted(CONTENT.glob("*.nss"))
    if cinematic:
        scripts += sorted((CONTENT / "cinematics").glob("*.nss"))
    for script in scripts:
        if not chapter and script.stem != "ms_use":
            continue
        if production and script.stem in {"ms_bm_live", "ms_bm_recorded"}:
            continue
        compiled_from = script_output / script.name
        compiled_to = compiled_from.with_suffix(".ncs")
        source_text = re.sub(r"\bMS_[A-Z_]+\b", lambda match: constants[match[0]],
                             script.read_text(encoding="ascii"))
        compiled_from.write_bytes(source_text.encode("ascii"))
        compiled_to.unlink(missing_ok=True)
        subprocess.run([compiler, "-c", "-g", "2", "-o", compiled_to, compiled_from],
                       cwd=script_output, check=True)
        if not compiled_to.is_file():
            raise RuntimeError(f"NWScript compiler did not create {compiled_to.name}")
        mod.set_data(script.stem, T.NCS, compiled_to.read_bytes())
    mod_path.parent.mkdir(parents=True, exist_ok=True)
    write_erf(mod, mod_path, T.MOD)

    # This private mod root supplies New Game's starting module only to the
    # separate event processes. The normal prologue script never runs there.
    if not production:
        write_erf(mod, mod_path.with_name("001ebo.mod"), T.MOD)


def current_window(args):
    try:
        tz = ZoneInfo(args.zone)
        opens = datetime.fromisoformat(args.opens).replace(tzinfo=tz)
        closes = datetime.fromisoformat(args.closes).replace(tzinfo=tz)
        evaluated_at = (datetime.fromisoformat(args.test_at).replace(tzinfo=tz)
                        if args.test_at else datetime.now(tz))
    except ZoneInfoNotFoundError:
        if os.name != "nt":
            raise
        opens, closes, evaluated_at = windows_window(args)
    if opens >= closes:
        raise ValueError("The close date must be after the open date")
    return {"zone": args.zone, "opens": opens.isoformat(), "closes": closes.isoformat(),
            "evaluated_at": evaluated_at.isoformat(), "finale_open": opens <= evaluated_at < closes,
            "test_clock": args.test_at is not None}


def windows_window(args):
    values = subprocess.run(
        ["pwsh", "-NoProfile", "-Command", """
        $ErrorActionPreference = 'Stop'
        $zone = [TimeZoneInfo]::FindSystemTimeZoneById($env:FB_MS_ZONE)
        function Zoned($value) {
            $localTime = [datetime]::SpecifyKind([datetime]::Parse($value), 'Unspecified')
            if ($zone.IsInvalidTime($localTime) -or $zone.IsAmbiguousTime($localTime)) {
                throw 'The event date is ambiguous or invalid in its time zone'
            }
            [datetimeoffset]::new($localTime, $zone.GetUtcOffset($localTime)).ToString('o')
        }
        Zoned $env:FB_MS_OPENS
        Zoned $env:FB_MS_CLOSES
        if ($env:FB_MS_TEST_AT) { Zoned $env:FB_MS_TEST_AT }
        else { [TimeZoneInfo]::ConvertTime([datetimeoffset]::UtcNow, $zone).ToString('o') }
        """], check=True, capture_output=True, text=True,
        env=dict(os.environ, FB_MS_ZONE=args.zone, FB_MS_OPENS=args.opens,
                 FB_MS_CLOSES=args.closes, FB_MS_TEST_AT=args.test_at or ""),
    ).stdout.splitlines()
    return tuple(datetime.fromisoformat(value) for value in values)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--compiler", type=Path, default=ROOT.parents[1] / "Tools" / "Kotor Tool" / "nwnnsscomp.exe")
    parser.add_argument("--zone", default="Europe/Vilnius")
    parser.add_argument("--opens", default="2026-12-31T18:00")
    parser.add_argument("--closes", default="2027-01-05T00:00")
    parser.add_argument("--test-at", help="private build clock in the configured time zone")
    parser.add_argument("--rescue-layout", action="store_true", help="use the revised landing and reception scene")
    parser.add_argument("--tree-preview", action="store_true", help="preview the extracted Telos tree in the rescue hall")
    parser.add_argument("--before-midnight", action="store_true", help="include the third chapter in the polished hall")
    parser.add_argument("--production", action="store_true", help="write only deployable event resources and use the host clock")
    parser.add_argument("--cinematic", action="store_true", help="include the four-chapter scene staging")
    parser.add_argument("--qa-open-finale", action="store_true", help="open the finale in an isolated -qa-open output")
    args = parser.parse_args()
    game, output = args.game.resolve(), args.output.resolve()
    if output == game or game in output.parents:
        parser.error("The output must be outside the game installation")
    if args.tree_preview and not args.rescue_layout:
        parser.error("--tree-preview requires --rescue-layout")
    if args.before_midnight and not args.tree_preview:
        parser.error("--before-midnight requires --rescue-layout and --tree-preview")
    if args.production and (not args.before_midnight or args.test_at or args.zone != "Europe/Vilnius"
                            or args.opens != "2026-12-31T18:00" or args.closes != "2027-01-05T00:00"):
        parser.error("Production requires the full event and the agreed live schedule")
    if args.cinematic and not args.production:
        parser.error("Cinematics use the full event layout and private talk tables")
    if args.qa_open_finale and (not args.cinematic or not output.name.endswith("-qa-open")):
        parser.error("The forced-open fixture requires its own -qa-open output")

    stations = json.loads((CONTENT / "stations.json").read_text(encoding="utf-8"))
    lines = json.loads((CONTENT / "lines.json").read_text(encoding="utf-8"))
    rescue = None
    if args.rescue_layout:
        rescue = json.loads((CONTENT / "rescue_layout.json").read_text(encoding="utf-8"))
        stations = [station | rescue["stations"].get(station["tag"], {}) for station in stations]
        lines.update(rescue["lines"])
    window = current_window(args)
    chapter = None
    if args.before_midnight:
        chapter = json.loads((CONTENT / "before_midnight.json").read_text(encoding="utf-8"))
        stations.extend(chapter["stations"])
        lines.update(chapter["lines"])
        for tag, speaker in chapter["speakers"].items():
            if "name" in speaker:
                lines[f"{tag}_name"] = speaker["name"]
        if args.cinematic:
            lines.update(json.loads((CONTENT / "cinematics/lines.json").read_text(encoding="utf-8")))
            dressing = json.loads((CONTENT / "cinematics/set_dressing.json").read_text(encoding="utf-8"))
            for station in stations:
                station.update(dressing["stations"].get(station["tag"], {}))
            for layout in (rescue, chapter):
                layout["props"] = [
                    prop | dressing["replace_props"].get(prop["tag"], {})
                    for prop in layout["props"] if prop["tag"] not in dressing["remove_props"]
                ]
            rescue["props"].extend(dressing["props"])
            supports = {prop["tag"]: prop for prop in dressing["props"]}
            for station in stations:
                if "support" not in station:
                    continue
                surface = supports[station["support"]]
                if surface["appearance"] != 308:
                    raise ValueError(f"Unknown work surface for {station['tag']}")
                # The centre of the PLC_medBench top is 0.764 m above its origin.
                for axis in ("x", "y", "z"):
                    station[axis] = surface[axis]
                station["mount_height"] = .764
        opens = datetime.fromisoformat(window["opens"])
        lines["chapter_schedule"] = [line.format(opens=opens.strftime(date), zone=window["zone"])
                                     for line, date in zip(lines["chapter_schedule"], ("%d %b %Y at %H:%M", "%d.%m.%Y в %H:%M"))]
    verify_station_floors(game, stations + (rescue["props"] if rescue else []) + (chapter["props"] if chapter else []),
                          align=args.cinematic)
    en_tlk = output / ("en.tlk" if args.production else "en/dialog.tlk")
    ru_tlk = output / ("ru.tlk" if args.production else "ru/dialog.tlk")
    refs = add_strings(game, en_tlk, "en", stations, lines, args.production)
    if refs != add_strings(game, ru_tlk, "ru", stations, lines, args.production):
        raise RuntimeError("Both private talk tables must use the same string references")
    data_root = output if args.production else output / "mod"
    build_module(game, data_root / "modules" / f"{MODULE}.mod", output / "scripts",
                 args.compiler.resolve(strict=True), stations, refs, window["finale_open"], rescue, args.tree_preview,
                 chapter, args.production, args.cinematic, args.qa_open_finale)
    if args.production:
        print(json.dumps({"output": str(output), "clock": "qa-open" if args.qa_open_finale else "host-utc"}))
        return
    (output / "manifest.json").write_text(
        json.dumps({"window": window, "strrefs": refs, "rescue_layout": bool(rescue),
                    "hall_tree": args.tree_preview, "before_midnight": bool(chapter)}, indent=2), encoding="utf-8")
    print(json.dumps({"output": str(output), "window": window}, ensure_ascii=False))


if __name__ == "__main__":
    main()
