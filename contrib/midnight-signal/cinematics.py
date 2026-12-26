"""In-engine staging for the four-chapter Midnight Signal build."""

import math
from pathlib import Path

from pykotor.common.language import LocalizedString
from pykotor.common.misc import ResRef
from pykotor.extract.installation import Installation, SearchLocation
from pykotor.resource.formats.bwm import bytes_bwm, read_bwm
from pykotor.resource.formats.lyt import bytes_lyt, read_lyt
from pykotor.resource.formats.vis import bytes_vis, read_vis
from pykotor.resource.generics.dlg import DLG, DLGEntry, DLGLink, DLGReply, bytes_dlg
from pykotor.resource.type import ResourceType as T
from utility.common.geometry import Vector3, Vector4


CAMERAS = {
    115: ((0.0, 65.2, 23.22), (0.0, 72.6, 22.63), 43),
    101: ((372.0, 10.0, 26.5), (387.0, 34.0, 33.2), 60),
    103: ((0.0, 66.0, 23.65), (0.0, 73.1, 22.65), 63),
    104: ((2.5, 42.1, 23.7), (2.5, 35.4, 22.3), 59),
    105: ((365.0, 6.0, 25.2), (387.0, 29.0, 23.8), 60),
    107: ((6.2, 68.4, 23.3), (7.95, 62.75, 22.3), 63),
    108: ((3.4, 67.5, 23.0), (0.9, 73.4, 22.65), 57),
    109: ((-2.7, 70.0, 22.95), (0.1, 72.9, 22.65), 54),
    110: ((2.9, 69.8, 23.05), (0.4, 74.4, 22.55), 57),
    111: ((-4.3, 69.7, 22.9), (1.3, 76.2, 22.55), 62),
    112: ((372.0, 9.0, 22.4), (388.0, 26.0, 30.5), 63),
    113: ((8.3, 63.75, 23.46), (10.7, 60.55, 23.46), 46),
    114: ((-1.6, 70.0, 23.0), (-5.58, 72.42, 22.2), 47),
}

# Each shot owns its actions. An empty reply advances automatically.
# The final shot also keeps a full timed subtitle before control returns.
SCENES = {
    "ms_photo": (("gn_photo", 115, 4, 0, "", ""), ("gn_flash", 115, 3, 0, "ms_chime", "")),
    "ms_intro": (
        ("intro_call", 101, 5, 1, "amb_radiob_04", ""),
        ("intro_lost", 101, 4, 2, "", ""),
        ("intro_empty", 103, 4, 0, "amb_windgust_01", ""),
        ("intro_objective", 104, 7, 3, "", ""),
    ),
    "ms_landing": (
        ("landing_visual", 105, 5, 4, "mgs_engine_02", ""),
        ("landing_down", 105, 5, 5, "mgs_engine_01", ""),
        ("landing_door", 107, 9, 6, "", ""),
        ("landing_warm", 103, 6, 7, "", ""),
    ),
    "ms_preview": (
        ("pilot_message", 109, 5, 0, "", "ms_pilot"),
        ("tech_message", 110, 6, 0, "", "ms_passenger"),
        ("courier_message", 111, 5, 0, "", "ms_passenger2"),
    ),
    "ms_finale": (
        ("final_assemble", 103, 5, 8, "", ""),
        ("three", 108, 1, 9, "", ""),
        ("two", 108, 1, 9, "", ""),
        ("one", 108, 1, 9, "", ""),
        ("pilot_message", 109, 5, 0, "", "ms_pilot"),
        ("tech_message", 110, 6, 0, "", "ms_passenger"),
        ("courier_message", 111, 5, 0, "", "ms_passenger2"),
        ("final_sky", 112, 6, 10, "cb_gr_sonic", ""),
        ("final_home", 103, 5, 11, "", ""),
    ),
    "ms_epilogue": (
        ("arg_echo", 113, 3, 12, "amb_radioa_02", ""),
        ("arg_archive", 114, 7, 13, "", ""),
        ("arg_repeat", 114, 5, 14, "amb_radiob_01", ""),
    ),
}


VOICES = {
    "intro_call": "msv_call", "intro_lost": "msv_lost",
    "landing_visual": "msv_west", "landing_down": "msv_east", "landing_door": "msv_safe",
    "pilot_message": "msv_pilot", "tech_message": "msv_tech", "courier_message": "msv_courier",
    "final_home": "msv_home", "arg_repeat": "msv_echo",
}
SCORES = {"ms_photo": "msm_lantern", "ms_intro": "msm_snow", "ms_preview": "msm_window", "ms_finale": "msm_lantern"}
# Both peers must have time for the longer of the two localized readings.
VOICE_SECONDS = {"intro_lost": 5, "pilot_message": 7, "tech_message": 10,
                 "courier_message": 9, "final_home": 7}


