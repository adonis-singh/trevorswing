"""Flatten the traversal tuning configs into data/msm2/configs/core/<system>.txt (path = value  type  bits).

Run dump_configs.py first. Absent fields are not in the asset: the game uses the C++ default for them.
"""
import json
import os

ROOT = os.path.join(os.path.dirname(__file__), "..", "data", "msm2", "configs")

SYSTEMS = {
    "swing": [
        "configs/hero/hero_swingconfig.config",
        "configs/hero/hero_swingsetup_standard.config",
        "configs/hero/hero_swingsetup_indoor.config",
        "configs/hero/hero_swingsetup_openarena.config",
        "configs/hero/hero_swingsetup_lowceiling.config",
        "configs/hero/hero_swingsetup_largeinterior.config",
        "configs/hero/hero_swingcornerconfig.config",
        "configs/hero/hero_swinganimconfig.config",
        "configs/other/webline_rope_config.config",
        "configs/equipment/skill_perk_swingloop.config",
        "configs/equipment/skill_perk_swingjumpboost.config",
        "configs/equipment/skill_perk_swingmomentumboost_1.config",
        "configs/equipment/skill_perk_swingmomentumboost_2.config",
    ],
    "traversal": [
        "configs/heroconfigshared/heroconfigshared.config",
        "configs/herotraversalconfigsunsetoverdrive/herotraversalconfigsunsetoverdrive.config",
        "configs/heromoverconfig_firsthero/heromoverconfig_firsthero.config",
        "configs/heromoverconfig_firsthero/heromoverconfig_peterparker.config",
        "configs/hero/hero_freerunconfig.config",
        "configs/hero/hero_freerunconfig_basemiles.config",
        "configs/hero/hero_uniqueheroconfig_peterparker.config",
        "configs/hero/hero_uniqueheroconfig_basemiles.config",
        "configs/uniqueheroconfigboxman/hero_uniqueheroconfig_milesspiderman.config",
        "configs/hero/hero_trickconfig_peter.config",
        "configs/hero/hero_trickconfig_miles.config",
        "configs/hero/hero_trickrewardconfig.config",
        "configs/hero/hero_slingshotconfig_standard.config",
        "configs/equipment/skill_perk_slingshotlaunch.config",
    ],
    "webzip": [
        "configs/hero/hero_webzipsetup_outdoor.config",
        "configs/hero/hero_webzipsetup_indoor.config",
        "configs/hero/hero_webzipsetup_ground.config",
        "configs/hero/hero_webzipsetup_combat.config",
        "configs/hero/hero_webzipsetup_swingfail.config",
        "configs/hero/hero_ziptoperchconfig.config",
        "configs/hero/hero_ziptoperchsetup_standard.config",
        "configs/other/ziptargethunter.config",
    ],
    "pointlaunch": [
        "configs/hero/hero_pointlaunch_setup_indoor.config",
        "configs/hero/hero_pointlaunchsetup_openwater.config",
        "configs/equipment/skill_perk_pointlaunchboost.config",
    ],
    "camera": [
        "configs/hero/hero_swingcameraconfig.config",
        "configs/hero/hero_swingcameraconfig_indoor.config",
        "configs/camera/camera_swing_aimcontext.config",
        "configs/camera/camera_swingfollowuser_follow.config",
        "configs/camera/camera_heroswing_stick.config",
        "configs/camera/camera_traversalairborne_follow.config",
        "configs/herofollowcamconfig/herofollowcamconfig.config",
        "configs/traversalcamerastickconfig/traversalcamerastickconfig.config",
        "configs/followcamerastickconfig/followcamerastickconfig.config",
        "configs/hero/hero_cameraanimatorconfig.config",
        "configs/camera/camera_swing_approach_cine_context.config",
    ],
    "wallrun_wings": [
        "configs/hero/hero_wallrunconfig.config",
        "configs/hero/hero_wallrunengage_swing.config",
        "configs/hero/hero_wingsuitconfig.config",
        "configs/hero/hero_wingsuitsetupstandard.config",
    ],
}


def flat(v, p=""):
    if isinstance(v, dict) and "type" in v and "value" in v and len(v) <= 3:
        t, val = v["type"], v["value"]
        if t == "object":
            yield from flat(val, p)
        elif t == "object[]":
            if not val:
                yield p, "[]", t, ""
            for i, x in enumerate(val):
                yield from flat(x, f"{p}[{i}]")
        else:
            yield p, json.dumps(val), t, json.dumps(v.get("bits", "")).strip('"')
    elif isinstance(v, dict):
        for k, x in v.items():
            yield from flat(x, f"{p}.{k}" if p else k)


def main():
    out_dir = os.path.join(ROOT, "core")
    os.makedirs(out_dir, exist_ok=True)
    for system, paths in SYSTEMS.items():
        lines = []
        for path in paths:
            j = json.load(open(os.path.join(ROOT, path + ".json")))
            lines.append(f"### {path}  ({j['Type']})")
            for k, val, t, bits in flat(j["Content"]):
                lines.append(f"{k} = {val}\t{t}\t{bits}".rstrip())
            lines.append("")
        with open(os.path.join(out_dir, system + ".txt"), "w") as f:
            f.write("\n".join(lines))
        print(f"{system}: {len(paths)} configs, {len(lines)} lines")


if __name__ == "__main__":
    main()
