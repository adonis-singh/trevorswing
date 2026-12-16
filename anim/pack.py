#!/usr/bin/env python3
"""Packages clip dictionaries (.ycd) and the web wings ped component as the DLC pack `trevorswing` and installs it for
GTA V Enhanced.

Route (docs/anim.md): RageOpenV.asi (anim/loader/build_rageopenv.sh) mounts <game>/newmods/ over
common:/, platform:/ and dlcpacks:/, allows OPEN (unencrypted) RPFs and skips the rpf.cache check. The pack is
  newmods/common/data/dlclist.xml            the game's update.rpf dlclist.xml + dlcpacks:/trevorswing/
  newmods/dlcpacks/trevorswing/dlc.rpf       OPEN RPF: setup2.xml, content.xml,
                                             x64/anim/ingame/clip_trevorswing.rpf (OPEN, the .ycd files),
                                             x64/models/cdimages/trevorswing_peds.rpf (OPEN: player_two_trevorswing/
                                             task_000_u.ydd + task_diff_000_a_uni.ytd, player_two_trevorswing.ymt,
                                             trevorswing_fx.ytd),
                                             common/data/player_two_trevorswing_shop.meta
The web wings files come from gta/plugin/tools/webwings.py (data/gta/webwings); the ped component route is mpheist's
trevor_heist (RPF_FILE of the cdimage + SHOP_PED_APPAREL_META_FILE naming player_two and the dlc name).
trevorswing_fx.ytd (the spider sense halo, gta/plugin/tools/spidersense_fx.py, data/gta/spidersense) streams from the
same cdimage by name (REQUEST_STREAMED_TEXTURE_DICT("trevorswing_fx")).
No original game file is modified. <game> is the directory of the instance GTA_INSTANCE (gta/harness/gtalock.py).

Usage:
  pack.py build   <out_dlc.rpf> <dict.ycd>...    build dlc.rpf only
  pack.py install <dict.ycd>...                  build the pack and install non-destructively into <GTA_DIR>
  pack.py remove                                 remove TrevorSwing's DLC pack and dlclist entry without touching other mods
"""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def _default_gta() -> Path:
    if os.environ.get("GTA_DIR"):
        return Path(os.environ["GTA_DIR"]).expanduser()
    sys.path.append(str(ROOT / "gta" / "harness"))
    import gtalock  # noqa: E402

    return gtalock.GAME


def _ycdtool_cmd() -> list[str]:
    dotnet = os.environ.get("DOTNET")
    if not dotnet:
        local = ROOT / "data/tools/dotnet10/dotnet"
        dotnet = str(local) if local.exists() else (shutil.which("dotnet") or "dotnet")
    dll = os.environ.get("YCDTOOL_DLL") or str(ROOT / "data/gta/ycdtool/ycdtool.dll")
    return [dotnet, dll]


GTA = _default_gta()
YCDTOOL = _ycdtool_cmd()
BUILD = Path(os.environ.get("TS_PACK_BUILD") or (ROOT / "data" / "anim" / "pack"))
WINGS = Path(os.environ.get("TS_WINGS_DIR") or (ROOT / "data" / "gta" / "webwings"))
WINGS_PED = "player_two_trevorswing"
FX = Path(os.environ.get("TS_FX_DIR") or (ROOT / "data" / "gta" / "spidersense"))
ASI = Path(os.environ.get("TS_RAGEOPENV_ASI") or (ROOT / "data" / "anim" / "build" / "RageOpenV.asi"))
DLC_ENTRY = "dlcpacks:/trevorswing/"

SETUP2 = """<?xml version="1.0" encoding="UTF-8"?>
<SSetupData>
  <deviceName>dlc_trevorswing</deviceName>
  <datFile>content.xml</datFile>
  <timeStamp>30/09/2026 12:00:00</timeStamp>
  <nameHash>trevorswing</nameHash>
  <contentChangeSets />
  <contentChangeSetGroups>
    <Item>
      <NameHash>GROUP_STARTUP</NameHash>
      <ContentChangeSets>
        <Item>TREVORSWING_STARTUP</Item>
      </ContentChangeSets>
    </Item>
  </contentChangeSetGroups>
  <startupScript />
  <scriptCallstackSize value="0" />
  <type>EXTRACONTENT_COMPAT_PACK</type>
  <order value="100" />
  <minorOrder value="0" />
  <isLevelPack value="false" />
  <dependencyPackHash />
  <requiredVersion />
  <subPackCount value="0" />
</SSetupData>
"""