def build_scene(name, shots, refs):
    dlg = DLG()
    dlg.ambient_track = ResRef(SCORES.get(name, ""))
    dlg.skippable = False
    dlg.on_end = ResRef({"ms_intro": "ms_intro_end", "ms_finale": "ms_final_end"}.get(name, ""))
    dlg.on_abort = ResRef({"ms_landing": "ms_land_abort", "ms_finale": "ms_final_abort",
                           "ms_epilogue": "ms_arg_clear"}.get(name, ""))
    next_entry = None
    for line, camera, seconds, cue, sound, speaker in reversed(shots):
        entry = DLGEntry()
        entry.text = LocalizedString(refs[line])
        entry.camera_id = camera
        entry.camera_angle = 4
        entry.delay = max(seconds, VOICE_SECONDS.get(line, 0))
        entry.vo_resref = ResRef(VOICES.get(line, ""))
        entry.sound = ResRef(sound)
        entry.speaker = speaker
        entry.plot_index = -1
        entry.plot_xp_percentage = 0.0
        if cue:
            entry.script1 = ResRef("ms_use")
            entry.script1_param1 = cue
        reply = DLGReply()
        reply.plot_index = -1
        reply.plot_xp_percentage = 0.0
        if next_entry is not None:
            reply.links = [DLGLink(next_entry, 0)]
        entry.links = [DLGLink(reply, 0)]
        next_entry = entry
    if name == "ms_epilogue":
        tune = DLGEntry()
        tune.text = LocalizedString(refs["arg_tune"])
        tune.camera_id = 114
        tune.camera_angle = 4
        tune.delay = 3
        tune.plot_index = -1
        failed = DLGEntry()
        failed.text = LocalizedString(refs["arg_wrong"])
        failed.camera_id = 114
        failed.camera_angle = 4
        failed.delay = 3
        failed.plot_index = -1
        failed.links = [DLGLink(DLGReply(), 0)]
        for index, (line, result) in enumerate((
            ("arg_choice1", failed), ("arg_choice2", next_entry), ("arg_choice3", failed),
        )):
            reply = DLGReply()
            reply.text = LocalizedString(refs[line])
            reply.plot_index = -1
            reply.links = [DLGLink(result, 0)]
            tune.links.append(DLGLink(reply, index))
        next_entry = tune
    dlg.starters = [DLGLink(next_entry, 0)]
    return bytes_dlg(dlg, file_format=T.DLG)


def add_cinematics(game, archive, area_name, git, panel_bytes, refs):
    # Keep the original area's soundtrack from playing over the scene score.
    props = git.root.get_struct("AreaProperties")
    for field in ("MusicDay", "MusicNight", "MusicBattle"):
        props.set_int32(field, -1)
    audio = Path(__file__).parent / "content/cinematics/audio"
    tracks = [f"{key}_{lang}" for key in VOICES.values() for lang in ("en", "ru")]
    for key in tracks + list(SCORES.values()):
        archive.set_data(key, T.WAV, (audio / f"{key}.wav").read_bytes())
    archive.set_data("ms_wind",T.WAV,(audio/"ms_wind.wav").read_bytes())
    # A disconnected piece of the retail Polar Plateau is a snowy exterior
    # shared by the landing cameras and the optional Whiteout excursion.
    installation = Installation(game)
    chitin = [SearchLocation.CHITIN]
    layout = read_lyt(installation.resource(area_name, T.LYT, chitin).data)
    outside = read_lyt(installation.resource("261tel", T.LYT, chitin).data)
    room = next(room for room in outside.rooms if room.model.lower() == "261teld")
    room.position.x += 400.0
    walkmesh = read_bwm(installation.resource(room.model, T.WOK, chitin).data)
    walkmesh.translate(400.0, 0.0, 0.0)
    archive.set_data(room.model, T.WOK, bytes_bwm(walkmesh))
    layout.rooms.append(room)
    archive.set_data(area_name, T.LYT, bytes_lyt(layout))
    visibility = read_vis(installation.resource(area_name, T.VIS, chitin).data)
    # Room::setVisible also disables its walkmesh. Keep both sides of the
    # airlock simulated when guests and the host are on opposite sides.
    plateau = room.model.lower()
    visibility.add_room(plateau)
    for interior in layout.rooms:
        name = interior.model.lower()
        if name == plateau:
            continue
        if not visibility.room_exists(name):
            visibility.add_room(name)
        visibility.set_visible(name, plateau, True)
        visibility.set_visible(plateau, name, True)
    archive.set_data(area_name, T.VIS, bytes_vis(visibility))

    cameras = git.root.get("CameraList")
    for ident, (position, target, fov) in CAMERAS.items():
        dx, dy, dz = [end - start for start, end in zip(position, target)]
        bearing = math.atan2(-dx, dy)
        pitch = 90 + math.degrees(math.atan2(dz, math.hypot(dx, dy)))
        camera = cameras.add(14)
        camera.set_int32("CameraID", ident)
        camera.set_vector3("Position", Vector3(*position))
        camera.set_vector4("Orientation", Vector4(math.cos(bearing / 2), 0.0, 0.0, math.sin(bearing / 2)))
        camera.set_single("Pitch", pitch)
        camera.set_single("Height", 0)
        camera.set_single("FieldOfView", fov)
        camera.set_single("MicRange", 18)

    from pykotor.resource.formats.gff import bytes_gff, read_gff
    for name, appearance in (("ms_shuttle", 279), ("ms_runway_light", 189)):
        obj = read_gff(panel_bytes)
        for field in ("Conversation", "OnUsed"):
            obj.root.set_resref(field, "")
        obj.root.set_resref("TemplateResRef", name)
        obj.root.set_string("Tag", name)
        obj.root.set_uint32("Appearance", appearance)
        obj.root.set_uint8("Useable", 0)
        obj.root.set_uint8("HasInventory", 0)
        obj.root.set_uint8("Static", 0)
        archive.set_data(name, T.UTP, bytes_gff(obj, T.UTP))

    for name, shots in SCENES.items():
        archive.set_data(name, T.DLG, build_scene(name, shots, refs))