CONTENT = """<?xml version="1.0" encoding="UTF-8"?>
<CDataFileMgr__ContentsOfDataFileXml>
  <disabledFiles />
  <includedXmlFiles />
  <includedDataFiles />
  <dataFiles>
    <Item>
      <filename>dlc_trevorswing:/%PLATFORM%/anim/ingame/clip_trevorswing.rpf</filename>
      <fileType>RPF_FILE</fileType>
      <overlay value="false" />
      <disabled value="true" />
      <persistent value="true" />
    </Item>
    <Item>
      <filename>dlc_trevorswing:/%PLATFORM%/models/cdimages/trevorswing_peds.rpf</filename>
      <fileType>RPF_FILE</fileType>
      <overlay value="false" />
      <disabled value="true" />
      <persistent value="true" />
    </Item>
    <Item>
      <filename>dlc_trevorswing:/common/data/player_two_trevorswing_shop.meta</filename>
      <fileType>SHOP_PED_APPAREL_META_FILE</fileType>
      <overlay value="false" />
      <disabled value="true" />
      <persistent value="false" />
    </Item>
  </dataFiles>
  <contentChangeSets>
    <Item>
      <changeSetName>TREVORSWING_STARTUP</changeSetName>
      <filesToDisable />
      <filesToEnable>
        <Item>dlc_trevorswing:/%PLATFORM%/anim/ingame/clip_trevorswing.rpf</Item>
        <Item>dlc_trevorswing:/%PLATFORM%/models/cdimages/trevorswing_peds.rpf</Item>
        <Item>dlc_trevorswing:/common/data/player_two_trevorswing_shop.meta</Item>
      </filesToEnable>
      <txdToLoad />
      <txdToUnload />
      <residentResources />
      <unregisterResources />
    </Item>
  </contentChangeSets>
  <patchFiles />
</CDataFileMgr__ContentsOfDataFileXml>
"""

INI = """[config]
console=false
[log]
info=true
mods=true
rpf=true
device=true
"""


def ycdtool(*args: str) -> None:
    subprocess.run([*YCDTOOL, *args], check=True)


# GTA hangs at the Trevor switch with a 143,189,016-byte trevorswing@class.ycd (claude-perchik, 2026-10-05); 133,077,573
# loaded: a dictionary past 128 MiB (134,217,728) is refused here.
DICT_LIMIT = 128 << 20


def merge_dlclist(xml_text: str) -> str:
    """Idempotently add <Item>dlcpacks:/trevorswing/</Item> before </Paths> without disturbing other entries."""
    if DLC_ENTRY in xml_text:
        return xml_text
    m = re.search(r"([ \t]*)</Paths>", xml_text)
    if not m:
        raise ValueError("dlclist.xml missing </Paths> tag")
    indent = m.group(1)
    item_indent = indent + ("\t" if "\t" in indent or not indent else "  ")
    return xml_text[: m.start()] + f"{item_indent}<Item>{DLC_ENTRY}</Item>\n" + xml_text[m.start() :]


def unmerge_dlclist(xml_text: str) -> str:
    """Remove only the <Item>dlcpacks:/trevorswing/</Item> line from dlclist.xml."""
    return re.sub(r"[ \t]*<Item>\s*dlcpacks:/trevorswing/\s*</Item>\r?\n?", "", xml_text)


def extract_base_dlclist(gta_dir: Path, out_xml: Path) -> Path:
    """Extract common/data/dlclist.xml directly from the player's GTA V Enhanced update/update.rpf."""
    out_xml.parent.mkdir(parents=True, exist_ok=True)
    ycdtool("extract", str(gta_dir), "update/update.rpf/common/data/dlclist.xml", str(out_xml))
    return out_xml


def build(ycds: list[Path], out_dlc: Path | None = None) -> Path:
    for y in ycds:
        assert y.stat().st_size < DICT_LIMIT, f"{y}: {y.stat().st_size} bytes, GTA's limit is {DICT_LIMIT}"
    shutil.rmtree(BUILD, ignore_errors=True)
    BUILD.mkdir(parents=True)
    (BUILD / "setup2.xml").write_text(SETUP2)
    (BUILD / "content.xml").write_text(CONTENT)
    clips = BUILD / "clip_trevorswing.rpf"
    ycdtool("rpf", str(clips), "OPEN", *[f"{y.name}={y}" for y in ycds])
    peds = BUILD / "trevorswing_peds.rpf"
    ycdtool(
        "rpf",
        str(peds),
        "OPEN",
        f"{WINGS_PED}/task_000_u.ydd={WINGS / 'task_000_u.ydd'}",
        f"{WINGS_PED}/task_diff_000_a_uni.ytd={WINGS / 'task_diff_000_a_uni.ytd'}",
        f"{WINGS_PED}.ymt={WINGS / (WINGS_PED + '.ymt')}",
        f"trevorswing_fx.ytd={FX / 'trevorswing_fx.ytd'}",
    )
    dlc = out_dlc or (BUILD / "dlc.rpf")
    dlc.parent.mkdir(parents=True, exist_ok=True)
    ycdtool(
        "rpf",
        str(dlc),
        "OPEN",
        f"setup2.xml={BUILD / 'setup2.xml'}",
        f"content.xml={BUILD / 'content.xml'}",
        f"x64/anim/ingame/clip_trevorswing.rpf={clips}",
        f"x64/models/cdimages/trevorswing_peds.rpf={peds}",
        f"common/data/{WINGS_PED}_shop.meta={WINGS / (WINGS_PED + '_shop.meta')}",
    )
    return dlc


def install(ycds: list[Path], gta_dir: Path | None = None) -> None:
    gta = gta_dir or GTA
    dlc = build(ycds)
    mods = gta / "newmods"
    dlclist_path = mods / "common" / "data" / "dlclist.xml"
    dlc_dest = mods / "dlcpacks" / "trevorswing" / "dlc.rpf"
    dlclist_path.parent.mkdir(parents=True, exist_ok=True)
    dlc_dest.parent.mkdir(parents=True, exist_ok=True)

    # Preserve existing user newmods/common/data/dlclist.xml if present; otherwise extract from player's update.rpf.
    if dlclist_path.exists():
        base_xml = dlclist_path.read_text(encoding="utf-8")
    else:
        tmp_xml = BUILD / "base_dlclist.xml"
        extract_base_dlclist(gta, tmp_xml)
        base_xml = tmp_xml.read_text(encoding="utf-8")

    dlclist_path.write_text(merge_dlclist(base_xml), encoding="utf-8")
    shutil.copy2(dlc, dlc_dest)
    if not (gta / "RageOpenV.asi").exists():
        shutil.copy2(ASI, gta / "RageOpenV.asi")
    if not (gta / "RageOpenV.ini").exists():
        (gta / "RageOpenV.ini").write_text(INI, encoding="utf-8")
    print(f"installed trevorswing DLC into {mods} with {[y.name for y in ycds]} and the web wings ({WINGS_PED})")


def remove(gta_dir: Path | None = None, remove_rageopenv: bool = False) -> None:
    gta = gta_dir or GTA
    mods = gta / "newmods"
    shutil.rmtree(mods / "dlcpacks" / "trevorswing", ignore_errors=True)

    dlclist_path = mods / "common" / "data" / "dlclist.xml"
    if dlclist_path.exists():
        updated = unmerge_dlclist(dlclist_path.read_text(encoding="utf-8"))
        dlclist_path.write_text(updated, encoding="utf-8")

    # Only remove RageOpenV if explicitly requested AND no other dlcpacks remain in newmods/dlcpacks.
    dlcpacks = mods / "dlcpacks"
    other_packs = [p for p in dlcpacks.iterdir()] if dlcpacks.exists() else []
    if remove_rageopenv and not other_packs:
        for f in ("RageOpenV.asi", "RageOpenV.ini", "RageOpenV.log"):
            (gta / f).unlink(missing_ok=True)
    print(f"removed trevorswing DLC from {mods} (preserved existing mods and dlclist entries)")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    if sys.argv[1] == "build":
        build([Path(p).resolve() for p in sys.argv[3:]], Path(sys.argv[2]).resolve())
    elif sys.argv[1] == "install":
        install([Path(p).resolve() for p in sys.argv[2:]])
    elif sys.argv[1] == "remove":
        remove()
    else:
        raise SystemExit(__doc__)
